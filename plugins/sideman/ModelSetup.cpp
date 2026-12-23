#include "ModelSetup.h"

#include "common/EngineClient.h"
#include "common/Json.h"

#include <algorithm>
#include <utility>

namespace sideman
{
namespace
{
constexpr double sampleIntervalMs = 1000.0; // the speed is measured over about a second
constexpr double smoothing = 0.3;           // weight of the newest speed sample
constexpr double millisecondsPerSecond = 1000.0;

ModelSetup::Component componentFrom(const json::Value& set)
{
    ModelSetup::Component component;
    component.id = set["id"].asString().value_or("");
    component.name = set["display_name"].asString().value_or("");
    component.status = set["status"].asString().value_or("missing");
    component.sizeBytes = set["size_bytes"].asInt64().value_or(0);
    component.onDiskBytes = set["on_disk_bytes"].asInt64().value_or(0);
    component.downloadJob = set["download_job_id"].asString();
    return component;
}
} // namespace

bool ModelSetup::Report::ready() const
{
    return !needed.empty() && std::ranges::all_of(needed, &Component::ready);
}

std::int64_t ModelSetup::Report::neededBytes() const
{
    std::int64_t bytes = 0;
    for (const auto& component : needed)
        bytes += component.sizeBytes;
    return bytes;
}

std::int64_t ModelSetup::Report::missingBytes() const
{
    std::int64_t bytes = 0;
    for (const auto& component : needed)
    {
        if (!component.ready())
            bytes += std::max<std::int64_t>(0, component.sizeBytes - component.onDiskBytes);
    }
    return bytes;
}

bool ModelSetup::Report::partlyDownloaded() const
{
    return std::ranges::any_of(needed, [](const Component& component)
                               { return !component.ready() && component.onDiskBytes > 0; });
}

std::optional<std::string> ModelSetup::Report::downloadJob() const
{
    for (const auto& component : needed)
    {
        if (component.downloadJob)
            return component.downloadJob;
    }
    return sketch ? sketch->downloadJob : std::nullopt;
}

Result<ModelSetup::Report> ModelSetup::parse(std::string_view systemJson, std::string_view modelsJson)
{
    const auto system = json::Document::parse(systemJson);
    const auto models = json::Document::parse(modelsJson);
    if (!system.ok() || !models.ok())
        return makeError("invalid_response", "The sound engine's report of its files could not be read.");
    const auto selection = system.value().root()["selection"];
    const auto sets = models.value().root()["sets"];
    Report report;
    report.onGraphicsCard = selection["device"]["kind"].asString() == "gpu";
    report.deviceName = selection["device"]["name"].asString().value_or("");
    report.defaultQuality = selection["default_quality"].asString().value_or("good");
    report.lowMemory = selection["low_memory"].asBool().value_or(false);
    report.memoryBytes = system.value().root()["hardware"]["memory_total_bytes"].asInt64().value_or(0);
    report.folder = models.value().root()["folder"].asString().value_or("");
    report.freeBytes = models.value().root()["free_bytes"].asInt64().value_or(0);
    report.totalOnDiskBytes = models.value().root()["total_on_disk_bytes"].asInt64().value_or(0);
    const auto find = [&sets](const std::optional<std::string>& id) -> std::optional<Component>
    {
        for (std::size_t i = 0; id && i < sets.size(); ++i)
        {
            if (sets.at(i)["id"].asString() == id)
                return componentFrom(sets.at(i));
        }
        return std::nullopt;
    };
    for (const auto* role : {"core", "arranger", "performer"})
    {
        const auto component = find(selection["sets"][role].asString());
        if (!component)
            return makeError("invalid_response", std::string("The sound engine did not report its ") + role + ".");
        report.needed.push_back(*component);
    }
    report.sketch = find(selection["sets"]["sketch_performer"].asString());
    return report;
}

ModelSetup::ModelSetup(SidemanCore& sidemanCore)
    : core(sidemanCore)
{
    core.statusBroadcaster().addChangeListener(this);
}

ModelSetup::~ModelSetup()
{
    *alive = false;
    stopTimer();
    core.statusBroadcaster().removeChangeListener(this);
}

void ModelSetup::setState(State next)
{
    current = next;
    broadcaster.sendChangeMessage();
}

void ModelSetup::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    if (core.engineStatus().state == SidemanCore::EngineState::ready)
        refresh();
}

void ModelSetup::refresh()
{
    core.get("/v1/system",
             [this, flag = alive](Result<std::string> system)
             {
                 if (!*flag || !system.ok())
                     return;
                 core.get("/v1/models",
                          [this, flag, system = std::move(system).value()](Result<std::string> models)
                          {
                              if (!*flag || !models.ok())
                                  return;
                              if (auto parsed = parse(system, models.value()); parsed.ok())
                              {
                                  known = std::move(parsed).value();
                                  settle();
                              }
                          });
             });
}

void ModelSetup::settle()
{
    if (!jobId.empty() || !known)
        return; // following a download: its status decides
    const auto& report = *known;
    if (const auto running = report.downloadJob())
    {
        follow(*running); // started by another Sideman window
        return;
    }
    if (afterSketch && report.sketch && report.sketch->ready())
        std::exchange(afterSketch, nullptr)();
    if (!failure.empty())
    {
        setState(State::failed);
    }
    else if (report.ready())
    {
        setState(State::ready);
    }
    else if (report.partlyDownloaded())
    {
        // Paused where it stopped: Resume continues the partial files (UX_SPEC §6.1.2).
        transfer = {};
        transfer.total = report.neededBytes();
        transfer.done = transfer.total - report.missingBytes();
        setState(State::paused);
    }
    else
    {
        setState(postponedByUser ? State::postponed : State::missing);
    }
}

