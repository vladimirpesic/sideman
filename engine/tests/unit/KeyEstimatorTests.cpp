// T1 tests of the key estimator (task P4.6, plan §8.11): synthetic progressions in all 24 keys (harmonic tones, tuning
// offsets, drums, noise), key changes, silence and noise, notes, the fixture songs and the time budget.

#include "audio/KeyEstimator.h"
#include "audio/WavFile.h"
#include "common/Json.h"
#include "http/Schemas.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

using namespace sideman;
using namespace sideman::engine;
using notation::Key;

namespace
{
constexpr int rate = 48'000;
constexpr double barSeconds = 2.0; // 4/4 at 120 BPM
const KeyContext fourFourAt120{.bpm = 120.0, .quarterNotesPerBar = 4.0};

struct Chord
{
    std::vector<int> notes; // semitones above the tonic
    int bass;               // semitones above the tonic, played two octaves down
};

// I–IV–V–I, or i–iv–V–i with the raised seventh (plan §8.11 targets).
std::vector<Chord> cadence(bool minor)
{
    const int third = minor ? 3 : 4;
    const int sixth = minor ? 8 : 9;
    return {{{0, third, 7}, 0}, {{5, sixth, 12}, 5}, {{7, 11, 14}, 7}, {{0, third, 7}, 0}};
}

// A deterministic noise source (the tests must give the same signal on every run).
class Noise
{
public:
    float next()
    {
        state = (state * 6364136223846793005ULL) + 1442695040888963407ULL;
        return ((static_cast<float>(state >> 40U) / static_cast<float>(1U << 24U)) * 2.0F) - 1.0F;
    }

private:
    std::uint64_t state = 0x5eed;
};

void addTone(std::vector<float>& mono, double midi, double cents, std::size_t start, std::size_t length, double level)
{
    const double frequency = 440.0 * std::pow(2.0, ((midi - 69.0) / 12.0) + (cents / 1200.0));
    for (int h = 1; h <= 6; ++h)
    {
        if (frequency * h > rate / 2.5)
            break;
        const double amplitude = level / h;
        for (std::size_t i = 0; i < length && start + i < mono.size(); ++i)
        {
            const double t = static_cast<double>(i) / rate;
            const double envelope =
                std::min(1.0, t * 50.0) * std::min(1.0, (static_cast<double>(length - i) / rate) * 20.0);
            mono[start + i] +=
                static_cast<float>(amplitude * envelope * std::sin(2.0 * std::numbers::pi * frequency * h * t));
        }
    }
}

struct Variant
{
    double cents = 0.0;
    bool drums = false;
    double noiseSnrDb = 0.0; // 0: no noise
};

void addDrums(std::vector<float>& mono, std::size_t bars, Noise& noise)
{
    const auto beat = static_cast<std::size_t>(barSeconds / 4.0 * rate);
    for (std::size_t b = 0; b < bars * 4; ++b)
    {
        const auto start = b * beat;
        const bool kick = b % 2 == 0;
        const auto length = static_cast<std::size_t>((kick ? 0.15 : 0.1) * rate);
        for (std::size_t i = 0; i < length && start + i < mono.size(); ++i)
        {
            const double t = static_cast<double>(i) / rate;
            const double decay = std::exp(-t * (kick ? 25.0 : 40.0));
            mono[start + i] += kick ? static_cast<float>(0.6 * decay * std::sin(2.0 * std::numbers::pi * 55.0 * t))
                                    : static_cast<float>(0.4 * decay) * noise.next();
        }
    }
}

double rms(const std::vector<float>& mono)
{
    double sum = 0.0;
    for (const float s : mono)
        sum += static_cast<double>(s) * static_cast<double>(s);
    return std::sqrt(sum / static_cast<double>(mono.size()));
}

// Bars of chords in one key after another.
struct Part
{
    Key key;
    std::size_t bars = 4;
    std::size_t firstChord = 0; // where in the cadence the part starts (2: on the dominant)
};

AudioBuffer song(const std::vector<Part>& parts, const Variant& variant)
{
    std::size_t bars = 0;
    for (const auto& part : parts)
        bars += part.bars;
    const auto barFrames = static_cast<std::size_t>(barSeconds * rate);
    std::vector<float> mono(bars * barFrames, 0.0F);
    std::size_t bar = 0;
    for (const auto& [key, count, firstChord] : parts)
    {
        const auto chords = cadence(key.minor);
        for (std::size_t i = 0; i < count; ++i, ++bar)
        {
            const auto& chord = chords[(i + firstChord) % chords.size()];
            const double tonic = 60.0 + key.tonic;
            for (const int note : chord.notes)
                addTone(mono, tonic + note, variant.cents, bar * barFrames, barFrames, 0.15);
            addTone(mono, tonic - 24.0 + chord.bass, variant.cents, bar * barFrames, barFrames, 0.25);
        }
    }
    Noise noise;
    if (variant.drums)
        addDrums(mono, bars, noise);
    if (variant.noiseSnrDb > 0.0)
    {
        // A uniform noise of amplitude a has an RMS of a/√3.
        const double level = rms(mono) / std::pow(10.0, variant.noiseSnrDb / 20.0) * std::numbers::sqrt3;
        for (auto& s : mono)
            s += static_cast<float>(level) * noise.next();
    }
    AudioBuffer audio{.sampleRate = rate, .channels = 1, .samples = std::move(mono)};
    return audio;
}

std::string named(const std::optional<Key>& key)
{
    return key ? notation::keyName(*key) : std::string("none");
}

int countExact(const Variant& variant)
{
    int exact = 0;
    for (const bool minor : {false, true})
    {
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            const Key key{.tonic = tonic, .minor = minor};
            const auto estimate = estimateKey(song({{.key = key}}, variant), {}, fourFourAt120);
            UNSCOPED_INFO(notation::keyName(key)
                          << " → " << named(estimate.best) << " (" << estimate.confidence << ")");
            exact += estimate.best == key ? 1 : 0;
        }
    }
    return exact;
}
} // namespace

