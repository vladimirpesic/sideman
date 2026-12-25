#include "Session.h"

#include "Midi.h"
#include "MusicXml.h"
#include "NotesJson.h"
#include "TakeEmbedding.h"
#include "TrackName.h"
#include "common/Json.h"
#include "ui/Strings.h"

#include <sideman/Product.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace sideman
{
namespace
{
constexpr int analysisRate = 48'000;   // grabbed tracks are mixed at this rate
constexpr double overviewRate = 100.0; // waveform peaks per second
constexpr double defaultBpm = 120.0;
constexpr int floatBits = 32;
constexpr int exportBits = 24;
constexpr int takeLoadWaitMs = 10'000; // how long closing waits for a take being loaded
constexpr double secondsPerMinute = 60.0;
constexpr double partEdgeSeconds = 1e-6;  // the last bar is the one the part's last moment is in
constexpr double unboundedSeconds = 1e9;  // longer than any project
constexpr int maxDescriptionLength = 400; // characters (UX_SPEC §6.7), as prompt-polish.json accepts

std::string signatureText(const TimeSignature& signature)
{
    return std::to_string(signature.numerator) + "/" + std::to_string(signature.denominator);
}

std::vector<float> overviewOf(const juce::AudioBuffer<float>& audio, double sampleRate)
{
    const auto step = std::max(1, static_cast<int>(sampleRate / overviewRate));
    std::vector<float> peaks;
    for (int start = 0; start < audio.getNumSamples(); start += step)
    {
        const int length = std::min(step, audio.getNumSamples() - start);
        float peak = 0.0f;
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            peak = std::max(peak, audio.getMagnitude(channel, start, length));
        peaks.push_back(peak);
    }
    return peaks;
}

Result<void> writeWav(const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate)
{
    if (!file.getParentDirectory().createDirectory())
        return makeError("cache_unwritable", "Sideman could not write to its cache folder.");
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer =
        wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}
                                        .withSampleRate(sampleRate)
                                        .withNumChannels(audio.getNumChannels())
                                        .withBitsPerSample(floatBits)
                                        .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()))
        return makeError("cache_unwritable", "Sideman could not write the song to its cache folder.");
    return {};
}
} // namespace

Session::Session(SidemanCore& sidemanCore, ReaperBridge& reaperBridge, HostContext& hostContext, TakePlayer& takePlayer,
                 SongRecorder& songRecorder, std::optional<StorageLocations> locations,
                 std::function<double()> sampleRate, std::function<bool()> songInputConnected,
                 std::function<void(const SessionState&)> saveState)
    : core(sidemanCore)
    , reaper(reaperBridge)
    , host(hostContext)
    , player(takePlayer)
    , recorder(songRecorder)
    , storage(std::move(locations))
    , hostRate(std::move(sampleRate))
    , inputConnected(std::move(songInputConnected))
    , save(std::move(saveState))
    , projectId(TakeStore::newId())
    , store(storage.value_or(StorageLocations{}), projectId)
{
    formats.registerBasicFormats();
    saved.projectId = projectId;
    core.jobsBroadcaster().addChangeListener(this);
    startTimerHz(4);
}

Session::~Session()
{
    stopTimer();
    alive->store(false);
    loader.removeAllJobs(true, takeLoadWaitMs);
    core.jobsBroadcaster().removeChangeListener(this);
}

void Session::announce()
{
    broadcaster.sendChangeMessage();
}

HostPosition Session::hostNow() const
{
    return host.latest();
}

bool Session::pressPlayHint()
{
    if (store.all().empty())
        return false;
    if (hostNow().playing)
        takesHeard = true;
    return !takesHeard;
}

// --- restoring and saving ---------------------------------------------------------------------------------------

// The song, the description and the settings of a saved project (the JSON persist() writes).
void Session::restoreSong(const json::Value& root)
{
    current.file = juce::File(juce::String(root["file"].asString().value_or("")));
    current.source = root["source"].asString().value_or("file");
    current.name = root["name"].asString().value_or("");
    current.startSeconds = root["start_s"].asNumber().value_or(0.0);
    current.durationSeconds = root["duration_s"].asNumber().value_or(0.0);
    current.bpm = root["bpm"].asNumber().value_or(defaultBpm);
    current.signature = {.numerator = static_cast<int>(root["numerator"].asInt64().value_or(4)),
                         .denominator = static_cast<int>(root["denominator"].asInt64().value_or(4))};
    current.keyscale = root["keyscale"].asString();
    current.keyConfidence = root["key_confidence"].asNumber().value_or(0.0);
    current.keyPinned = root["key_pinned"].asBool().value_or(false);
    readKeyTimeline(root["key_timeline"]);
    current.caption = root["caption"].asString().value_or("");
    for (std::size_t i = 0; i < root["genres"].size(); ++i)
        current.genres.push_back(root["genres"].at(i).asString().value_or(""));
    current.analysisId = root["analysis_id"].asString().value_or("");
    part = root["instrument"].asString().value_or(part);
    text = root["description"].asString().value_or("");
    settingsChosen = root["quality"].exists();
    qualityName = root["quality"].asString().value_or(qualityName);
    count = std::clamp(static_cast<int>(root["takes"].asInt64().value_or(count)), 1, 3);
    lengthSeconds = root["part_length_s"].asNumber().value_or(lengthSeconds);
    keptSeed = root["kept_seed"].asInt64();
    if (const auto tracks = root["grab_tracks"]; tracks.isArray())
    {
        grabChoice.emplace();
        for (std::size_t i = 0; i < tracks.size(); ++i)
            grabChoice->push_back(tracks.at(i).asString().value_or(""));
    }
    current.state = current.file.existsAsFile() ? SongState::ready : SongState::none;
    if (auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(current.file)))
    {
        juce::AudioBuffer<float> audio(static_cast<int>(reader->numChannels),
                                       static_cast<int>(reader->lengthInSamples));
        reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
        current.overview = overviewOf(audio, reader->sampleRate);
    }
}