void ModelSetup::download()
{
    if (!known)
        return;
    std::vector<std::string> sets;
    for (const auto& component : known->needed)
        sets.push_back(component.id);
    postponedByUser = false;
    startDownload(sets);
}

void ModelSetup::downloadSketch(std::function<void()> then)
{
    if (!known || !known->sketch)
        return;
    afterSketch = std::move(then);
    startDownload({known->sketch->id});
}

void ModelSetup::downloadComponent(const std::string& id)
{
    startDownload({id});
}

void ModelSetup::deleteComponent(const std::string& id, std::function<void(Result<std::int64_t>)> done)
{
    const json::Writer writer;
    writer.root().set("set", id);
    core.post("/v1/models/delete", writer.toString(),
              [this, flag = alive, report = std::move(done)](Result<std::string> response)
              {
                  if (!*flag)
                      return;
                  if (!response.ok())
                  {
                      report(response.error());
                      return;
                  }
                  const auto body = json::Document::parse(response.value());
                  report(body.ok() ? Result<std::int64_t>(body.value().root()["freed_bytes"].asInt64().value_or(0))
                                   : Result<std::int64_t>(makeError("invalid_response", "No freed size")));
                  refresh();
              });
}

void ModelSetup::startDownload(const std::vector<std::string>& sets)
{
    failure.clear();
    transfer = {};
    const json::Writer writer;
    auto list = writer.root().setArray("sets");
    for (const auto& set : sets)
        list.append(set);
    setState(State::downloading);
    core.post("/v1/models/download", writer.toString(),
              [this, flag = alive](Result<std::string> created)
              {
                  if (!*flag)
                      return;
                  if (!created.ok())
                  {
                      failure = created.error().code;
                      afterSketch = nullptr;
                      setState(State::failed);
                      return;
                  }
                  if (auto body = json::Document::parse(created.value()); body.ok())
                      follow(body.value().root()["job_id"].asString().value_or(""));
              });
}

void ModelSetup::follow(std::string id)
{
    jobId = std::move(id);
    lastSampleMs = 0.0;
    if (current != State::downloading && current != State::checking && current != State::paused)
        setState(State::downloading);
    startTimer(pollMs);
    timerCallback();
}

void ModelSetup::timerCallback()
{
    if (polling || jobId.empty())
        return;
    polling = true;
    core.get("/v1/jobs/" + jobId,
             [this, flag = alive](Result<std::string> body)
             {
                 if (!*flag)
                     return;
                 polling = false;
                 if (body.ok())
                 {
                     onJobStatus(body.value());
                     return;
                 }
                 // The engine stopped or forgot the job: partial files are kept, so asking again shows where it is.
                 stopTimer();
                 jobId.clear();
                 refresh();
             });
}

void ModelSetup::onJobStatus(const std::string& body)
{
    const auto parsed = jobStatusFromJson(body);
    if (!parsed.ok())
        return;
    const auto& status = parsed.value();
    using JobState = JobStatus::State;
    if (!status.ended())
    {
        transfer.phase = status.phase.value_or("download");
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (transfer.phase == "download" && status.step >= lastSampleBytes && lastSampleMs > 0.0
            && now - lastSampleMs >= sampleIntervalMs)
        {
            const double sample =
                static_cast<double>(status.step - lastSampleBytes) / ((now - lastSampleMs) / millisecondsPerSecond);
            transfer.bytesPerSecond = transfer.bytesPerSecond > 0.0
                                          ? ((1.0 - smoothing) * transfer.bytesPerSecond) + (smoothing * sample)
                                          : sample;
        }
        if (lastSampleMs <= 0.0 || now - lastSampleMs >= sampleIntervalMs)
        {
            lastSampleMs = now;
            lastSampleBytes = status.step;
        }
        transfer.done = status.step;
        transfer.total = status.total;
        transfer.etaSeconds = status.etaSeconds;
        if (!transfer.etaSeconds && transfer.bytesPerSecond > 0.0 && transfer.total > transfer.done)
            transfer.etaSeconds = static_cast<double>(transfer.total - transfer.done) / transfer.bytesPerSecond;
        if (status.state == JobState::paused)
            setState(State::paused);
        else
            setState(transfer.phase == "checking" ? State::checking : State::downloading);
        return;
    }
    stopTimer();
    jobId.clear();
    if (status.state == JobState::succeeded && status.result)
    {
        // The toast is for the engine's own download; the sketch performer goes straight on to generating.
        if (auto result = json::Document::parse(*status.result); result.ok() && !afterSketch)
        {
            finished = Completion{.bytes = result.value().root()["total_bytes"].asInt64().value_or(0),
                                  .folder = result.value().root()["folder"].asString().value_or("")};
        }
    }
    else if (status.state == JobState::failed)
    {
        failure = status.error ? status.error->code : std::string("download_failed");
        afterSketch = nullptr;
    }
    refresh();
}

void ModelSetup::pause()
{
    if (jobId.empty())
        return;
    core.post("/v1/jobs/" + jobId + "/pause", "{}",
              [this, flag = alive](const Result<std::string>& /*answer*/)
              {
                  if (*flag)
                      timerCallback();
              });
}

void ModelSetup::resume()
{
    if (jobId.empty())
    {
        // The paused job is gone (the engine was closed): a new download continues the partial files.
        download();
        return;
    }
    core.post("/v1/jobs/" + jobId + "/resume", "{}",
              [this, flag = alive](const Result<std::string>& /*answer*/)
              {
                  if (*flag)
                      timerCallback();
              });
}

void ModelSetup::postpone()
{
    postponedByUser = true;
    if (current == State::missing)
        setState(State::postponed);
}

std::optional<ModelSetup::Completion> ModelSetup::takeCompletion()
{
    return std::exchange(finished, std::nullopt);
}
} // namespace sideman