TEST_CASE("Clear progressions are found in all 24 keys, in tune or not, with drums and noise", "[key]")
{
    CHECK(countExact({.cents = 0.0, .drums = false, .noiseSnrDb = 0.0}) == 24);
    CHECK(countExact({.cents = 40.0, .drums = false, .noiseSnrDb = 0.0}) == 24);
    CHECK(countExact({.cents = -40.0, .drums = true, .noiseSnrDb = 0.0}) == 24);
    CHECK(countExact({.cents = 0.0, .drums = true, .noiseSnrDb = 6.0}) == 24);
}

TEST_CASE("The tuning of a song is measured", "[key]")
{
    const Key aMinor{.tonic = 9, .minor = true};
    for (const double cents : {-40.0, -15.0, 0.0, 25.0, 40.0})
    {
        INFO(cents);
        const auto estimate = estimateKey(song({{.key = aMinor}}, {.cents = cents}), {}, fourFourAt120);
        CHECK(std::abs(estimate.tuningCents - cents) <= 5.0);
    }
}

TEST_CASE("A song that changes key is split where it changes", "[key]")
{
    const Key cMajor{.tonic = 0, .minor = false};
    for (const Key other :
         {Key{.tonic = 1, .minor = false}, Key{.tonic = 7, .minor = false}, Key{.tonic = 4, .minor = false}})
    {
        INFO("C major then " << notation::keyName(other));
        // The new key enters on its dominant, as modulations state their new leading tone: before it, music in
        // G major's I and IV chords is still in C major.
        const auto estimate =
            estimateKey(song({{.key = cMajor, .bars = 8}, {.key = other, .bars = 8, .firstChord = 2}}, {.drums = true}),
                        {}, fourFourAt120);
        REQUIRE(estimate.segments.size() == 2);
        CHECK(estimate.segments[0].key == cMajor);
        CHECK(estimate.segments[1].key == other);
        CHECK(std::abs(estimate.segments[1].startSeconds - (8 * barSeconds)) <= barSeconds);
        CHECK(estimate.changesKey);
    }
}