void Session::restore(const SessionState& state)
{
    saved = state;
    projectId = state.projectId.empty() ? TakeStore::newId() : state.projectId;
    store = TakeStore(storage.value_or(StorageLocations{}), projectId);
    // A project from another computer: takes whose audio is missing come back from the audio embedded in it.
    auto takes = state.takes;
    for (auto& take : takes)
    {
        if (juce::File(juce::String(take.file)).existsAsFile())
            continue;
        const auto embedded = std::ranges::find(state.embedded, take.id, &EmbeddedTake::takeId);
        if (embedded == state.embedded.end())
            continue;
        const auto target = store.keptFolder().getChildFile(juce::String(take.id) + ".wav");
        if (target.getParentDirectory().createDirectory() && restoreEmbeddedTake(embedded->data, target).ok())
            take.file = target.getFullPathName().toStdString();
    }
    // Notes whose file went missing (another computer, a cleaned cache) are written out again.
    for (auto& take : takes)
    {
        if (take.notes == "ready"
            && !juce::File(juce::String(take.file)).withFileExtension("notes.json").existsAsFile())
            take.notes.clear();
    }
    store.restore(std::move(takes));
    active = state.activeTakeId.value_or("");
    current = {};
    grabChoice.reset();
    if (state.songJson)
    {
        if (auto document = json::Document::parse(*state.songJson); document.ok())
            restoreSong(document.value().root());
    }
    writeMissingNotes();
    loadActiveTake();
    announce();
}

void Session::persist()
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("file", current.file.getFullPathName().toStdString())
        .set("source", current.source)
        .set("name", current.name)
        .set("start_s", current.startSeconds)
        .set("duration_s", current.durationSeconds)
        .set("bpm", current.bpm)
        .set("numerator", current.signature.numerator)
        .set("denominator", current.signature.denominator)
        .set("key_confidence", current.keyConfidence)
        .set("key_pinned", current.keyPinned)
        .set("caption", current.caption)
        .set("analysis_id", current.analysisId)
        .set("instrument", part)
        .set("description", text)
        .set("quality", qualityName)
        .set("takes", count)
        .set("part_length_s", lengthSeconds);
    if (keptSeed)
        root.set("kept_seed", *keptSeed);
    else
        root.setNull("kept_seed");
    if (current.keyscale)
        root.set("keyscale", *current.keyscale);
    else
        root.setNull("keyscale");
    auto timeline = root.setObject("key_timeline");
    timeline.set("changes_key", current.changesKey);
    auto segments = timeline.setArray("segments");
    for (const auto& segment : current.keySegments)
    {
        auto entry = segments.appendObject();
        entry.set("start_s", segment.startSeconds).set("end_s", segment.endSeconds).set("keyscale", segment.keyscale);
    }
    if (grabChoice)
    {
        auto tracks = root.setArray("grab_tracks");
        for (const auto& guid : *grabChoice)
            tracks.append(guid);
    }
    auto genres = root.setArray("genres");
    for (const auto& genre : current.genres)
        genres.append(genre);
    saved.projectId = projectId;
    saved.songJson = writer.toString(); // also the description and the settings while there is no song
    saved.takes = store.all();
    refreshEmbedded();
    saved.activeTakeId = active.empty() ? std::nullopt : std::optional(active);
    save(saved);
}

// --- the song ----------------------------------------------------------------------------------------------------

juce::File Session::newInputFolder() const
{
    return storage.value_or(StorageLocations{}).cache.getChildFile("inputs").getChildFile(TakeStore::newId());
}

bool Session::canRead(const juce::File& file)
{
    return formats.findFormatForFileExtension(file.getFileExtension()) != nullptr;
}

Session::Playhead Session::playhead() const
{
    const auto position = hostNow();
    Playhead result{.seconds = std::max(0.0, position.seconds.value_or(0.0)), .bar = std::nullopt};
    if (position.quarterNotes)
        result.bar = host.barAt(position).bar;
    return result;
}

Result<void> Session::useFile(const juce::File& file, double startSeconds)
{
    const std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr)
        return makeError("unreadable_audio", "Sideman cannot read this file. Use a WAV, AIFF, FLAC, Ogg or MP3 file.");
    const auto frames = std::min<juce::int64>(reader->lengthInSamples,
                                              static_cast<juce::int64>(longestSongSeconds * reader->sampleRate));
    if (const double seconds = static_cast<double>(frames) / reader->sampleRate; seconds < shortestSongSeconds)
        return makeError("song_too_short", std::to_string(static_cast<int>(seconds)));
    juce::AudioBuffer<float> audio(static_cast<int>(std::min(reader->numChannels, 2U)), static_cast<int>(frames));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    // The tempo and metre where the audio starts: the project's (REAPER), else the host's.
    const auto position = hostNow();
    const auto map = host.mapFor(position);
    Song song;
    song.source = "file";
    song.name = file.getFileName().toStdString();
    song.startSeconds = std::max(0.0, startSeconds);
    song.bpm = host.hasProjectTempoMap() ? map.bpmAt(song.startSeconds) : position.bpm.value_or(defaultBpm);
    song.signature =
        host.hasProjectTempoMap() ? map.signatureAt(song.startSeconds) : position.signature.value_or(TimeSignature{});
    song.cutAtLimit = reader->lengthInSamples > frames; // cut to the first four minutes
    return analyse(std::move(song), audio, reader->sampleRate, {});
}

bool Session::canGrab() const
{
    return reaper.attached() && reaper.features().grab;
}

bool Session::grabbed(const ReaperTrack& track, const std::optional<std::vector<std::string>>& choice)
{
    if (track.own)
        return false;
    if (!choice)
        return !track.muted;
    return std::ranges::find(*choice, track.guid) != choice->end();
}

Result<std::vector<Session::GrabTrack>> Session::grabTracks() const
{
    const auto tracks = reaper.tracks();
    if (!tracks.ok())
        return tracks.error();
    std::vector<GrabTrack> listed;
    for (const auto& track : tracks.value())
    {
        if (!track.own)
            listed.push_back({.guid = track.guid,
                              .number = track.number,
                              .name = track.name,
                              .muted = track.muted,
                              .chosen = grabbed(track, grabChoice)});
    }
    return listed;
}

void Session::setGrabChoice(std::vector<std::string> guids)
{
    grabChoice = std::move(guids);
    persist();
    announce();
}

std::optional<ReaperSection> Session::grabSection() const
{
    if (!canGrab())
        return std::nullopt;
    auto section = reaper.section(longestSongSeconds);
    return section.ok() ? std::optional(section.value()) : std::nullopt;
}

