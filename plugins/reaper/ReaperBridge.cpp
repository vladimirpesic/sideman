#include "reaper/ReaperBridge.h"

#include <juce_core/juce_core.h>
#include <pluginterfaces/base/funknown.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <type_traits>

// REAPER's VST3 interface (reaper-sdk, as copied into JUCE's examples): declared in its own namespace with the
// Steinberg types it expects.
namespace reaper_vst3
{
using namespace Steinberg; // NOLINT(google-build-using-namespace): the header names Steinberg types unqualified
#include <reaper_vst3_interfaces.h>
} // namespace reaper_vst3

namespace sideman
{
namespace
{
// REAPER's types, used only through pointers.
struct ReaProject;
struct MediaTrack;
struct MediaItem;
struct MediaItemTake;
struct AudioAccessor;
struct PCM_source;

constexpr int projectParent = 3;
constexpr int trackParent = 1;
constexpr int drumChannel = 9; // MIDI channel 10
constexpr int framesPerRead = 4096;

// REAPER's extension API for CLAP plugins: the host extension "cockos.reaper_extension" is a reaper_plugin_info_t
// (reaper-sdk reaper_plugin.h, ec0c1dc), of which the bridge uses GetFunc; the plugin's track, take and project come
// from clap_get_reaper_context(host, sel), itself a function of that API.
struct ReaperPluginInfo
{
    int callerVersion;
    void* mainWindow;
    int (*Register)(const char* name, void* info);
    void* (*GetFunc)(const char* name);
};

using ClapContextFunction = void* (*)(const void* clapHost, int sel);

// A function of REAPER's API from the address getReaperApi returned, which gives functions as void* (like dlsym).
template <typename Function>
Function functionAt(void* address)
{
    static_assert(std::is_pointer_v<Function> && sizeof(Function) == sizeof(void*));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the API hands out its functions as void*
    return reinterpret_cast<Function>(address);
}
} // namespace

struct ReaperBridge::Api
{
    // The way in: the VST3 version's host interface, or the CLAP version's extension, context function and host.
    reaper_vst3::IReaperHostApplication* host = nullptr;
    const ReaperPluginInfo* clapInfo = nullptr;
    ClapContextFunction clapContext = nullptr;
    const void* clapHost = nullptr;

