// The ReaperBridge probe for the T8 REAPER acceptance test (task P6.2, plan §10.2): a test-only VST3 and CLAP, never
// shipped.
// Once REAPER has placed it on a track it runs every bridge function on the message thread, writes what they returned
// to the file named by SIDEMAN_REAPER_PROBE_REPORT, and leaves the checking to tools/reaper/acceptance.py.

#include "common/Json.h"
#include "reaper/ReaperBridge.h"

#include <clap-juce-extensions/clap-juce-extensions.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <future>
#include <thread>

namespace
{
using namespace sideman;

constexpr int probeSampleRate = 48'000;
constexpr int pollMilliseconds = 100;

const char* sourceName(ReaperSection::Source source)
{
    switch (source)
    {
    case ReaperSection::Source::timeSelection:
        return "time_selection";
    case ReaperSection::Source::loop:
        return "loop";
    case ReaperSection::Source::projectStart:
        break;
    }
    return "project_start";
}

void writeFeatures(json::Node root, const ReaperFeatures& features)
{
    root.set("project", features.project)
        .set("grab", features.grab)
        .set("notes", features.notes)
        .set("tempo_map", features.tempoMap)
        .set("undo", features.undo)
        .set("place", features.place)
        .set("place_notes", features.placeNotes)
        .set("transport", features.transport);
}

void writeAudio(json::Node root, const GrabbedAudio& audio)
{
    double left = 0.0;
    double right = 0.0;
    for (std::size_t i = 0; i + 1 < audio.samples.size(); i += 2)
    {
        left += static_cast<double>(audio.samples[i]) * audio.samples[i];
        right += static_cast<double>(audio.samples[i + 1]) * audio.samples[i + 1];
    }
    const auto frames = static_cast<double>(audio.samples.size()) / 2.0;
    root.set("frames", static_cast<std::int64_t>(audio.samples.size() / 2))
        .set("channels", audio.channels)
        .set("sample_rate", audio.sampleRate)
        .set("rms_left", frames > 0 ? std::sqrt(left / frames) : 0.0)
        .set("rms_right", frames > 0 ? std::sqrt(right / frames) : 0.0);
}

// One second of a 220 Hz sine at 48 kHz, as a take file to place.
bool writeTestTake(const juce::File& file)
{
    constexpr double rate = 48'000.0;
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate));
    for (int frame = 0; frame < audio.getNumSamples(); ++frame)
    {
        const auto value =
            0.25f * static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * 220.0 * frame / rate));
        audio.setSample(0, frame, value);
        audio.setSample(1, frame, value);
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(rate).withNumChannels(2).withBitsPerSample(24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

// Everything the bridge reports, as JSON.
std::string probe(const ReaperBridge& bridge, const char* format)
{
    const json::Writer writer;
    auto root = writer.root();
    root.set("format", format).set("attached", bridge.attached());
    writeFeatures(root.setObject("features"), bridge.features());
    const auto tracks = bridge.tracks();
    if (!tracks.ok())
    {
        root.set("error", tracks.error().code);
        return writer.toString();
    }
    std::vector<ReaperTrack> chosen;
    ReaperTrack own;
    auto trackList = root.setArray("tracks");
    for (const auto& track : tracks.value())
    {
        trackList.appendObject()
            .set("number", track.number)
            .set("name", track.name)
            .set("muted", track.muted)
            .set("own", track.own);
        if (track.own)
            own = track;
        else if (!track.muted)
            chosen.push_back(track);
    }
    const auto section = bridge.section(240.0);
    if (section.ok())
    {
        root.setObject("section")
            .set("start_s", section.value().startSeconds)
            .set("end_s", section.value().endSeconds)
            .set("source", sourceName(section.value().source));
        if (const auto audio = bridge.readTracks(chosen, section.value(), probeSampleRate); audio.ok())
            writeAudio(root.setObject("grab"), audio.value());
        if (const auto notes = bridge.notes(chosen, section.value()); notes.ok())
        {
            auto list = root.setArray("notes");
            for (const auto& note : notes.value())
            {
                list.appendObject()
                    .set("pitch", note.pitch)
                    .set("start_s", note.startSeconds)
                    .set("end_s", note.endSeconds)
                    .set("velocity", note.velocity);
            }
        }
    }
    if (const auto map = bridge.tempoMap(); map.ok())
    {
        root.setObject("tempo")
            .set("markers", static_cast<std::int64_t>(map.value().markers().size()))
            .set("bpm_at_11_s", map.value().bpmAt(11.0))
            .set("seconds_at_qn_24", map.value().secondsAt(24.0));
    }
    if (const auto path = bridge.projectMediaPath(); path.ok())
        root.set("media_path", path.value());
    // Place on track: a one-second WAV, placed at 2 s on the probe's track (the script lists the track's items).
    const auto wav = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getNonexistentChildFile("sideman-probe-take", ".wav", false);
    auto place = root.setObject("place");
    if (writeTestTake(wav))
    {
        const auto placed =
            bridge.placeOnOwnTrack(wav.getFullPathName().toStdString(), "Sideman probe take1", 2.0, 1.0);
        place.set("ok", placed.ok()).set("path", placed.ok() ? placed.value() : placed.error().code);
        wav.deleteFile();
    }
    // Place notes on new track: two notes from 4 s to 6 s on a track below the probe's (the script lists it).
    const auto placedNotes =
        bridge.placeNotesOnNewTrack("Bass notes (Sideman)", 4.0, 6.0,
                                    {{.pitch = 40, .startSeconds = 4.0, .endSeconds = 4.5, .velocity = 90},
                                     {.pitch = 43, .startSeconds = 5.0, .endSeconds = 5.75, .velocity = 100}});
    root.setObject("place_notes").set("ok", placedNotes.ok());
    const auto renamed =
        bridge.undoable("Sideman probe: rename", [&] { static_cast<void>(bridge.setTrackName(own, "Sideman probe")); });
    root.set("undo", renamed.ok());
    // REAPER's API is refused off the message thread.
    auto offThread = std::async(std::launch::async, [&] { return bridge.tracks(); });
    const auto refused = offThread.get();
    root.set("off_thread", refused.ok() ? std::string("allowed") : refused.error().code);
    return writer.toString();
}

class ReaperProbe final
    : public juce::AudioProcessor
    , public clap_juce_extensions::clap_properties
    , public clap_juce_extensions::clap_juce_audio_processor_capabilities
    , private juce::Timer
{
public:
    ReaperProbe()
        : AudioProcessor(BusesProperties()
                             .withInput("Input", juce::AudioChannelSet::stereo(), true)
                             .withOutput("Output", juce::AudioChannelSet::stereo(), true))
    {
        // The CLAP version reaches REAPER through its host extension and its own host, as Sideman does.
        if (is_clap)
            bridge.attachClapHost(getExtension("cockos.reaper_extension"), getClapHost());
        startTimer(pollMilliseconds);
    }

    ~ReaperProbe() override { stopTimer(); }

    ReaperProbe(const ReaperProbe&) = delete;
    ReaperProbe& operator=(const ReaperProbe&) = delete;
    ReaperProbe(ReaperProbe&&) = delete;
    ReaperProbe& operator=(ReaperProbe&&) = delete;

    const juce::String getName() const override { return "Sideman Reaper Probe"; }

    void prepareToPlay(double /*rate*/, int /*block*/) override {}

    void releaseResources() override {}

    void processBlock(juce::AudioBuffer<float>& /*buffer*/, juce::MidiBuffer& /*midi*/) override {}

    double getTailLengthSeconds() const override { return 0.0; }

    bool acceptsMidi() const override { return false; }

    bool producesMidi() const override { return false; }

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    bool hasEditor() const override { return false; }

    int getNumPrograms() override { return 1; }

    int getCurrentProgram() override { return 0; }

    void setCurrentProgram(int /*index*/) override {}

    const juce::String getProgramName(int /*index*/) override { return {}; }

    void changeProgramName(int /*index*/, const juce::String& /*name*/) override {}

    void getStateInformation(juce::MemoryBlock& /*destination*/) override {}

    void setStateInformation(const void* /*data*/, int /*size*/) override {}

    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &extensions; }

private:
    class Extensions final : public juce::VST3ClientExtensions
    {
    public:
        explicit Extensions(ReaperBridge& reaperBridge)
            : bridge(&reaperBridge)
        {
        }

        void setIHostApplication(Steinberg::FUnknown* host) override { bridge->attachVst3Host(host); }

    private:
        ReaperBridge* bridge;
    };

    // Reports once the probe sits on a track of the project.
    void timerCallback() override
    {
        const auto* target =
            std::getenv("SIDEMAN_REAPER_PROBE_REPORT"); // NOLINT(concurrency-mt-unsafe): message thread
        if (target == nullptr || !bridge.attached())
            return;
        const auto tracks = bridge.tracks();
        if (!tracks.ok() || std::ranges::none_of(tracks.value(), &ReaperTrack::own))
            return;
        stopTimer();
        static_cast<void>(
            juce::File(juce::String(target)).replaceWithText(juce::String(probe(bridge, is_clap ? "clap" : "vst3"))));
    }

    ReaperBridge bridge{[] { return juce::MessageManager::existsAndIsCurrentThread(); }};
    Extensions extensions{bridge};
};
} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReaperProbe(); // NOLINT(cppcoreguidelines-owning-memory): the host takes ownership
}