Result<void> Session::grabFromProject()
{
    const auto tracks = reaper.tracks();
    if (!tracks.ok())
        return tracks.error();
    std::vector<ReaperTrack> chosen;
    std::ranges::copy_if(tracks.value(), std::back_inserter(chosen),
                         [this](const ReaperTrack& track) { return grabbed(track, grabChoice); });
    if (chosen.empty())
        return makeError("nothing_to_grab", "There are no unmuted tracks to grab besides Sideman's own.");
    const auto section = reaper.section(longestSongSeconds);
    if (!section.ok())
        return section.error();
    if (const double seconds = section.value().endSeconds - section.value().startSeconds; seconds < shortestSongSeconds)
        return makeError("song_too_short", std::to_string(static_cast<int>(seconds)));
    const auto grabbed = reaper.readTracks(chosen, section.value(), analysisRate);
    if (!grabbed.ok())
        return grabbed.error();
    const auto& samples = grabbed.value().samples;
    const int channels = grabbed.value().channels;
    const auto frames = static_cast<int>(samples.size() / static_cast<std::size_t>(channels));
    juce::AudioBuffer<float> audio(channels, frames);
    for (int frame = 0; frame < frames; ++frame)
    {
        for (int channel = 0; channel < channels; ++channel)
            audio.setSample(channel, frame,
                            samples[(static_cast<std::size_t>(frame) * static_cast<std::size_t>(channels))
                                    + static_cast<std::size_t>(channel)]);
    }
    Song song;
    song.source = "grab";
    song.name = std::to_string(chosen.size()) + (chosen.size() == 1 ? " track" : " tracks");
    song.startSeconds = section.value().startSeconds;
    if (const auto map = reaper.tempoMap(); map.ok())
    {
        song.bpm = map.value().bpmAt(song.startSeconds);
        song.signature = map.value().signatureAt(song.startSeconds);
    }
    else
    {
        const auto position = hostNow();
        song.bpm = position.bpm.value_or(defaultBpm);
        song.signature = position.signature.value_or(TimeSignature{});
    }
    const auto notes = reaper.notes(chosen, section.value());
    return analyse(std::move(song), audio, analysisRate, notes.ok() ? notes.value() : std::vector<ReaperNote>{});
}

Result<void> Session::analyse(Song song, const juce::AudioBuffer<float>& audio, double sampleRate,
                              const std::vector<ReaperNote>& notes)
{
    if (!storage)
        return makeError("storage_unavailable", "Sideman cannot find your user folders.");
    const auto folder = newInputFolder();
    song.file = folder.getChildFile("song.wav");
    if (auto written = writeWav(song.file, audio, sampleRate); !written.ok())
        return written;
    song.durationSeconds = audio.getNumSamples() / sampleRate;
    song.overview = overviewOf(audio, sampleRate);
    song.state = SongState::analysing;

    const json::Writer writer;
    auto params = writer.root();
    params.set("song_path", song.file.getFullPathName().toStdString())
        .set("bpm", song.bpm)
        .set("time_signature", signatureText(song.signature));
    if (!notes.empty())
    {
        const json::Writer notesWriter;
        auto list = notesWriter.root().setArray("notes");
        for (const auto& note : notes)
        {
            list.appendObject()
                .set("pitch", note.pitch)
                .set("start_s", note.startSeconds)
                .set("end_s", note.endSeconds)
                .set("velocity", note.velocity);
        }
        const auto notesFile = folder.getChildFile("notes.json");
        if (notesFile.replaceWithText(juce::String(notesWriter.toString())))
            params.set("notes_path", notesFile.getFullPathName().toStdString());
    }
    current = std::move(song);
    analysisJob = core.submitJob("audio.analyze", writer.toString());
    persist();
    announce();
    return {};
}

void Session::clearSong()
{
    if (!analysisJob.empty())
    {
        core.jobs().cancel(analysisJob);
        core.jobs().forget(analysisJob);
        analysisJob.clear();
    }
    current = {};
    persist();
    announce();
}

void Session::startListening()
{
    listenProblem.reset();
    recorder.arm(hostRate(), 2);
    lastListenState = ListenState::waiting;
    announce();
}

void Session::stopListening()
{
    recorder.stop();
    announce();
}

void Session::cancelListening()
{
    recorder.cancel();
    lastListenState = ListenState::idle;
    announce();
}

Session::ListenState Session::listenState() const
{
    switch (recorder.state())
    {
    case SongRecorder::State::waiting:
        return ListenState::waiting;
    case SongRecorder::State::listening:
    case SongRecorder::State::finished: // until the session takes it
        return ListenState::listening;
    case SongRecorder::State::idle:
        break;
    }
    return ListenState::idle;
}

double Session::listenedSeconds() const
{
    return recorder.elapsedSeconds();
}

bool Session::songInputQuiet() const
{
    constexpr double quietAfterSeconds = 3.0; // UX_SPEC §6.3 item 5
    if (!inputConnected())
        return true;
    return recorder.state() == SongRecorder::State::listening && recorder.elapsedSeconds() >= quietAfterSeconds
           && !recorder.heardSignal();
}

std::vector<float> Session::livePeaks() const
{
    return recorder.peaks();
}

std::optional<Error> Session::takeListenError()
{
    return std::exchange(listenProblem, std::nullopt);
}

void Session::finishListening()
{
    auto capture = recorder.take();
    lastListenState = ListenState::idle;
    if (!capture)
        return;
    const double seconds = capture->frames() / capture->sampleRate;
    if (!capture->heardSignal)
        listenProblem = makeError("listen_silent", "Nothing reached the Song input.");
    else if (seconds < shortestSongSeconds)
        listenProblem = makeError("song_too_short", std::to_string(static_cast<int>(seconds)));
    if (listenProblem)
    {
        announce();
        return;
    }
    // The song starts where the host was at the first recorded sample, at its tempo and metre there.
    const auto start = host.sectionStart(capture->start);
    Song song;
    song.source = "listen";
    song.startSeconds = start.seconds;
    song.bpm = start.bpm;
    song.signature = start.signature;
    song.cutAtLimit = capture->ending == SongRecorder::Ending::limit;
    std::vector<float*> channels;
    for (auto& channel : capture->channels)
        channels.push_back(channel.data());
    const juce::AudioBuffer<float> audio(channels.data(), static_cast<int>(channels.size()), capture->frames());
    if (auto analysed = analyse(std::move(song), audio, capture->sampleRate, {}); !analysed.ok())
    {
        listenProblem = analysed.error();
        announce();
    }
}