TEST_CASE("Silence and noise have no key", "[key]")
{
    const AudioBuffer silence{
        .sampleRate = rate, .channels = 2, .samples = std::vector<float>(std::size_t{rate} * 20, 0.0F)};
    const auto quiet = estimateKey(silence, {}, fourFourAt120);
    CHECK_FALSE(quiet.key.has_value());
    CHECK_FALSE(quiet.best.has_value());
    CHECK(quiet.segments.empty());
    CHECK(quiet.confidence == 0.0);

    AudioBuffer noise{.sampleRate = rate, .channels = 1, .samples = std::vector<float>(std::size_t{rate} * 20)};
    Noise source;
    for (auto& s : noise.samples)
        s = 0.3F * source.next();
    CHECK_FALSE(estimateKey(noise, {}, fourFourAt120).key.has_value());
}

TEST_CASE("MIDI notes are read alone or together with the audio", "[key]")
{
    // A project made of MIDI parts: silent audio (the instruments are not rendered), notes in F# minor.
    std::vector<NoteEvent> notes;
    const Key fSharpMinor{.tonic = 6, .minor = true};
    const auto chords = cadence(true);
    for (std::size_t bar = 0; bar < 8; ++bar)
    {
        const auto& chord = chords[bar % chords.size()];
        const double start = static_cast<double>(bar) * barSeconds;
        for (const int note : chord.notes)
            notes.push_back(
                {.pitch = 66 + note, .startSeconds = start, .endSeconds = start + barSeconds, .velocity = 90});
        notes.push_back(
            {.pitch = 42 + chord.bass, .startSeconds = start, .endSeconds = start + barSeconds, .velocity = 100});
    }
    const AudioBuffer silence{
        .sampleRate = rate, .channels = 2, .samples = std::vector<float>(std::size_t{rate} * 16 * 2, 0.0F)};
    const auto fromNotes = estimateKey(silence, notes, fourFourAt120);
    CHECK(fromNotes.key == fSharpMinor);
    CHECK(fromNotes.source == "audio+notes");

    const auto together = estimateKey(song({{.key = fSharpMinor, .bars = 8}}, {.drums = true}), notes, fourFourAt120);
    CHECK(together.key == fSharpMinor);
    CHECK(together.source == "audio+notes");
    CHECK(estimateKey(song({{.key = fSharpMinor, .bars = 8}}, {}), {}, fourFourAt120).source == "audio");
}

TEST_CASE("The notes file is read and checked", "[key]")
{
    const test::TemporaryFolder folder;
    const auto file = folder.path().getChildFile("notes.json");
    REQUIRE(file.replaceWithText(R"({"notes":[{"pitch":42,"start_s":0.5,"end_s":1.25,"velocity":80},)"
                                 R"({"pitch":66,"start_s":0,"end_s":2}]})"));
    const auto notes = readNotesFile(file);
    REQUIRE(notes.ok());
    REQUIRE(notes.value().size() == 2);
    CHECK(notes.value()[0].pitch == 42);
    CHECK(notes.value()[0].endSeconds == 1.25);
    CHECK(notes.value()[1].velocity == 100);
    for (const auto* invalid : {"[]", R"({"notes":[{"pitch":200,"start_s":0,"end_s":1}]})",
                                R"({"notes":[{"pitch":60,"start_s":2,"end_s":1}]})", "not json"})
    {
        REQUIRE(file.replaceWithText(invalid));
        CHECK(readNotesFile(file).error().code == "invalid_notes");
    }
}

