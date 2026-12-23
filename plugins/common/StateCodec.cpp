#include "common/StateCodec.h"

#include "common/Json.h"

#include <functional>

namespace sideman
{
namespace
{
// Migrations: the step that turns a session of version n into version n + 1 is migrations[n - 1].
using Migration = std::function<Result<std::string>(std::string_view)>;

// Version 1 → 2 (P8.7): every take gains its notes state, "" (not written out yet).
Result<std::string> addNotesState(std::string_view text)
{
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return makeError("state_corrupt", "The saved session is not readable.");
    const json::Writer writer;
    auto root = writer.root();
    document.value().root().forEachMember(
        [&root](std::string_view key, json::Value value)
        {
            if (key == "state_version")
            {
                root.set(key, 2);
            }
            else if (key == "takes" && value.isArray())
            {
                auto takes = root.setArray(key);
                for (std::size_t i = 0; i < value.size(); ++i)
                {
                    auto take = takes.appendObject();
                    value.at(i).forEachMember([&take](std::string_view field, json::Value v) { take.set(field, v); });
                    take.set("notes", "");
                }
            }
            else
            {
                root.set(key, value);
            }
        });
    return writer.toString();
}

const std::vector<Migration>& migrations()
{
    static const std::vector<Migration> steps{addNotesState};
    return steps;
}

void writeTake(json::Node entry, const TakeInfo& take)
{
    entry.set("id", take.id)
        .set("file", take.file)
        .set("sha256", take.sha256)
        .set("start_s", take.startSeconds)
        .set("start_qn", take.startQuarterNotes)
        .set("length_s", take.lengthSeconds)
        .set("instrument", take.instrument)
        .set("caption_used", take.captionUsed)
        .set("seed", take.seed)
        .set("quality", take.quality)
        .set("bpm", take.bpm)
        .set("time_signature", take.timeSignature)
        .set("keyscale", take.keyscale)
        .set("created", take.created)
        .set("notes", take.notes);
}

// A take record, or nothing when a field is missing or of the wrong type.
std::optional<TakeInfo> readTake(const json::Value& entry)
{
    const auto id = entry["id"].asString();
    const auto file = entry["file"].asString();
    const auto hash = entry["sha256"].asString();
    const auto start = entry["start_s"].asNumber();
    const auto startQn = entry["start_qn"].asNumber();
    const auto length = entry["length_s"].asNumber();
    const auto instrument = entry["instrument"].asString();
    const auto caption = entry["caption_used"].asString();
    const auto seed = entry["seed"].asInt64();
    const auto quality = entry["quality"].asString();
    const auto bpm = entry["bpm"].asNumber();
    const auto metre = entry["time_signature"].asString();
    const auto key = entry["keyscale"].asString();
    if (!id || id->empty() || !file || !hash || !start || !startQn || !length || !instrument || !caption || !seed
        || !quality || !bpm || !metre || !key)
        return std::nullopt;
    return TakeInfo{.id = *id,
                    .file = *file,
                    .sha256 = *hash,
                    .startSeconds = *start,
                    .startQuarterNotes = *startQn,
                    .lengthSeconds = *length,
                    .instrument = *instrument,
                    .captionUsed = *caption,
                    .seed = *seed,
                    .quality = *quality,
                    .bpm = *bpm,
                    .timeSignature = *metre,
                    .keyscale = *key,
                    .created = entry["created"].asString().value_or(""),
                    .notes = entry["notes"].asString().value_or("")};
}

Result<SessionState> readSession(const json::Value& root)
{
    const auto corrupt = [](const std::string& what)
    {
        return makeError("state_corrupt", "The saved session has " + what + ".");
    };
    SessionState state;
    const auto project = root["project_id"].asString();
    if (!project || project->empty())
        return corrupt("no project id");
    state.projectId = *project;
    if (root["song"].isObject())
        state.songJson = root["song"].toJson();
    else if (!root["song"].isNull())
        return corrupt("a song that is not an object");
    const auto takes = root["takes"];
    if (!takes.isArray())
        return corrupt("no list of takes");
    for (std::size_t i = 0; i < takes.size(); ++i)
    {
        auto take = readTake(takes.at(i));
        if (!take)
            return corrupt("an incomplete take");
        state.takes.push_back(std::move(*take));
    }
    state.activeTakeId = root["active_take"].asString();
    state.embedTakes = root["embed_takes"].asBool().value_or(false);
    const auto embedded = root["embedded"];
    for (std::size_t i = 0; i < embedded.size(); ++i)
    {
        const auto id = embedded.at(i)["take_id"].asString();
        const auto data = embedded.at(i)["data"].asString();
        if (!id || !data)
            return corrupt("an incomplete embedded take");
        state.embedded.push_back({.takeId = *id, .data = *data});
    }
    return state;
}
} // namespace

std::string StateCodec::encode(const SessionState& state)
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("state_version", currentVersion).set("project_id", state.projectId);
    if (state.songJson)
        root.set("song", json::Document::parse(*state.songJson).value().root());
    else
        root.setNull("song");
    auto takes = root.setArray("takes");
    for (const auto& take : state.takes)
        writeTake(takes.appendObject(), take);
    if (state.activeTakeId)
        root.set("active_take", *state.activeTakeId);
    else
        root.setNull("active_take");
    root.set("embed_takes", state.embedTakes);
    auto embedded = root.setArray("embedded");
    for (const auto& take : state.embedded)
        embedded.appendObject().set("take_id", take.takeId).set("data", take.data);
    return writer.toString();
}