void Session::setKey(std::optional<std::string> keyscale)
{
    current.keyscale = std::move(keyscale);
    current.keyConfidence = 1.0; // the user's choice
    current.keyPinned = true;
    persist();
    announce();
}

// --- the description and generating ------------------------------------------------------------------------------

void Session::setInstrument(std::string track)
{
    part = std::move(track);
    persist();
    announce();
}

bool Session::nameTrack(std::string_view trackName)
{
    if (!part.empty())
        return false;
    auto named = instrumentForTrackName(trackName);
    if (!named)
        return false;
    setInstrument(std::move(*named));
    return true;
}

void Session::setDescription(std::string description)
{
    text = std::move(description);
    persist();
    announce();
}

void Session::applyDefaults(const std::string& quality, int takes)
{
    if (settingsChosen || (quality == qualityName && takes == count))
        return;
    qualityName = quality;
    count = std::clamp(takes, 1, 3);
    announce();
}

void Session::keepPerformance()
{
    const auto& all = store.all();
    if (const auto* selected = store.find(active))
        keptSeed = selected->seed;
    else if (!all.empty())
        keptSeed = all.back().seed;
    else
        keptSeed = juce::Random::getSystemRandom().nextInt(std::numeric_limits<int>::max()); // a new number, kept
    persist();
    announce();
}

void Session::newPerformanceEachTime()
{
    keptSeed.reset();
    persist();
    announce();
}

void Session::refineTake(const std::string& id)
{
    const auto* take = store.find(id);
    if (take == nullptr)
        return;
    part = take->instrument;
    text = take->captionUsed;
    qualityName = take->quality;
    settingsChosen = true;
    keptSeed = take->seed;
    persist();
    announce();
}

void Session::setQuality(std::string quality)
{
    settingsChosen = true;
    qualityName = std::move(quality);
    persist();
    announce();
}

void Session::setTakeCount(int takes)
{
    settingsChosen = true;
    count = std::clamp(takes, 1, 3);
    persist();
    announce();
}

void Session::setPartLength(double seconds)
{
    lengthSeconds = std::clamp(seconds, partLengths.front(), partLengths.back());
    persist();
    announce();
}

Session::Span Session::songlessSpan() const
{
    const auto position = hostNow();
    const auto map = host.mapFor(position);
    const auto spanOf = [&map](Span::Source source, double start, double length)
    {
        return Span{.source = source,
                    .startSeconds = start,
                    .lengthSeconds = length,
                    .firstBar = map.barAt(start).bar,
                    .lastBar = map.barAt(std::max(start, start + length - partEdgeSeconds)).bar};
    };
    const auto allowed = [](double start, double end)
    {
        return end - start >= shortestSongSeconds && end - start <= longestSongSeconds;
    };
    if (reaper.attached())
    {
        // Unbounded, so that a selection longer than a song is not cut to one.
        if (const auto section = reaper.section(unboundedSeconds);
            section.ok() && section.value().source != ReaperSection::Source::projectStart
            && allowed(section.value().startSeconds, section.value().endSeconds))
        {
            return spanOf(section.value().source == ReaperSection::Source::timeSelection ? Span::Source::timeSelection
                                                                                         : Span::Source::loop,
                          section.value().startSeconds, section.value().endSeconds - section.value().startSeconds);
        }
    }
    else if (position.looping && position.loopQuarterNotes)
    {
        const double start = host.secondsAt(position, position.loopQuarterNotes->first);
        const double end = host.secondsAt(position, position.loopQuarterNotes->second);
        if (allowed(start, end))
            return spanOf(Span::Source::loop, start, end - start);
    }
    const auto here = host.sectionStart(position);
    const double barStart = std::max(0.0, here.seconds - (here.bar.quarterNotesIntoBar * secondsPerMinute / here.bpm));
    return spanOf(Span::Source::length, barStart, lengthSeconds);
}

std::string Session::generateBlocker() const
{
    if (!running.jobId.empty())
        return "generating";
    if (part.empty())
        return "no_instrument";
    if (juce::String(text).trim().isEmpty())
        return "no_description";
    return {};
}

Result<void> Session::generate()
{
    if (const auto blocker = generateBlocker(); !blocker.empty())
        return makeError(blocker, "Generate is not available now.");
    Generation next;
    next.withSong = current.state != SongState::none;
    const json::Writer writer;
    auto params = writer.root();
    params.set("track", part).set("caption", juce::String(text).trim().toStdString());
    if (next.withSong)
    {
        next.startSeconds = current.startSeconds;
        next.bpm = current.bpm;
        next.signature = current.signature;
        params.set("mode", "lego")
            .set("song_path", current.file.getFullPathName().toStdString())
            .set("duration_s", std::clamp(current.durationSeconds, shortestSongSeconds, longestSongSeconds));
        if (!current.analysisId.empty())
            params.set("analysis_id", current.analysisId);
        if (current.keyscale)
            params.set("keyscale", *current.keyscale);
    }
    else
    {
        // Sideman plays the part on its own at the project's tempo (UX_SPEC §6.8).
        const auto span = songlessSpan();
        const auto map = host.mapFor(hostNow());
        next.startSeconds = span.startSeconds;
        next.bpm = map.bpmAt(span.startSeconds);
        next.signature = map.signatureAt(span.startSeconds);
        params.set("mode", "text_then_extract").set("duration_s", span.lengthSeconds);
    }
    next.description = juce::String(text).trim().toStdString();
    next.instrument = part;
    params.set("bpm", next.bpm)
        .set("time_signature", signatureText(next.signature))
        .set("quality", qualityName)
        .set("takes", count);
    if (keptSeed)
        params.set("seed", *keptSeed); // Keep: the same performance, so only the words change
    next.jobId = core.submitJob("audio.generate", writer.toString());
    next.phase = "preparing";
    next.startedMs = juce::Time::getMillisecondCounterHiRes();
    running = std::move(next);
    announce();
    return {};
}

bool Session::generationWaiting() const
{
    constexpr double settleMs = 1500.0; // a job just submitted is queued for a moment even when the engine is idle
    if (running.jobId.empty() || juce::Time::getMillisecondCounterHiRes() - running.startedMs < settleMs)
        return false;
    const auto job = core.jobs().job(running.jobId);
    return job && job->engineJobId && job->status.state == JobStatus::State::queued;
}