    // Project and tracks.
    int (*CountTracks)(ReaProject*) = nullptr;
    MediaTrack* (*GetTrack)(ReaProject*, int) = nullptr;
    bool (*GetSetMediaTrackInfo_String)(MediaTrack*, const char*, char*, bool) = nullptr;
    double (*GetMediaTrackInfo_Value)(MediaTrack*, const char*) = nullptr;
    void (*GetProjectPathEx)(ReaProject*, char*, int) = nullptr;
    double (*GetProjectLength)(ReaProject*) = nullptr;
    // Time.
    double (*TimeMap2_QNToTime)(ReaProject*, double) = nullptr;
    void (*TimeMap_GetTimeSigAtTime)(ReaProject*, double, int*, int*, double*) = nullptr;
    int (*CountTempoTimeSigMarkers)(ReaProject*) = nullptr;
    bool (*GetTempoTimeSigMarker)(ReaProject*, int, double*, int*, double*, double*, int*, int*, bool*) = nullptr;
    void (*GetSet_LoopTimeRange2)(ReaProject*, bool, bool, double*, double*, bool) = nullptr;
    // Audio.
    AudioAccessor* (*CreateTrackAudioAccessor)(MediaTrack*) = nullptr;
    int (*GetAudioAccessorSamples)(AudioAccessor*, int, int, double, int, double*) = nullptr;
    void (*DestroyAudioAccessor)(AudioAccessor*) = nullptr;
    // Items and MIDI.
    int (*CountTrackMediaItems)(MediaTrack*) = nullptr;
    MediaItem* (*GetTrackMediaItem)(MediaTrack*, int) = nullptr;
    double (*GetMediaItemInfo_Value)(MediaItem*, const char*) = nullptr;
    MediaItemTake* (*GetActiveTake)(MediaItem*) = nullptr;
    bool (*TakeIsMIDI)(MediaItemTake*) = nullptr;
    int (*MIDI_CountEvts)(MediaItemTake*, int*, int*, int*) = nullptr;
    bool (*MIDI_GetNote)(MediaItemTake*, int, bool*, bool*, double*, double*, int*, int*, int*) = nullptr;
    double (*MIDI_GetProjTimeFromPPQPos)(MediaItemTake*, double) = nullptr;
    // Undo.
    void (*Undo_BeginBlock2)(ReaProject*) = nullptr;
    void (*Undo_EndBlock2)(ReaProject*, const char*, int) = nullptr;
    // Placing (Place on track, P7.6).
    MediaItem* (*AddMediaItemToTrack)(MediaTrack*) = nullptr;
    MediaItemTake* (*AddTakeToMediaItem)(MediaItem*) = nullptr;
    PCM_source* (*PCM_Source_CreateFromFile)(const char*) = nullptr;
    bool (*SetMediaItemTake_Source)(MediaItemTake*, PCM_source*) = nullptr;
    bool (*SetMediaItemInfo_Value)(MediaItem*, const char*, double) = nullptr;
    bool (*GetSetMediaItemTakeInfo_String)(MediaItemTake*, const char*, char*, bool) = nullptr;
    void (*UpdateArrange)() = nullptr;
    // Placing notes (Place notes on new track, P8.7).
    MediaItem* (*CreateNewMIDIItemInProj)(MediaTrack*, double, double, const bool*) = nullptr;
    bool (*MIDI_InsertNote)(MediaItemTake*, bool, bool, double, double, int, int, int, const bool*) = nullptr;
    double (*MIDI_GetPPQPosFromProjTime)(MediaItemTake*, double) = nullptr;
    bool (*MIDI_Sort)(MediaItemTake*) = nullptr;
    void (*InsertTrackAtIndex)(int, bool) = nullptr;
    // Transport (▶ Play from the take's start).
    void (*OnPlayButtonEx)(ReaProject*) = nullptr;
    void (*SetEditCurPos2)(ReaProject*, double, bool, bool) = nullptr;

    ReaperFeatures features;

    [[nodiscard]] bool attached() const noexcept { return host != nullptr || clapContext != nullptr; }

    // A function by name: getReaperApi in VST3, GetFunc in CLAP.
    [[nodiscard]] void* function(const char* name) const
    {
        if (host != nullptr)
            return host->getReaperApi(name);
        return clapInfo != nullptr && clapInfo->GetFunc != nullptr ? clapInfo->GetFunc(name) : nullptr;
    }

    // The plugin's track (1), take (2) or project (3): getReaperParent in VST3, clap_get_reaper_context in CLAP.
    [[nodiscard]] void* parent(int sel) const
    {
        if (host != nullptr)
            return host->getReaperParent(static_cast<Steinberg::uint32>(sel));
        return clapContext != nullptr ? clapContext(clapHost, sel) : nullptr;
    }

    template <typename Function>
    void resolve(Function& function, const char* name)
    {
        function = functionAt<Function>(this->function(name));
    }

    void resolveRaw(void*& address, const char* name) const { address = function(name); }

