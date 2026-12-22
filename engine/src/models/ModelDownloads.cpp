#include "models/ModelDownloads.h"

#include "http/Schemas.h"
#include "models/Downloader.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace sideman::engine
{
namespace
{
constexpr auto progressInterval = std::chrono::milliseconds(250);
constexpr auto etaWarmUp = std::chrono::seconds(1);

// Decimal units, as file managers show sizes: "1.12 GB" from one gigabyte up, else whole megabytes rounded up.
std::string describeBytes(std::int64_t bytes)
{
    constexpr std::int64_t megabyte = 1'000'000;
    constexpr std::int64_t hundredthGigabyte = 10'000'000;
    if (bytes >= 100 * hundredthGigabyte)
    {
        const auto hundredths = (bytes + (hundredthGigabyte / 2)) / hundredthGigabyte;
        const auto fraction = hundredths % 100;
        return std::to_string(hundredths / 100) + (fraction < 10 ? ".0" : ".") + std::to_string(fraction) + " GB";
    }
    return std::to_string((bytes + megabyte - 1) / megabyte) + " MB";
}

// Marks the job's sets in the model manager for as long as the job runs.
class ActivityScope
{
public:
    ActivityScope(ModelManager& manager, std::string job, std::vector<std::string> sets)
        : models(manager)
        , jobId(std::move(job))
        , setIds(std::move(sets))
    {
        set(ModelStatus::verifying);
    }

    ~ActivityScope() { models.endDownloadActivity(jobId); }

    ActivityScope(const ActivityScope&) = delete;
    ActivityScope& operator=(const ActivityScope&) = delete;
    ActivityScope(ActivityScope&&) = delete;
    ActivityScope& operator=(ActivityScope&&) = delete;

    void set(ModelStatus state) { models.setDownloadActivity(jobId, setIds, state); }

private:
    ModelManager& models;
    std::string jobId;
    std::vector<std::string> setIds;
};

std::int64_t partialBytes(const juce::File& folder, const ModelFile& file)
{
    const auto part = folder.getChildFile(juce::String(file.name + ".part"));
    const auto size = part.existsAsFile() ? part.getSize() : 0;
    return size <= file.size ? size : 0;
}

// Brings a present but unusable file into a state the download repairs: a damaged file is removed, a truncated one
// becomes the partial download it continues (the final checksum covers every byte).
void prepareForDownload(const juce::File& folder, const ModelFile& file, FileCondition condition)
{
    const auto path = folder.getChildFile(juce::String(file.name));
    if (condition == FileCondition::corrupt || (condition == FileCondition::wrongSize && path.getSize() > file.size))
    {
        path.deleteFile();
        return;
    }
    if (condition == FileCondition::wrongSize)
    {
        if (path.getSize() > partialBytes(folder, file))
            static_cast<void>(path.moveFileTo(folder.getChildFile(juce::String(file.name + ".part"))));
        else
            path.deleteFile();
    }
}

// Reports download progress at most every `progressInterval`, with the ETA from the rate measured in this job.
class ProgressReporter
{
public:
    ProgressReporter(JobContext& job, std::int64_t totalBytes, std::int64_t alreadyOnDisk)
        : context(job)
        , total(totalBytes)
        , startBytes(alreadyOnDisk)
    {
        context.setProgress("download", startBytes, total);
    }

    ~ProgressReporter() = default;
    ProgressReporter(const ProgressReporter&) = delete;
    ProgressReporter& operator=(const ProgressReporter&) = delete;
    ProgressReporter(ProgressReporter&&) = delete;
    ProgressReporter& operator=(ProgressReporter&&) = delete;

    void report(std::int64_t done, bool force = false)
    {
        const auto now = std::chrono::steady_clock::now();
        if (!force && now - lastReport < progressInterval)
            return;
        lastReport = now;
        context.setProgress("download", done, total);
        const std::chrono::duration<double> elapsed = now - started;
        if (elapsed < etaWarmUp || done <= startBytes)
            return;
        const double rate = static_cast<double>(done - startBytes) / elapsed.count();
        context.setEta(static_cast<double>(total - done) / rate);
    }

    // A pause: the rate starts over when the download resumes.
    void restartRate(std::int64_t done)
    {
        started = std::chrono::steady_clock::now();
        startBytes = done;
        context.setEta(std::nullopt);
    }

private:
    JobContext& context;
    std::int64_t total;
    std::int64_t startBytes;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastReport;
};

std::string resultJson(const std::vector<const ModelSet*>& sets, const juce::File& folder, std::int64_t received)
{
    std::int64_t total = 0;
    std::set<std::string, std::less<>> counted;
    const json::Writer writer;
    auto root = writer.root();
    auto ids = root.setArray("sets");
    for (const auto* set : sets)
    {
        ids.append(set->id);
        for (const auto& file : set->files)
        {
            if (counted.insert(file.name).second)
                total += file.size;
        }
    }
    root.set("folder", folder.getFullPathName().toStdString())
        .set("downloaded_bytes", received)
        .set("total_bytes", total);
    return writer.toString();
}

Result<std::string> runDownload(ModelManager& models, const json::Value& params, JobContext& context)
{
    const auto sets = resolveModelSets(models.manifest(), params["sets"]);
    if (!sets.ok())
        return sets.error();
    std::vector<std::string> setIds;
    std::vector<const ModelFile*> files;
    for (const auto* set : sets.value())
    {
        setIds.push_back(set->id);
        for (const auto& file : set->files)
        {
            if (std::ranges::find(files, file.name, &ModelFile::name) == files.end())
                files.push_back(&file);
        }
    }
    ActivityScope activity(models, context.jobId(), setIds);
    const auto& folder = models.folder();
    const auto stop = [&context]
    {
        return context.cancelled();
    };

    std::vector<const ModelFile*> pending;
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        context.setProgress("checking", static_cast<std::int64_t>(i), static_cast<std::int64_t>(files.size()));
        auto condition = models.condition(*files[i]);
        if (condition == FileCondition::unverified)
        {
            const auto checked = models.verify(*files[i], stop);
            if (!checked.ok())
                return checked.error();
            condition = checked.value();
        }
        if (condition == FileCondition::ready)
            continue;
        prepareForDownload(folder, *files[i], condition);
        pending.push_back(files[i]);
    }
    if (pending.empty())
        return resultJson(sets.value(), folder, 0);

    if (const auto network = checkNetworkAvailable(); !network.ok())
        return network.error();
    if (!folder.createDirectory())
        return makeError("models_folder_unwritable",
                         "Cannot create the models folder " + folder.getFullPathName().toStdString() + ".");
    excludeFromBackup(folder);

    std::int64_t total = 0;
    std::int64_t onDisk = 0;
    for (const auto* file : pending)
    {
        total += file->size;
        onDisk += partialBytes(folder, *file);
    }
    const auto needed = total - onDisk;
    const auto free = folder.getBytesFreeOnVolume();
    if (needed + downloadSpaceMargin > free)
    {
        return makeError("insufficient_space", "Not enough free space in " + folder.getFullPathName().toStdString()
                                                   + ": " + describeBytes(needed + downloadSpaceMargin) + " needed, "
                                                   + describeBytes(free) + " free.");
    }

    activity.set(ModelStatus::downloading);
    ProgressReporter progress(context, total, onDisk);
    std::int64_t finished = 0; // bytes of the pending files already downloaded in this job
    std::int64_t received = 0;
    std::int64_t current = 0;
    for (const auto* file : pending)
    {
        const DownloadControl control{.cancelled = stop,
                                      .pauseRequested = [&context] { return context.pauseRequested(); },
                                      .waitWhilePaused =
                                          [&]
                                      {
                                          activity.set(ModelStatus::paused);
                                          progress.report(finished + current, true);
                                          const bool resumed = context.waitWhilePaused();
                                          activity.set(ModelStatus::downloading);
                                          progress.restartRate(finished + current);
                                          return resumed;
                                      },
                                      .progress =
                                          [&](std::int64_t bytes)
                                      {
                                          current = bytes;
                                          progress.report(finished + current);
                                      }};
        const auto downloaded = downloadFile(*file, folder, control);
        if (!downloaded.ok())
            return downloaded.error();
        models.recordVerified(*file);
        received += downloaded.value();
        finished += file->size;
        current = 0;
        progress.report(finished, true);
    }
    return resultJson(sets.value(), folder, received);
}
} // namespace

Result<std::vector<const ModelSet*>> resolveModelSets(const Manifest& manifest, json::Value setIds)
{
    std::vector<const ModelSet*> sets;
    for (std::size_t i = 0; i < setIds.size(); ++i)
    {
        const auto id = setIds.at(i).asString().value_or("");
        const auto* set = manifest.find(id);
        if (set == nullptr)
            return makeError("unknown_model_set", "There is no model set \"" + id + "\".");
        if (std::ranges::find(sets, set) == sets.end())
            sets.push_back(set);
    }
    if (sets.empty())
        return makeError("unknown_model_set", "No model set was named.");
    return sets;
}

Result<JobType> modelDownloadJobType(ModelManager& models)
{
    const auto schema = embeddedSchema("models-download.json");
    if (!schema.ok())
        return schema.error();
    return JobType{.name = "models.download",
                   .worker = Worker::download,
                   .pausable = true,
                   .params = *schema.value(),
                   .run = [&models](json::Value params, JobContext& context)
                   { return runDownload(models, params, context); },
                   .check = nullptr};
}
} // namespace sideman::engine