Result<void> Session::polish()
{
    if (part.empty())
        return makeError("no_instrument", "Choose an instrument first.");
    if (juce::String(text).trim().isEmpty())
        return makeError("no_description", "Write a description first.");
    cancelPolish();
    const json::Writer writer;
    auto params = writer.root();
    params.set("caption", juce::String(text).trim().substring(0, maxDescriptionLength).toStdString())
        .set("instrument", part);
    if (!current.analysisId.empty())
        params.set("analysis_id", current.analysisId);
    if (const auto bpm = hostNow().bpm; bpm && *bpm > 0.0)
        params.set("host_bpm", *bpm);
    polishState = Polish{.jobId = core.submitJob("prompt.polish", writer.toString()),
                         .source = text,
                         .result = {},
                         .checkJson = {},
                         .error = {}};
    announce();
    return {};
}

void Session::cancelPolish()
{
    if (!polishState.jobId.empty())
    {
        core.jobs().cancel(polishState.jobId);
        core.jobs().forget(polishState.jobId);
    }
    polishState = {};
    announce();
}

void Session::clearPolish()
{
    cancelPolish();
}

void Session::onPolishJob(const TrackedJob& job)
{
    if (!job.status.ended())
        return;
    if (job.status.state == JobStatus::State::succeeded && job.status.result)
    {
        if (auto result = json::Document::parse(*job.status.result); result.ok())
        {
            polishState.result = result.value().root()["caption"].asString().value_or("");
            polishState.checkJson = result.value().root()["check"].toJson();
        }
    }
    if (polishState.result.empty() && job.status.state != JobStatus::State::cancelled)
        polishState.error = job.status.error ? job.status.error->code : std::string("polish_failed");
    core.jobs().forget(polishState.jobId);
    polishState.jobId.clear();
    announce();
}

void Session::cancelGeneration()
{
    if (!running.jobId.empty())
        core.jobs().cancel(running.jobId);
}

// --- jobs --------------------------------------------------------------------------------------------------------

void Session::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    if (!analysisJob.empty())
    {
        if (const auto job = core.jobs().job(analysisJob))
            onAnalysisJob(*job);
    }
    if (!running.jobId.empty())
    {
        if (const auto job = core.jobs().job(running.jobId))
            onGenerationJob(*job);
    }
    if (!polishState.jobId.empty())
    {
        if (const auto job = core.jobs().job(polishState.jobId))
            onPolishJob(*job);
    }
    for (const auto& [takeId, jobId] : std::map(fits)) // a copy: onFitJob ends fits
    {
        if (const auto job = core.jobs().job(jobId))
            onFitJob(takeId, *job);
    }
    for (const auto& [takeId, jobId] : std::map(transcriptions)) // a copy: onNotesJob ends transcriptions
    {
        if (const auto job = core.jobs().job(jobId))
            onNotesJob(takeId, *job);
    }
}

std::optional<double> Session::projectTempoAt(double seconds) const
{
    const auto position = hostNow();
    // Without the project's tempo map or the host's tempo, Sideman cannot tell.
    if (!host.hasProjectTempoMap() && !position.bpm)
        return std::nullopt;
    return host.mapFor(position).bpmAt(seconds);
}

bool Session::tempoChanged(const std::string& id) const
{
    constexpr double tolerance = 0.005; // 0.5 % (plan §8.5 step 4)
    const auto* take = store.find(id);
    if (take == nullptr || take->bpm <= 0.0)
        return false;
    const auto now = projectTempoAt(take->startSeconds);
    return now && std::abs(*now - take->bpm) / take->bpm > tolerance;
}

bool Session::fitting(const std::string& id) const
{
    return fits.contains(id);
}

void Session::fitTake(const std::string& id)
{
    const auto* take = store.find(id);
    const auto target = take != nullptr ? projectTempoAt(take->startSeconds) : std::nullopt;
    if (take == nullptr || !target || fits.contains(id))
        return;
    const json::Writer writer;
    writer.root().set("take_path", take->file).set("from_bpm", take->bpm).set("to_bpm", *target);
    fits[id] = core.submitJob("audio.fit_tempo", writer.toString());
    announce();
}

std::optional<std::string> Session::takeFitFailure()
{
    return std::exchange(fitFailure, std::nullopt);
}

void Session::onFitJob(const std::string& takeId, const TrackedJob& job)
{
    if (!job.status.ended())
        return;
    const auto* take = store.find(takeId);
    if (job.status.state == JobStatus::State::succeeded && job.status.result && take != nullptr)
    {
        if (auto result = json::Document::parse(*job.status.result); result.ok())
        {
            auto fitted = *take;
            const auto root = result.value().root();
            fitted.file = root["take_path"].asString().value_or(take->file);
            fitted.bpm = take->bpm * root["ratio"].asNumber().value_or(1.0);
            fitted.lengthSeconds = root["duration_s"].asNumber().value_or(take->lengthSeconds);
            // The take stays on its beat: its start in seconds follows the new tempo.
            if (take->startQuarterNotes > 0.0)
                fitted.startSeconds = host.secondsAt(hostNow(), take->startQuarterNotes);
            fitted.notes.clear(); // the fitted take's notes are written out again
            overviews.erase(takeId);
            if (!store.update(fitted).ok())
            {
                fitFailure = takeId;
            }
            else
            {
                if (active == takeId)
                    loadActiveTake();
                if (preferences->values().notesAuto)
                    writeNotes(takeId);
            }
        }
    }
    else if (job.status.state == JobStatus::State::failed)
    {
        fitFailure = takeId;
    }
    core.jobs().forget(job.id);
    fits.erase(takeId);
    persist();
    announce();
}

std::string Session::tempoState() const
{
    std::string state;
    for (const auto& take : store.all())
        state += tempoChanged(take.id) ? '1' : '0';
    return state;
}

void Session::readKeyTimeline(const json::Value& key)
{
    current.changesKey = key["changes_key"].asBool().value_or(false);
    current.keySegments.clear();
    const auto segments = key["segments"];
    for (std::size_t i = 0; i < segments.size(); ++i)
    {
        const auto segment = segments.at(i);
        current.keySegments.push_back({.startSeconds = segment["start_s"].asNumber().value_or(0.0),
                                       .endSeconds = segment["end_s"].asNumber().value_or(0.0),
                                       .keyscale = segment["keyscale"].asString().value_or("")});
    }
}