    void resolveAll()
    {
        resolve(CountTracks, "CountTracks");
        resolve(GetTrack, "GetTrack");
        resolve(GetSetMediaTrackInfo_String, "GetSetMediaTrackInfo_String");
        resolve(GetMediaTrackInfo_Value, "GetMediaTrackInfo_Value");
        resolve(GetProjectPathEx, "GetProjectPathEx");
        resolve(GetProjectLength, "GetProjectLength");
        resolve(TimeMap2_QNToTime, "TimeMap2_QNToTime");
        resolve(TimeMap_GetTimeSigAtTime, "TimeMap_GetTimeSigAtTime");
        resolve(CountTempoTimeSigMarkers, "CountTempoTimeSigMarkers");
        resolve(GetTempoTimeSigMarker, "GetTempoTimeSigMarker");
        resolve(GetSet_LoopTimeRange2, "GetSet_LoopTimeRange2");
        resolve(CreateTrackAudioAccessor, "CreateTrackAudioAccessor");
        resolve(GetAudioAccessorSamples, "GetAudioAccessorSamples");
        resolve(DestroyAudioAccessor, "DestroyAudioAccessor");
        resolve(CountTrackMediaItems, "CountTrackMediaItems");
        resolve(GetTrackMediaItem, "GetTrackMediaItem");
        resolve(GetMediaItemInfo_Value, "GetMediaItemInfo_Value");
        resolve(GetActiveTake, "GetActiveTake");
        resolve(TakeIsMIDI, "TakeIsMIDI");
        resolve(MIDI_CountEvts, "MIDI_CountEvts");
        resolve(MIDI_GetNote, "MIDI_GetNote");
        resolve(MIDI_GetProjTimeFromPPQPos, "MIDI_GetProjTimeFromPPQPos");
        resolve(Undo_BeginBlock2, "Undo_BeginBlock2");
        resolve(Undo_EndBlock2, "Undo_EndBlock2");
        resolve(AddMediaItemToTrack, "AddMediaItemToTrack");
        resolve(AddTakeToMediaItem, "AddTakeToMediaItem");
        resolve(PCM_Source_CreateFromFile, "PCM_Source_CreateFromFile");
        resolve(SetMediaItemTake_Source, "SetMediaItemTake_Source");
        resolve(SetMediaItemInfo_Value, "SetMediaItemInfo_Value");
        resolve(GetSetMediaItemTakeInfo_String, "GetSetMediaItemTakeInfo_String");
        resolve(UpdateArrange, "UpdateArrange");
        resolve(CreateNewMIDIItemInProj, "CreateNewMIDIItemInProj");
        resolve(MIDI_InsertNote, "MIDI_InsertNote");
        resolve(MIDI_GetPPQPosFromProjTime, "MIDI_GetPPQPosFromProjTime");
        resolve(MIDI_Sort, "MIDI_Sort");
        resolve(InsertTrackAtIndex, "InsertTrackAtIndex");
        resolve(OnPlayButtonEx, "OnPlayButtonEx");
        resolve(SetEditCurPos2, "SetEditCurPos2");

        features.project = CountTracks != nullptr && GetTrack != nullptr && GetSetMediaTrackInfo_String != nullptr
                           && GetMediaTrackInfo_Value != nullptr && GetProjectPathEx != nullptr;
        features.grab = features.project && GetSet_LoopTimeRange2 != nullptr && CreateTrackAudioAccessor != nullptr
                        && GetAudioAccessorSamples != nullptr && DestroyAudioAccessor != nullptr;
        features.notes = features.project && CountTrackMediaItems != nullptr && GetTrackMediaItem != nullptr
                         && GetMediaItemInfo_Value != nullptr && GetActiveTake != nullptr && TakeIsMIDI != nullptr
                         && MIDI_CountEvts != nullptr && MIDI_GetNote != nullptr
                         && MIDI_GetProjTimeFromPPQPos != nullptr;
        features.tempoMap = CountTempoTimeSigMarkers != nullptr && GetTempoTimeSigMarker != nullptr
                            && TimeMap_GetTimeSigAtTime != nullptr;
        features.undo = Undo_BeginBlock2 != nullptr && Undo_EndBlock2 != nullptr;
        features.place = features.project && features.undo && AddMediaItemToTrack != nullptr
                         && AddTakeToMediaItem != nullptr && PCM_Source_CreateFromFile != nullptr
                         && SetMediaItemTake_Source != nullptr && SetMediaItemInfo_Value != nullptr
                         && GetSetMediaItemTakeInfo_String != nullptr && UpdateArrange != nullptr;
        features.placeNotes = features.project && features.undo && CreateNewMIDIItemInProj != nullptr
                              && MIDI_InsertNote != nullptr && MIDI_GetPPQPosFromProjTime != nullptr
                              && MIDI_Sort != nullptr && InsertTrackAtIndex != nullptr && GetActiveTake != nullptr
                              && GetSetMediaItemTakeInfo_String != nullptr && UpdateArrange != nullptr;
        features.transport = OnPlayButtonEx != nullptr && SetEditCurPos2 != nullptr;
    }

