// T1 tests of the host position and tempo map (task P6.1, plan §8.5, §10.2): the tempo map reproduces REAPER's own
// conversions on the tempo maps of fixtures/reaper/tempo_maps (recorded by tools/reaper/record_tempo_maps.py from the
// fixture projects beside them), host positions come from JUCE's PositionInfo, and the audio thread's positions reach
// the message thread whole and in order.

#include "common/HostContext.h"
#include "common/Json.h"
#include "common/TempoMap.h"

#include <catch2/catch_test_macros.hpp>
#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

using namespace sideman;

namespace
{
json::Document recorded(const std::string& name)
{
    const auto file = juce::File(SIDEMAN_TEST_FIXTURES_DIRECTORY).getChildFile("reaper/tempo_maps/" + name + ".json");
    auto document = json::Document::parse(file.loadFileAsString().toStdString());
    REQUIRE(document.ok());
    return std::move(document).value();
}

// The markers as REAPER reported them (a numerator of -1: no time signature at that marker).
TempoMap mapOf(const json::Document& document)
{
    std::vector<TempoMarker> markers;
    const auto list = document.root()["markers"];
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto marker = list.at(i);
        const auto numerator = marker["numerator"].asInt64().value_or(-1);
        TempoMarker made{.seconds = marker["seconds"].asNumber().value_or(0.0),
                         .bpm = marker["bpm"].asNumber().value_or(0.0),
                         .signature = std::nullopt,
                         .gradual = marker["linear"].asBool().value_or(false)};
        if (numerator > 0)
        {
            made.signature =
                TimeSignature{.numerator = static_cast<int>(numerator),
                              .denominator = static_cast<int>(marker["denominator"].asInt64().value_or(4))};
        }
        markers.push_back(made);
    }
    auto map = TempoMap::fromMarkers(markers);
    REQUIRE(map.ok());
    return std::move(map).value();
}

void checkQuarterNotes(const TempoMap& map, const json::Value& list)
{
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto qn = list.at(i)["qn"].asNumber().value_or(0.0);
        const auto seconds = list.at(i)["seconds"].asNumber().value_or(0.0);
        INFO("quarter note " << qn);
        CHECK(std::abs(map.secondsAt(qn) - seconds) < 1e-6);
        CHECK(std::abs(map.quarterNotesAt(seconds) - qn) < 1e-6);
    }
}

void checkTimes(const TempoMap& map, const json::Value& list)
{
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto entry = list.at(i);
        const auto seconds = entry["seconds"].asNumber().value_or(0.0);
        INFO("at " << seconds << " s");
        CHECK(std::abs(map.quarterNotesAt(seconds) - entry["qn"].asNumber().value_or(0.0)) < 1e-6);
        CHECK(std::abs(map.bpmAt(seconds) - entry["bpm"].asNumber().value_or(0.0)) < 1e-6);
        const auto signature = map.signatureAt(seconds);
        CHECK(signature
              == TimeSignature{.numerator = static_cast<int>(entry["numerator"].asInt64().value_or(0)),
                               .denominator = static_cast<int>(entry["denominator"].asInt64().value_or(0))});
        // REAPER counts bars from 0 and beats in the time signature's note value.
        const auto bar = map.barAt(seconds);
        CHECK(bar.bar == entry["measure"].asInt64().value_or(-1) + 1);
        const auto beats = entry["beat_in_measure"].asNumber().value_or(0.0);
        CHECK(std::abs(bar.quarterNotesIntoBar - (beats * 4.0 / signature.denominator)) < 1e-6);
    }
}
} // namespace

TEST_CASE("The tempo map converts as REAPER does", "[host]")
{
    for (const auto* name : {"constant_120", "step_100_140_waltz", "ramp_90_150", "odd_metres", "ramps_and_steps"})
    {
        INFO(name);
        const auto document = recorded(name);
        const auto map = mapOf(document);
        checkQuarterNotes(map, document.root()["quarter_notes"]);
        checkTimes(map, document.root()["times"]);
    }
}

TEST_CASE("Tempo and time-signature changes are found within a section", "[host]")
{
    const auto step = mapOf(recorded("step_100_140_waltz"));
    CHECK_FALSE(step.changesWithin(0.0, 9.0));
    CHECK(step.changesWithin(5.0, 12.0));
    CHECK_FALSE(step.changesWithin(10.0, 40.0));
    const auto ramp = mapOf(recorded("ramp_90_150"));
    CHECK(ramp.changesWithin(2.0, 3.0)); // inside the gradual change
    CHECK_FALSE(ramp.changesWithin(17.0, 30.0));
    CHECK_FALSE(TempoMap::constant(96.0, {.numerator = 6, .denominator = 8}).changesWithin(0.0, 600.0));
}