void Session::onAnalysisJob(const TrackedJob& job)
{
    const auto& status = job.status;
    // The key arrives first, as the key phase's partial result (plan §6.4).
    if (status.partialResult && !status.ended())
    {
        if (auto partial = json::Document::parse(*status.partialResult); partial.ok())
        {
            const auto key = partial.value().root()["key"];
            if (key.exists() && !current.keyscale && !current.keyPinned)
            {
                current.keyscale = key["keyscale"].asString();
                current.keyConfidence = key["confidence"].asNumber().value_or(0.0);
                announce();
            }
        }
    }
    if (!status.ended())
        return;
    if (status.state == JobStatus::State::succeeded && status.result)
    {
        if (auto result = json::Document::parse(*status.result); result.ok())
        {
            const auto root = result.value().root();
            current.analysisId = root["analysis_id"].asString().value_or("");
            if (!current.keyPinned) // a key the user chose stays (UX_SPEC §6.5)
            {
                current.keyscale = root["key"]["keyscale"].asString();
                current.keyConfidence = root["key"]["confidence"].asNumber().value_or(0.0);
            }
            readKeyTimeline(root["key"]);
            current.caption = root["caption"].asString().value_or("");
            current.genres.clear();
            const auto genres = root["tags"]["genres"];
            for (std::size_t i = 0; i < genres.size(); ++i)
                current.genres.push_back(genres.at(i).asString().value_or(""));
            current.state = SongState::ready;
        }
    }
    else
    {
        current.state = SongState::failed;
        current.error = status.error ? status.error->code : std::string("analysis_failed");
    }
    core.jobs().forget(analysisJob);
    analysisJob.clear();
    persist();
    announce();
}

void Session::onGenerationJob(const TrackedJob& job)
{
    const auto& status = job.status;
    running.phase = status.phase.value_or(running.phase);
    running.step = status.step;
    running.total = status.total;
    running.etaSeconds = status.etaSeconds;
    if (!status.ended())
    {
        announce();
        return;
    }
    if (status.state == JobStatus::State::succeeded && status.result)
    {
        if (auto result = json::Document::parse(*status.result); result.ok())
        {
            const auto root = result.value().root();
            const auto list = root["takes"];
            std::string first;
            for (std::size_t i = 0; i < list.size(); ++i)
            {
                const auto entry = list.at(i);
                TakeInfo take;
                take.file = entry["path"].asString().value_or("");
                take.startSeconds = running.startSeconds;
                take.startQuarterNotes = host.quarterNotesAt(hostNow(), running.startSeconds);
                take.lengthSeconds = entry["duration_s"].asNumber().value_or(0.0);
                take.instrument = running.instrument;   // as generated, should the choice change meanwhile
                take.captionUsed = running.description; // the description as written, for Details and Copy
                take.created = juce::Time::getCurrentTime().toISO8601(false).toStdString();
                take.seed = entry["seed"].asInt64().value_or(0);
                take.quality = qualityName;
                take.bpm = running.bpm;
                take.timeSignature = signatureText(running.signature);
                take.keyscale = root["keyscale"].asString().value_or("");
                auto added = store.add(take);
                if (!added.ok())
                    continue;
                if (first.empty())
                    first = added.value().id;
                if (preferences->values().notesAuto)
                    writeNotes(added.value().id);
            }
            // Hear the first take automatically (a setting), or when nothing plays yet.
            if (!first.empty() && (preferences->values().autoSelect || store.find(active) == nullptr))
                active = first;
        }
        running = {};
        loadActiveTake();
    }
    else if (status.state == JobStatus::State::cancelled)
    {
        running = {};
        running.cancelled = true;
    }
    else
    {
        running.error = status.error ? status.error->code : std::string("generation_failed");
        running.jobId.clear();
    }
    core.jobs().forget(job.id);
    persist();
    announce();
}

void Session::timerCallback()
{
    player.collectGarbage();
    recorder.collectGarbage();
    if (recorder.state() == SongRecorder::State::finished)
    {
        finishListening();
        return;
    }
    // The host prepared playback at another rate (or for the first time since the take was loaded): the take plays at
    // the new rate from now on.
    if (constexpr double rateTolerance = 0.5;
        store.find(active) != nullptr && hostRate() > 0.0 && std::abs(hostRate() - loadedRate) > rateTolerance)
        loadActiveTake();
    // Waiting → listening happens on the audio thread, and the project's tempo can change at any time: tell the editor.
    const auto tempos = tempoState();
    if (const auto now = listenState(); now != lastListenState || tempos != lastTempoState)
    {
        lastListenState = now;
        lastTempoState = tempos;
        announce();
    }
}

// --- takes -------------------------------------------------------------------------------------------------------

void Session::setActiveTake(const std::string& id)
{
    active = id;
    loadActiveTake();
    persist();
    announce();
}

void Session::loadActiveTake()
{
    const auto* take = store.find(active);
    loadedRate = hostRate(); // also when the file is missing: it is tried again only when the rate changes
    const auto generation = ++loadGeneration;
    if (take == nullptr)
    {
        player.setTake(nullptr);
        return;
    }
    const juce::File file(juce::String(take->file));
    const double startSeconds = take->startSeconds;
    const double rate = loadedRate;
    loader.addJob(
        [this, file, startSeconds, rate, generation, flag = alive]
        {
            auto prepared = std::make_shared<std::unique_ptr<TakePlayer::Take>>(readTake(file, startSeconds, rate));
            juce::MessageManager::callAsync(
                [this, generation, flag, prepared]
                {
                    if (flag->load() && generation == loadGeneration)
                        player.setTake(std::move(*prepared));
                });
        });
}

const std::vector<float>& Session::takeOverview(const std::string& id)
{
    static const std::vector<float> none;
    if (const auto found = overviews.find(id); found != overviews.end())
        return found->second;
    const auto* take = store.find(id);
    if (take == nullptr || overviewsPending.contains(id))
        return none;
    overviewsPending.insert(id);
    loader.addJob(
        [this, id, file = juce::File(juce::String(take->file)), flag = alive]
        {
            auto peaks = std::make_shared<std::vector<float>>(readOverview(file));
            juce::MessageManager::callAsync(
                [this, id, flag, peaks]
                {
                    if (!flag->load())
                        return;
                    overviewsPending.erase(id);
                    overviews[id] = std::move(*peaks);
                    announce();
                });
        });
    return none;
}