    [[nodiscard]] ReaProject* project() const { return static_cast<ReaProject*>(parent(projectParent)); }

    [[nodiscard]] MediaTrack* ownTrack() const { return static_cast<MediaTrack*>(parent(trackParent)); }
};

ReaperBridge::ReaperBridge(std::function<bool()> messageThread)
    : onMessageThread(std::move(messageThread))
    , api(std::make_unique<Api>())
{
}

ReaperBridge::~ReaperBridge()
{
    if (api->host != nullptr)
        api->host->release();
}

void ReaperBridge::attachVst3Host(void* hostApplication)
{
    if (hostApplication == nullptr || api->attached())
        return;
    auto* unknown = static_cast<Steinberg::FUnknown*>(hostApplication);
    void* object = nullptr;
    const auto* interfaceId = static_cast<const char*>(reaper_vst3::IReaperHostApplication_iid);
    if (unknown->queryInterface(interfaceId, &object) != Steinberg::kResultOk || object == nullptr)
        return;
    api->host = static_cast<reaper_vst3::IReaperHostApplication*>(object);
    api->resolveAll();
}

void ReaperBridge::attachClapHost(const void* reaperExtension, const void* clapHost)
{
    if (reaperExtension == nullptr || clapHost == nullptr || api->attached())
        return;
    const auto* info = static_cast<const ReaperPluginInfo*>(reaperExtension);
    if (info->GetFunc == nullptr)
        return;
    auto context = functionAt<ClapContextFunction>(info->GetFunc("clap_get_reaper_context"));
    if (context == nullptr)
        return;
    api->clapInfo = info;
    api->clapContext = context;
    api->clapHost = clapHost;
    api->resolveAll();
}

bool ReaperBridge::attached() const noexcept
{
    return api->attached();
}

ReaperFeatures ReaperBridge::features() const noexcept
{
    return api->features;
}

Result<void> ReaperBridge::usable(bool feature) const
{
    if (!api->attached())
        return makeError("not_in_reaper", "The plugin is not running in REAPER.");
    if (!onMessageThread())
        return makeError("not_message_thread", "REAPER's API is used from the message thread only.");
    if (!feature)
        return makeError("reaper_function_missing", "This REAPER does not offer a function this needs.");
    if (api->project() == nullptr)
        return makeError("reaper_failed", "REAPER did not name the plugin's project.");
    return {};
}

Result<std::vector<ReaperTrack>> ReaperBridge::tracks() const
{
    if (const auto ready = usable(api->features.project); !ready.ok())
        return ready.error();
    auto* project = api->project();
    auto* own = api->ownTrack();
    std::vector<ReaperTrack> found;
    const int count = api->CountTracks(project);
    for (int i = 0; i < count; ++i)
    {
        auto* track = api->GetTrack(project, i);
        if (track == nullptr)
            continue;
        std::array<char, 512> name{};
        api->GetSetMediaTrackInfo_String(track, "P_NAME", name.data(), false);
        std::array<char, 64> guid{};
        api->GetSetMediaTrackInfo_String(track, "GUID", guid.data(), false);
        found.push_back({.handle = track,
                         .number = i + 1,
                         .name = std::string(name.data()),
                         .muted = api->GetMediaTrackInfo_Value(track, "B_MUTE") > 0.5,
                         .own = track == own,
                         .guid = std::string(guid.data())});
    }
    return found;
}

std::optional<double> ReaperBridge::projectLength() const
{
    if (!attached() || api->GetProjectLength == nullptr)
        return std::nullopt;
    const double length = api->GetProjectLength(nullptr);
    return length > 0.0 ? std::optional(length) : std::nullopt;
}

Result<ReaperSection> ReaperBridge::section(double longestSeconds) const
{
    if (const auto ready = usable(api->features.grab); !ready.ok())
        return ready.error();
    auto* project = api->project();
    const auto bounded = [&](double start, double end, ReaperSection::Source source)
    {
        return ReaperSection{
            .startSeconds = start, .endSeconds = std::min(end, start + longestSeconds), .source = source};
    };
    double start = 0.0;
    double end = 0.0;
    api->GetSet_LoopTimeRange2(project, false, false, &start, &end, false);
    if (end - start > 1e-6)
        return bounded(start, end, ReaperSection::Source::timeSelection);
    api->GetSet_LoopTimeRange2(project, false, true, &start, &end, false);
    if (end - start > 1e-6)
        return bounded(start, end, ReaperSection::Source::loop);
    const double length = api->GetProjectLength != nullptr ? api->GetProjectLength(project) : 0.0;
    return bounded(0.0, length > 0.0 ? length : longestSeconds, ReaperSection::Source::projectStart);
}

Result<GrabbedAudio> ReaperBridge::readTracks(const std::vector<ReaperTrack>& tracks, const ReaperSection& section,
                                              int sampleRate) const
{
    if (const auto ready = usable(api->features.grab); !ready.ok())
        return ready.error();
    const auto frames =
        static_cast<std::size_t>(std::llround((section.endSeconds - section.startSeconds) * sampleRate));
    GrabbedAudio audio{.sampleRate = sampleRate, .channels = 2, .samples = std::vector<float>(frames * 2, 0.0F)};
    std::vector<double> block(static_cast<std::size_t>(framesPerRead) * 2);
    for (const auto& track : tracks)
    {
        auto* accessor = api->CreateTrackAudioAccessor(static_cast<MediaTrack*>(track.handle));
        if (accessor == nullptr)
            return makeError("reaper_failed", "REAPER could not read the track \"" + track.name + "\".");
        for (std::size_t done = 0; done < frames; done += framesPerRead)
        {
            const auto count = static_cast<int>(std::min<std::size_t>(framesPerRead, frames - done));
            const double at = section.startSeconds + (static_cast<double>(done) / sampleRate);
            std::ranges::fill(block, 0.0);
            if (api->GetAudioAccessorSamples(accessor, sampleRate, 2, at, count, block.data()) < 0)
            {
                api->DestroyAudioAccessor(accessor);
                return makeError("reaper_failed", "REAPER could not read the track \"" + track.name + "\".");
            }
            for (std::size_t i = 0; i < static_cast<std::size_t>(count) * 2; ++i)
                audio.samples[(done * 2) + i] += static_cast<float>(block[i]);
        }
        api->DestroyAudioAccessor(accessor);
    }
    return audio;
}

Result<std::vector<ReaperNote>> ReaperBridge::notes(const std::vector<ReaperTrack>& tracks,
                                                    const ReaperSection& section) const
{
    if (const auto ready = usable(api->features.notes); !ready.ok())
        return ready.error();
    std::vector<ReaperNote> found;
    for (const auto& track : tracks)
    {
        auto* mediaTrack = static_cast<MediaTrack*>(track.handle);
        const int items = api->CountTrackMediaItems(mediaTrack);
        for (int i = 0; i < items; ++i)
        {
            auto* item = api->GetTrackMediaItem(mediaTrack, i);
            const double itemStart = api->GetMediaItemInfo_Value(item, "D_POSITION");
            const double itemEnd = itemStart + api->GetMediaItemInfo_Value(item, "D_LENGTH");
            if (itemEnd <= section.startSeconds || itemStart >= section.endSeconds
                || api->GetMediaItemInfo_Value(item, "B_MUTE") > 0.5)
                continue;
            auto* take = api->GetActiveTake(item);
            if (take == nullptr || !api->TakeIsMIDI(take))
                continue;
            int noteCount = 0;
            int controllers = 0;
            int texts = 0;
            api->MIDI_CountEvts(take, &noteCount, &controllers, &texts);
            for (int n = 0; n < noteCount; ++n)
            {
                bool selected = false;
                bool muted = false;
                double startPpq = 0.0;
                double endPpq = 0.0;
                int channel = 0;
                int pitch = 0;
                int velocity = 0;
                if (!api->MIDI_GetNote(take, n, &selected, &muted, &startPpq, &endPpq, &channel, &pitch, &velocity)
                    || muted || channel == drumChannel)
                    continue;
                // A note sounds only inside its item, and Sideman uses the part inside the section.
                const double start =
                    std::max({api->MIDI_GetProjTimeFromPPQPos(take, startPpq), itemStart, section.startSeconds});
                const double end =
                    std::min({api->MIDI_GetProjTimeFromPPQPos(take, endPpq), itemEnd, section.endSeconds});
                if (end <= start)
                    continue;
                found.push_back({.pitch = pitch,
                                 .startSeconds = start - section.startSeconds,
                                 .endSeconds = end - section.startSeconds,
                                 .velocity = velocity});
            }
        }
    }
    std::ranges::sort(
        found, [](const ReaperNote& a, const ReaperNote& b)
        { return a.startSeconds != b.startSeconds ? a.startSeconds < b.startSeconds : a.pitch < b.pitch; });
    return found;
}

Result<TempoMap> ReaperBridge::tempoMap() const
{
    if (const auto ready = usable(api->features.tempoMap); !ready.ok())
        return ready.error();
    auto* project = api->project();
    const int count = api->CountTempoTimeSigMarkers(project);
    // Before the first marker (or without any) the project's own tempo and time signature play: they lead the list and
    // give way to a marker at the very start (built front to back, without inserting at the front).
    int startNumerator = 4;
    int startDenominator = 4;
    double startBpm = 120.0;
    api->TimeMap_GetTimeSigAtTime(project, 0.0, &startNumerator, &startDenominator, &startBpm);
    std::vector<TempoMarker> markers;
    markers.reserve(static_cast<std::size_t>(std::max(count, 0)) + 1);
    markers.push_back(
        TempoMarker{.seconds = 0.0,
                    .bpm = startBpm,
                    .signature = TimeSignature{.numerator = startNumerator, .denominator = startDenominator},
                    .gradual = false});
    for (int i = 0; i < count; ++i)
    {
        double seconds = 0.0;
        int measure = 0;
        double beat = 0.0;
        double bpm = 0.0;
        int numerator = 0;
        int denominator = 0;
        bool gradual = false;
        if (!api->GetTempoTimeSigMarker(project, i, &seconds, &measure, &beat, &bpm, &numerator, &denominator,
                                        &gradual))
            continue;
        TempoMarker marker{.seconds = seconds, .bpm = bpm, .signature = std::nullopt, .gradual = gradual};
        if (numerator > 0 && denominator > 0)
            marker.signature = TimeSignature{.numerator = numerator, .denominator = denominator};
        markers.push_back(marker);
    }
    if (markers.size() > 1 && markers[1].seconds <= 1e-9)
        markers.erase(markers.begin());
    return TempoMap::fromMarkers(std::move(markers));
}

Result<std::string> ReaperBridge::projectMediaPath() const
{
    if (const auto ready = usable(api->features.project); !ready.ok())
        return ready.error();
    std::array<char, 4096> path{};
    api->GetProjectPathEx(api->project(), path.data(), static_cast<int>(path.size()));
    if (path.front() == '\0')
        return makeError("reaper_failed", "REAPER did not name the project's media folder.");
    return std::string(path.data());
}

Result<void> ReaperBridge::setTrackName(const ReaperTrack& track, const std::string& name) const
{
    if (const auto ready = usable(api->features.project); !ready.ok())
        return ready;
    std::vector<char> text(name.begin(), name.end());
    text.push_back('\0');
    if (!api->GetSetMediaTrackInfo_String(static_cast<MediaTrack*>(track.handle), "P_NAME", text.data(), true))
        return makeError("reaper_failed", "REAPER did not rename the track.");
    return {};
}

Result<std::string> ReaperBridge::placeOnOwnTrack(const std::string& file, const std::string& itemName,
                                                  double startSeconds, double lengthSeconds) const
{
    if (const auto ready = usable(api->features.place); !ready.ok())
        return ready.error();
    auto* track = api->ownTrack();
    if (track == nullptr)
        return makeError("reaper_failed", "REAPER did not name Sideman's track.");
    // The take's audio goes into the project's media folder, so the project keeps working without Sideman.
    const auto media = projectMediaPath();
    if (!media.ok())
        return media.error();
    const juce::File folder{juce::String(media.value())};
    const juce::File source{juce::String(file)};
    if (!folder.createDirectory())
        return makeError("write_failed", "Cannot create the project's media folder " + media.value());
    const auto target =
        folder.getNonexistentChildFile(juce::File::createLegalFileName(juce::String(itemName)), ".wav", false);
    if (!source.copyFileTo(target))
        return makeError("write_failed", "Cannot copy the take into " + media.value());
    const auto path = target.getFullPathName().toStdString();
    bool placed = false;
    const auto edited = undoable("Sideman: place " + itemName,
                                 [&]
                                 {
                                     auto* item = api->AddMediaItemToTrack(track);
                                     auto* take = item != nullptr ? api->AddTakeToMediaItem(item) : nullptr;
                                     auto* pcm =
                                         take != nullptr ? api->PCM_Source_CreateFromFile(path.c_str()) : nullptr;
                                     if (pcm == nullptr || !api->SetMediaItemTake_Source(take, pcm))
                                         return;
                                     api->SetMediaItemInfo_Value(item, "D_POSITION", startSeconds);
                                     api->SetMediaItemInfo_Value(item, "D_LENGTH", lengthSeconds);
                                     std::vector<char> name(itemName.begin(), itemName.end());
                                     name.push_back('\0');
                                     api->GetSetMediaItemTakeInfo_String(take, "P_NAME", name.data(), true);
                                     placed = true;
                                 });
    if (!edited.ok())
        return edited.error();
    api->UpdateArrange();
    if (!placed)
        return makeError("reaper_failed", "REAPER did not accept the new item.");
    return path;
}

Result<void> ReaperBridge::placeNotesOnNewTrack(const std::string& trackName, double startSeconds, double endSeconds,
                                                const std::vector<ReaperNote>& notes) const
{
    if (const auto ready = usable(api->features.placeNotes); !ready.ok())
        return ready;
    auto* own = api->ownTrack();
    if (own == nullptr)
        return makeError("reaper_failed", "REAPER did not name Sideman's track.");
    auto* project = api->project();
    // IP_TRACKNUMBER counts from 1, so it is also the 0-based index just below Sideman's track.
    const auto below = static_cast<int>(api->GetMediaTrackInfo_Value(own, "IP_TRACKNUMBER"));
    bool placed = false;
    const auto edited = undoable(
        "Sideman: place " + trackName,
        [&]
        {
            api->InsertTrackAtIndex(below, true);
            auto* track = api->GetTrack(project, below);
            if (track == nullptr)
                return;
            std::vector<char> name(trackName.begin(), trackName.end());
            name.push_back('\0');
            api->GetSetMediaTrackInfo_String(track, "P_NAME", name.data(), true);
            auto* item = api->CreateNewMIDIItemInProj(track, startSeconds, endSeconds, nullptr);
            auto* take = item != nullptr ? api->GetActiveTake(item) : nullptr;
            if (take == nullptr)
                return;
            api->GetSetMediaItemTakeInfo_String(take, "P_NAME", name.data(), true);
            const bool noSort = true;
            for (const auto& note : notes)
            {
                api->MIDI_InsertNote(take, false, false, api->MIDI_GetPPQPosFromProjTime(take, note.startSeconds),
                                     api->MIDI_GetPPQPosFromProjTime(take, note.endSeconds), 0, note.pitch,
                                     note.velocity, &noSort);
            }
            api->MIDI_Sort(take);
            placed = true;
        });
    if (!edited.ok())
        return edited.error();
    api->UpdateArrange();
    if (!placed)
        return makeError("reaper_failed", "REAPER did not accept the new track.");
    return {};
}

Result<void> ReaperBridge::playFrom(double seconds) const
{
    if (const auto ready = usable(api->features.transport); !ready.ok())
        return ready;
    auto* project = api->project();
    api->SetEditCurPos2(project, seconds, true, true);
    api->OnPlayButtonEx(project);
    return {};
}

Result<void> ReaperBridge::undoable(const std::string& description, const std::function<void()>& edit) const
{
    if (const auto ready = usable(api->features.undo); !ready.ok())
        return ready;
    auto* project = api->project();
    api->Undo_BeginBlock2(project);
    edit();
    api->Undo_EndBlock2(project, description.c_str(), -1);
    return {};
}
} // namespace sideman