TEST_CASE("A tempo map refuses what no project holds", "[host]")
{
    CHECK(TempoMap::fromMarkers({}).error().code == "invalid_tempo_map");
    CHECK_FALSE(
        TempoMap::fromMarkers({TempoMarker{.seconds = 1.0, .bpm = 120.0, .signature = {}, .gradual = false}}).ok());
    CHECK_FALSE(
        TempoMap::fromMarkers({TempoMarker{.seconds = 0.0, .bpm = 0.0, .signature = {}, .gradual = false}}).ok());
    CHECK_FALSE(TempoMap::fromMarkers({TempoMarker{.seconds = 0.0, .bpm = 120.0, .signature = {}, .gradual = false},
                                       TempoMarker{.seconds = 0.0, .bpm = 90.0, .signature = {}, .gradual = false}})
                    .ok());
    // Before the project start the first tempo continues backwards.
    const auto constant = TempoMap::constant(120.0);
    CHECK(constant.quarterNotesAt(-1.0) == -2.0);
    CHECK(constant.secondsAt(-2.0) == -1.0);
    CHECK(TempoMap::constant(-5.0).bpmAt(0.0) == 120.0);
}

TEST_CASE("Host positions come from JUCE's PositionInfo", "[host]")
{
    juce::AudioPlayHead::PositionInfo info;
    CHECK_FALSE(hostPositionFrom(info).bpm.has_value());
    info.setIsPlaying(true);
    info.setBpm(92.0);
    info.setTimeSignature(juce::AudioPlayHead::TimeSignature{.numerator = 6, .denominator = 8});
    info.setTimeInSeconds(10.0);
    info.setPpqPosition(15.5);
    info.setTimeInSamples(480000);
    info.setPpqPositionOfLastBarStart(15.0);
    info.setBarCount(5);
    info.setLoopPoints(juce::AudioPlayHead::LoopPoints{.ppqStart = 12.0, .ppqEnd = 24.0});
    const auto position = hostPositionFrom(info);
    CHECK(position.playing);
    CHECK_FALSE(position.recording);
    CHECK(position.bpm == 92.0);
    CHECK(position.signature == TimeSignature{.numerator = 6, .denominator = 8});
    CHECK(position.seconds == 10.0);
    CHECK(position.quarterNotes == 15.5);
    CHECK(position.samples == 480000);
    CHECK(position.loopQuarterNotes == std::pair{12.0, 24.0});

    // Outside REAPER, bars come from the host's own bar fields.
    const HostContext context;
    const auto bar = context.barAt(position);
    CHECK(bar.bar == 6);
    CHECK(bar.quarterNotesIntoBar == 0.5);
    const auto start = context.sectionStart(position);
    CHECK(start.bpm == 92.0);
    CHECK(start.quarterNotes == 15.5);
    CHECK(start.signature.numerator == 6);
}

TEST_CASE("In REAPER, positions go through the project's tempo map", "[host]")
{
    HostContext context;
    HostPosition position;
    position.bpm = 140.0; // the host's tempo now, which a constant-tempo conversion would wrongly use from bar 1
    position.signature = TimeSignature{.numerator = 3, .denominator = 4};
    position.seconds = 9.6 + (9.0 * 60.0 / 140.0); // quarter note 25: four bars of 4/4 and three of the waltz
    const double seconds = *position.seconds;
    CHECK(std::abs(context.quarterNotesAt(position, seconds) - (seconds * 140.0 / 60.0)) < 1e-9);
    context.setTempoMap(mapOf(recorded("step_100_140_waltz")));
    REQUIRE(context.hasProjectTempoMap());
    CHECK(std::abs(context.quarterNotesAt(position, seconds) - 25.0) < 1e-6);
    CHECK(std::abs(context.secondsAt(position, 25.0) - seconds) < 1e-6);
    const auto start = context.sectionStart(position);
    CHECK(start.bar.bar == 8);
    CHECK(start.bar.quarterNotesIntoBar < 1e-6);
    CHECK(start.bpm == 140.0);
    CHECK(start.signature == TimeSignature{.numerator = 3, .denominator = 4});
    // Without a reported time, the position's quarter notes give it.
    HostPosition beatsOnly;
    beatsOnly.quarterNotes = 16.0;
    CHECK(std::abs(context.sectionStart(beatsOnly).seconds - 9.6) < 1e-9);
}

TEST_CASE("Positions published on the audio thread reach the message thread whole and in order", "[host]")
{
    HostContext context;
    CHECK_FALSE(context.latest().seconds.has_value()); // nothing published yet
    std::atomic<bool> done{false};
    constexpr int blocks = 200000;
    std::thread audio(
        [&]
        {
            for (int block = 1; block <= blocks; ++block)
            {
                HostPosition position;
                position.playing = true;
                position.seconds = block * 0.001;
                position.quarterNotes = block * 0.002; // always twice the seconds
                position.samples = block;
                context.publish(position);
            }
            done = true;
        });
    std::int64_t last = 0;
    bool whole = true;
    bool ordered = true;
    while (!done.load())
    {
        const auto position = context.latest();
        if (!position.samples || !position.seconds || !position.quarterNotes)
            continue;
        whole = whole && std::abs(position.quarterNotes.value_or(0.0) - (2.0 * position.seconds.value_or(0.0))) < 1e-12;
        ordered = ordered && position.samples.value_or(0) >= last;
        last = position.samples.value_or(0);
    }
    audio.join();
    CHECK(whole);
    CHECK(ordered);
    CHECK(context.latest().samples == blocks); // the last block is the one the reader ends with
}