std::vector<float> Session::readOverview(const juce::File& file)
{
    juce::AudioFormatManager readers; // the member is for the message thread
    readers.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(readers.createReaderFor(file));
    std::vector<float> peaks(overviewPeaks, 0.0f);
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return peaks;
    juce::AudioBuffer<float> audio(static_cast<int>(std::min(reader->numChannels, 2U)),
                                   static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    const auto frames = static_cast<std::size_t>(audio.getNumSamples());
    float loudest = 0.0f;
    for (std::size_t bucket = 0; bucket < overviewPeaks; ++bucket)
    {
        const auto from = bucket * frames / overviewPeaks;
        const auto to = std::min(frames, std::max((bucket + 1) * frames / overviewPeaks, from + 1));
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            peaks[bucket] = std::max(peaks[bucket],
                                     audio.getMagnitude(channel, static_cast<int>(from), static_cast<int>(to - from)));
        loudest = std::max(loudest, peaks[bucket]);
    }
    if (loudest > 0.0f)
    {
        for (float& peak : peaks)
            peak /= loudest;
    }
    return peaks;
}

std::unique_ptr<TakePlayer::Take> Session::readTake(const juce::File& file, double startSeconds, double hostRate)
{
    juce::AudioFormatManager readers; // the member is for the message thread
    readers.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader(readers.createReaderFor(file));
    if (reader == nullptr)
        return nullptr;
    juce::AudioBuffer<float> audio(static_cast<int>(std::min(reader->numChannels, 2U)),
                                   static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    // Before the host prepared playback the take keeps its own rate; it is loaded again once the host has one.
    return TakePlayer::prepare(audio, reader->sampleRate, hostRate > 0.0 ? hostRate : reader->sampleRate, startSeconds);
}

std::optional<Session::RemovedTake> Session::deleteTake(const std::string& id)
{
    const auto& all = store.all();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    if (found == all.end())
        return std::nullopt;
    RemovedTake removed{.take = *found,
                        .index = static_cast<std::size_t>(found - all.begin()),
                        .wasActive = active == id}; // before remove(): `id` may be the stored take's own
    overviews.erase(removed.take.id);
    store.remove(removed.take.id);
    if (removed.wasActive)
    {
        active = store.all().empty() ? std::string() : store.all().back().id;
        loadActiveTake();
    }
    persist();
    announce();
    return removed;
}

void Session::restoreTake(const RemovedTake& removed)
{
    store.insert(removed.take, removed.index);
    if (removed.wasActive)
    {
        active = removed.take.id;
        loadActiveTake();
    }
    persist();
    announce();
}

void Session::moveTake(const std::string& id, std::size_t index)
{
    store.move(id, index);
    persist();
    announce();
}

bool Session::canPlace() const
{
    return reaper.attached() && reaper.features().place;
}

bool Session::canPlayFrom() const
{
    return reaper.attached() && reaper.features().transport;
}

Result<void> Session::placeTake(const std::string& id)
{
    const auto* take = store.find(id);
    if (take == nullptr)
        return makeError("take_missing", "This take no longer exists.");
    const auto placed = reaper.placeOnOwnTrack(take->file, exportName(id), take->startSeconds, take->lengthSeconds);
    if (!placed.ok())
        return placed.error();
    return {};
}

Result<void> Session::playFromTake(const std::string& id)
{
    const auto* take = store.find(id);
    if (take == nullptr)
        return makeError("take_missing", "This take no longer exists.");
    setActiveTake(id);
    return reaper.playFrom(take->startSeconds);
}

std::string Session::exportName(const std::string& id) const
{
    const auto& all = store.all();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    if (found == all.end())
        return "Sideman take";
    std::string instrument = found->instrument;
    for (const auto& name : strings::instruments)
    {
        if (found->instrument == name.track)
            instrument = name.full;
    }
    std::string name =
        "Sideman " + instrument + " " + std::to_string(static_cast<int>(std::lround(found->bpm))) + "bpm";
    if (!found->keyscale.empty())
        name += " " + found->keyscale;
    return name + " take" + std::to_string(found - all.begin() + 1);
}

juce::File Session::exportsFolder() const
{
    return storage.value_or(StorageLocations{}).exportsDirectory();
}

bool Session::takeAudioPresent(const std::string& id) const
{
    const auto* take = store.find(id);
    return take != nullptr && juce::File(juce::String(take->file)).existsAsFile();
}

void Session::setEmbedTakes(bool embed)
{
    saved.embedTakes = embed;
    persist();
    announce();
}

void Session::refreshEmbedded()
{
    if (!saved.embedTakes)
    {
        saved.embedded.clear();
        return;
    }
    std::vector<EmbeddedTake> next;
    for (const auto& take : store.all())
    {
        if (const auto found = std::ranges::find(saved.embedded, take.id, &EmbeddedTake::takeId);
            found != saved.embedded.end())
            next.push_back(*found);
        else if (auto data = embedTake(juce::File(juce::String(take.file))); data.ok())
            next.push_back({.takeId = take.id, .data = std::move(data).value()});
    }
    saved.embedded = std::move(next);
}

void Session::keepTakes()
{
    if (const auto kept = store.keepTakes(); kept.ok() && kept.value() > 0)
        persist();
}

Result<juce::File> Session::exportTake(const std::string& id, const juce::File& target)
{
    const auto* take = store.find(id);
    if (take == nullptr)
        return makeError("take_missing", "This take no longer exists.");
    const std::unique_ptr<juce::AudioFormatReader> reader(
        formats.createReaderFor(juce::File(juce::String(take->file))));
    if (reader == nullptr)
        return makeError("take_missing", "The take's file is missing.");
    juce::AudioBuffer<float> audio(static_cast<int>(std::min(reader->numChannels, 2U)),
                                   static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    // A WAV at the host's rate, 24-bit, so it lines up wherever it is dropped (UX_SPEC §6.10).
    const double rate = hostRate() > 0.0 ? hostRate() : reader->sampleRate;
    const auto converted = TakePlayer::prepare(audio, reader->sampleRate, rate, 0.0);
    auto file = target;
    if (file == juce::File())
    {
        const auto exports = storage.value_or(StorageLocations{}).exportsDirectory();
        if (!exports.createDirectory())
            return makeError("write_failed", exports.getFullPathName().toStdString());
        file = exports.getNonexistentChildFile(juce::File::createLegalFileName(juce::String(exportName(id))), ".wav",
                                               false);
    }
    std::vector<float*> channels;
    for (auto& channel : converted->channels)
        channels.push_back(channel.data());
    const juce::AudioBuffer<float> output(channels.data(), static_cast<int>(channels.size()),
                                          static_cast<int>(converted->frames()));
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions{}
                                                  .withSampleRate(rate)
                                                  .withNumChannels(output.getNumChannels())
                                                  .withBitsPerSample(exportBits));
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(output, 0, output.getNumSamples()))
        return makeError("write_failed", file.getFileName().toStdString());
    return file;
}

// --- notes ----------------------------------------------------------------------------------------------------------

bool Session::hasNotes(std::string_view instrument)
{
    return instrument != "drums" && instrument != "percussion" && instrument != "fx";
}

Session::NotesState Session::notesState(const std::string& id) const
{
    const auto* take = store.find(id);
    if (take == nullptr || !hasNotes(take->instrument))
        return NotesState::unavailable;
    if (transcriptions.contains(id))
        return NotesState::writing;
    if (take->notes == "ready")
        return NotesState::ready;
    if (take->notes == "failed")
        return NotesState::failed;
    return NotesState::notWritten;
}

void Session::writeNotes(const std::string& id)
{
    const auto* take = store.find(id);
    if (take == nullptr || !hasNotes(take->instrument) || transcriptions.contains(id) || !takeAudioPresent(id))
        return;
    const auto bar = host.mapFor(hostNow()).barAt(take->startSeconds);
    const json::Writer writer;
    auto root = writer.root();
    root.set("take_path", take->file)
        .set("take_id", take->id)
        .set("instrument", take->instrument)
        .set("caption_used", take->captionUsed)
        .set("bpm", take->bpm)
        .set("time_signature", take->timeSignature.empty() ? std::string("4/4") : take->timeSignature)
        .set("start_bar", bar.bar)
        .set("start_beat_offset", std::max(0.0, bar.quarterNotesIntoBar));
    if (take->keyscale.empty())
        root.setNull("keyscale");
    else
        root.set("keyscale", take->keyscale);
    transcriptions[id] = core.submitJob("audio.transcribe", writer.toString());
    announce();
}

void Session::writeMissingNotes()
{
    if (!preferences->values().notesAuto)
        return;
    for (const auto& take : store.all())
    {
        if (notesState(take.id) == NotesState::notWritten)
            writeNotes(take.id);
    }
}

std::optional<std::string> Session::takeNotesFailure()
{
    return std::exchange(notesFailure, std::nullopt);
}

void Session::setNotes(const std::string& takeId, const std::string& state)
{
    store.setNotes(takeId, state);
}

void Session::onNotesJob(const std::string& takeId, const TrackedJob& job)
{
    if (!job.status.ended())
        return;
    if (store.find(takeId) != nullptr)
    {
        if (job.status.state == JobStatus::State::succeeded)
        {
            setNotes(takeId, "ready");
        }
        else if (job.status.state == JobStatus::State::failed)
        {
            setNotes(takeId, "failed");
            notesFailure = takeId;
        }
    }
    core.jobs().forget(job.id);
    transcriptions.erase(takeId);
    persist();
    announce();
}

Result<notation::Notes> Session::notes(const std::string& id) const
{
    const auto* take = store.find(id);
    if (take == nullptr || take->notes != "ready")
        return makeError("notes_missing", "This take's notes are not written out.");
    const auto file = juce::File(juce::String(take->file)).withFileExtension("notes.json");
    if (!file.existsAsFile())
        return makeError("notes_missing", "The take's notes file is missing: " + file.getFullPathName().toStdString());
    return notation::notesFromJson(file.loadFileAsString().toStdString());
}

int Session::takeNumber(const std::string& id) const
{
    const auto& all = store.all();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    return found == all.end() ? 1 : static_cast<int>(found - all.begin()) + 1;
}

Result<juce::File> Session::exportMidi(const std::string& id, const juce::File& target)
{
    const auto parsed = notes(id);
    if (!parsed.ok())
        return parsed.error();
    const auto& values = preferences->values();
    const auto bytes = notation::writeMidi(
        parsed.value(),
        {.quantised = values.midiQuantised, .pitchBends = values.pitchBends, .takeNumber = takeNumber(id)});
    auto file = target;
    if (file == juce::File{})
    {
        const auto folder = exportsFolder();
        if (!folder.createDirectory())
            return makeError("write_failed", folder.getFullPathName().toStdString());
        file = folder.getChildFile(juce::File::createLegalFileName(juce::String(exportName(id))) + ".mid");
    }
    if (!file.replaceWithData(bytes.data(), bytes.size()))
        return makeError("write_failed", file.getFileName().toStdString());
    return file;
}

Result<juce::File> Session::exportScore(const std::string& id, const juce::File& target)
{
    const auto parsed = notes(id);
    if (!parsed.ok())
        return parsed.error();
    std::string instrument = parsed.value().header.instrument;
    for (const auto& name : strings::instruments)
    {
        if (instrument == name.track)
            instrument = name.full;
    }
    const notation::ScoreOptions options{.instrumentName = instrument,
                                         .takeNumber = takeNumber(id),
                                         .software = "Sideman " + std::string(product::version),
                                         .encodingDate =
                                             juce::Time::getCurrentTime().formatted("%Y-%m-%d").toStdString()};
    const auto score = notation::writeMusicXml(parsed.value(), options);
    if (!target.replaceWithText(juce::String::fromUTF8(score.data(), static_cast<int>(score.size())), false, false,
                                "\n"))
        return makeError("write_failed", target.getFileName().toStdString());
    return target;
}

bool Session::canPlaceNotes() const
{
    return reaper.attached() && reaper.features().placeNotes;
}

Result<void> Session::placeNotes(const std::string& id)
{
    const auto parsed = notes(id);
    if (!parsed.ok())
        return parsed.error();
    const auto* take = store.find(id);
    std::string instrument = take->instrument;
    for (const auto& name : strings::instruments)
    {
        if (instrument == name.track)
            instrument = name.full;
    }
    std::vector<ReaperNote> placed;
    placed.reserve(parsed.value().played.size());
    for (const auto& note : parsed.value().played)
    {
        placed.push_back({.pitch = note.pitch,
                          .startSeconds = take->startSeconds + note.startSeconds,
                          .endSeconds = take->startSeconds + note.endSeconds,
                          .velocity = note.velocity});
    }
    return reaper.placeNotesOnNewTrack(instrument + " notes (Sideman)", take->startSeconds,
                                       take->startSeconds + take->lengthSeconds, placed);
}
} // namespace sideman