Result<StateCodec::Decoded> StateCodec::decode(std::string_view text)
{
    auto document = json::Document::parse(text);
    if (!document.ok() || !document.value().root().isObject())
        return makeError("state_corrupt", "The saved session is not readable.");
    const auto version = document.value().root()["state_version"].asInt64();
    if (!version || *version < 1)
        return makeError("state_corrupt", "The saved session has no version.");
    if (*version > currentVersion)
        return makeError("state_too_new",
                         "The session was saved by a newer Sideman (state version " + std::to_string(*version) + ").");
    std::string migrated(text);
    for (auto step = *version; step < currentVersion; ++step)
    {
        auto next = migrations().at(static_cast<std::size_t>(step - 1))(migrated);
        if (!next.ok())
            return next.error();
        migrated = std::move(next).value();
    }
    if (migrated != text)
        document = json::Document::parse(migrated);
    if (!document.ok())
        return makeError("state_corrupt", "A migrated session is not readable.");
    auto state = readSession(document.value().root());
    if (!state.ok())
        return state.error();
    return Decoded{.state = std::move(state).value(), .fromVersion = static_cast<int>(*version)};
}

StateCodec::Recovered StateCodec::recover(std::string_view text)
{
    Recovered recovered;
    const auto document = json::Document::parse(text);
    if (document.ok() && document.value().root().isObject())
    {
        const auto root = document.value().root();
        recovered.state.projectId = root["project_id"].asString().value_or("");
        const auto takes = root["takes"];
        for (std::size_t i = 0; i < takes.size(); ++i)
        {
            if (auto take = readTake(takes.at(i)))
            {
                recovered.state.takes.push_back(std::move(*take));
                ++recovered.takesSaved;
            }
            else
            {
                ++recovered.takesLost;
            }
        }
    }
    if (recovered.state.projectId.empty())
        recovered.state.projectId = TakeStore::newId();
    return recovered;
}

Result<juce::File> StateCodec::keepUnreadable(std::string_view text, const juce::File& appData)
{
    const auto folder = appData.getChildFile("recovered-states");
    if (!folder.createDirectory())
        return makeError("write_failed", "Cannot create " + folder.getFullPathName().toStdString());
    const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S");
    const auto file = folder.getNonexistentChildFile(stamp, ".json", false);
    if (!file.replaceWithText(juce::String::fromUTF8(text.data(), static_cast<int>(text.size()))))
        return makeError("write_failed", "Cannot write " + file.getFullPathName().toStdString());
    return file;
}
} // namespace sideman