TEST_CASE("The estimate is written in the form of the analysis result", "[key]")
{
    const auto estimate =
        estimateKey(song({{.key = Key{.tonic = 10, .minor = false}, .bars = 8}}, {}), {}, fourFourAt120);
    const auto document = json::Document::parse(estimate.toJson());
    REQUIRE(document.ok());
    const auto schema = sideman::engine::embeddedSchema("key-estimate.json");
    REQUIRE(schema.ok());
    INFO(estimate.toJson());
    CHECK_FALSE(schema.value()->validate(document.value().root()).has_value());
    CHECK(document.value().root()["keyscale"].asString() == "Bb major");
    CHECK(document.value().root()["alternatives"].size() == 2);
}

TEST_CASE("The analysis result defines its key exactly as key-estimate.json does", "[key]")
{
    const auto texts = sideman::engine::embeddedSchemaTexts();
    std::string keyText;
    std::string resultText;
    for (const auto& text : texts)
    {
        if (text.name == "key-estimate.json")
            keyText = std::string(text.text);
        if (text.name == "audio-analyze-result.json")
            resultText = std::string(text.text);
    }
    const auto key = json::Document::parse(keyText);
    const auto result = json::Document::parse(resultText);
    REQUIRE(key.ok());
    REQUIRE(result.ok());
    const auto definition = result.value().root()["$defs"]["key"];
    for (const auto* member : {"type", "properties", "required", "additionalProperties", "description"})
    {
        INFO(member);
        CHECK(definition[member].equals(key.value().root()[member]));
    }
}

TEST_CASE("Fixture songs are read as one key each, and their keys are found as the matcher can", "[key]")
{
    // The fixture corpus labels some songs by their first chord only: i–bVI–bIII–bVII sounds the same notes, with the
    // same weight, as the relative major's vi–IV–I–V, and the songs' own notes name the relative major (ADR-048). The
    // exact-key count is held at the level reached, so that a change that loses keys is noticed.
    int exact = 0;
    int oneKey = 0;
    for (const auto& folder : juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY)
                                  .getChildFile("songs")
                                  .findChildFiles(juce::File::findDirectories, false))
    {
        const auto truth = json::Document::parse(folder.getChildFile("truth.json").loadFileAsString().toStdString());
        REQUIRE(truth.ok());
        const auto audio = readWav(folder.getChildFile("mix.wav"));
        REQUIRE(audio.ok());
        const auto metre = truth.value().root()["time_signature"].asString().value_or("4/4");
        const double perBar =
            std::stod(metre.substr(0, metre.find('/'))) * 4.0 / std::stod(metre.substr(metre.find('/') + 1));
        const auto estimate = estimateKey(
            audio.value(), {}, {.bpm = truth.value().root()["bpm"].asNumber(), .quarterNotesPerBar = perBar});
        const auto label = notation::parseKey(truth.value().root()["keyscale"].asString().value_or(""));
        UNSCOPED_INFO(folder.getFileName() << ": " << named(label) << " → " << named(estimate.best));
        exact += estimate.best == label ? 1 : 0;
        oneKey += (estimate.segments.size() == 1 && !estimate.changesKey) ? 1 : 0;
    }
    CHECK(oneKey >= 22);
    CHECK(exact >= 16);
}

#if defined(NDEBUG)
TEST_CASE("A minute of song is estimated within the time budget", "[key]")
{
    // Plan §10.4: at most 250 ms for 60 s on one core of the CI Linux runner (optimised builds).
    const auto oneMinute = song({{.key = Key{.tonic = 2, .minor = true}, .bars = 30}}, {.drums = true});
    const auto started = std::chrono::steady_clock::now();
    const auto estimate = estimateKey(oneMinute, {}, fourFourAt120);
    const auto elapsed = std::chrono::steady_clock::now() - started;
    CHECK(estimate.best.has_value());
#if defined(__linux__)
    CHECK(elapsed <= std::chrono::milliseconds(250)); // the plan's budget, set for the CI Linux runner
#else
    CHECK(elapsed <= std::chrono::milliseconds(1000)); // other runners: no gross regression
#endif
}
#endif
