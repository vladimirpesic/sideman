// T1 tests of request assembly (task P3.3): every mapping row of plan §6.7, and the settings study's settings (P5.6).

#include "common/Json.h"
#include "http/Schemas.h"
#include "jobs/GenerationRequest.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
json::Document parse(const std::string& text)
{
    auto document = json::Document::parse(text);
    REQUIRE(document.ok());
    return std::move(document).value();
}

// A JSON object of the given members.
std::string params(const std::string& members)
{
    return "{" + members + "}";
}

constexpr const char* lego = R"("mode":"lego","track":"bass","caption":"fingerstyle electric bass, funk",)"
                             R"("song_path":"/cache/inputs/a/song.wav","duration_s":32,"bpm":96,)"
                             R"("time_signature":"4/4","keyscale":"D minor","quality":"good","takes":2,"seed":12345)";

Result<GenerationRequest> assemble(const std::string& members, int maxSongSeconds = 240)
{
    const auto document = parse(params(members));
    const auto schema = embeddedSchema("audio-generate.json");
    REQUIRE(schema.ok());
    INFO(members);
    REQUIRE_FALSE(schema.value()->validate(document.root()).has_value());
    return GenerationRequest::fromParams(document.root(), 777, maxSongSeconds);
}

std::string replaced(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}
} // namespace

TEST_CASE("A lego request carries the song's metadata and the takes' seeds", "[generate]")
{
    const auto request = assemble(lego);
    REQUIRE(request.ok());
    const auto& r = request.value();
    CHECK(r.mode == GenerationRequest::Mode::lego);
    CHECK(r.track == "bass");
    CHECK(r.caption == "fingerstyle electric bass, funk, instrumental");
    CHECK(r.bpm == 96);
    CHECK(r.keyscale == "D minor");
    CHECK(r.timeSignature == "4");
    CHECK_FALSE(r.metreApproximated);
    CHECK(r.durationSeconds == 32.0);
    CHECK(r.steps == 32);
    CHECK(r.shift == 1.0);
    CHECK(r.seeds == std::vector<std::int64_t>{12345, 12346});
    CHECK(r.songPath == "/cache/inputs/a/song.wav");
    CHECK_FALSE(r.analysisId.has_value());
}

TEST_CASE("The description is sent as written, tidied, and marked instrumental", "[generate]")
{
    CHECK(normaliseCaption("  warm   bass ,  funk  ") == "warm bass, funk, instrumental");
    CHECK(normaliseCaption("warm bass, Funk, funk, , warm bass") == "warm bass, Funk, instrumental");
    CHECK(normaliseCaption("slap bass, Instrumental") == "slap bass, Instrumental");
    CHECK(normaliseCaption("line one\n\tline two") == "line one line two, instrumental");
    CHECK(normaliseCaption("") == "instrumental");
    // Longer than the editor's 400 characters: the schema refuses it, and so does assembly on its own.
    const auto tooLong = parse(params(replaced(lego, R"("caption":"fingerstyle electric bass, funk")",
                                               R"("caption":")" + std::string(401, 'a') + "\"")));
    CHECK(GenerationRequest::fromParams(tooLong.root(), 1, 240).error().code == "invalid_params");
}

TEST_CASE("A polished description is one line the editor takes", "[generate]")
{
    CHECK(tidyPolishedCaption("Warm fingerstyle bass,\n  locked to the kick.\n")
          == "Warm fingerstyle bass, locked to the kick");
    CHECK(tidyPolishedCaption("  ") == "");
    std::string phrases;
    while (phrases.size() < 450)
        phrases += "warm round tone, ";
    const auto cut = tidyPolishedCaption(phrases);
    CHECK(cut.size() <= 400);
    CHECK(cut.ends_with("warm round tone")); // cut after the last whole phrase
    const auto words = tidyPolishedCaption(std::string(390, 'a') + " bbbbbbbbbbbbbbbbbbbb");
    CHECK(words == std::string(390, 'a')); // no comma: after the last whole word
}

TEST_CASE("The host tempo is rounded and brought into 30 to 300 BPM", "[generate]")
{
    const std::vector<std::pair<double, int>> cases{{96.4, 96},   {96.5, 97},   {29.9, 30},   {20.0, 40}, {12.0, 48},
                                                    {300.0, 300}, {301.0, 151}, {640.0, 160}, {7.5, 32}};
    for (const auto& [host, sent] : cases)
    {
        INFO(host);
        CHECK(mapBpm(host) == sent);
    }
}

TEST_CASE("Metres become the numerator the model knows", "[generate]")
{
    const std::vector<std::pair<const char*, const char*>> exact{
        {"2/4", "2"}, {"2/2", "2"}, {"3/4", "3"},  {"3/8", "3"}, {"9/8", "3"},
        {"4/4", "4"}, {"4/2", "4"}, {"12/8", "4"}, {"6/8", "6"}, {"6/4", "6"}};
    for (const auto& [metre, numerator] : exact)
    {
        INFO(metre);
        CHECK(mapTimeSignature(metre) == std::pair<std::string, bool>{numerator, false});
    }
    for (const auto* other : {"5/4", "7/8", "11/16", "4/8"})
    {
        INFO(other);
        CHECK(mapTimeSignature(other) == std::pair<std::string, bool>{"4", true}); // with the metre-chip warning
    }
    for (const auto* invalid : {"4", "0/4", "4/0", "x/4", "4/4/4", ""})
        CHECK_FALSE(mapTimeSignature(invalid).has_value());
    const auto approximated = assemble(replaced(lego, R"("time_signature":"4/4")", R"("time_signature":"7/8")"));
    CHECK(approximated.value().timeSignature == "4");
    CHECK(approximated.value().metreApproximated);
}

TEST_CASE("Keys are a note, an optional sharp or flat, and major or minor", "[generate]")
{
    for (const auto* valid : {"C major", "F# minor", "Bb major", "G minor"})
        CHECK(isKeyscale(valid));
    for (const auto* invalid : {"H major", "C dorian", "c major", "C# ", "Cb", "F#minor", "C  major"})
        CHECK_FALSE(isKeyscale(invalid));
    const auto unknown = assemble(replaced(lego, R"("keyscale":"D minor")", R"("keyscale":null)"));
    CHECK_FALSE(unknown.value().keyscale.has_value());
    const auto absent = assemble(replaced(lego, R"("keyscale":"D minor",)", ""));
    CHECK_FALSE(absent.value().keyscale.has_value());
}

TEST_CASE("Quality sets the steps unless steps are given", "[generate]")
{
    CHECK(stepsForQuality("draft") == 20);
    CHECK(stepsForQuality("good") == 32);
    CHECK(stepsForQuality("best") == 50);
    CHECK(assemble(replaced(lego, R"("quality":"good")", R"("quality":"draft")")).value().steps == 20);
    CHECK(assemble(replaced(lego, R"("quality":"good")", R"("quality":"best")")).value().steps == 50);
    CHECK(assemble(std::string(lego) + R"(,"steps":8)").value().steps == 8);
    CHECK(assemble(std::string(lego) + R"(,"steps":64)").value().steps == 64);
}

TEST_CASE("Seeds and takes: given or chosen, one consecutive seed per take", "[generate]")
{
    const auto chosen = assemble(replaced(replaced(lego, R"(,"seed":12345)", ""), R"("takes":2)", R"("takes":3)"));
    CHECK(chosen.value().seeds == std::vector<std::int64_t>{777, 778, 779}); // the engine's seed when none is given
    const auto single = assemble(replaced(lego, R"("takes":2)", R"("takes":1)"));
    CHECK(single.value().seeds == std::vector<std::int64_t>{12345});
}

TEST_CASE("Songs must be 10 to 240 seconds and fit the computer", "[generate]")
{
    CHECK(assemble(replaced(lego, R"("duration_s":32)", R"("duration_s":10)")).ok());
    CHECK(assemble(replaced(lego, R"("duration_s":32)", R"("duration_s":240)")).ok());
    // A computer with little memory takes songs up to 60 s (plan §8.7).
    CHECK(assemble(lego, 60).ok());
    CHECK(assemble(replaced(lego, R"("duration_s":32)", R"("duration_s":61)"), 60).error().code == "song_too_long");
}

TEST_CASE("A part over the song needs the song; without a song, none is named", "[generate]")
{
    const auto byAnalysis = assemble(replaced(lego, R"("song_path":"/cache/inputs/a/song.wav")",
                                              R"("analysis_id":"0b6c3a52-7f0e-4b8c-9a51-2d3c4e5f6a7b")"));
    REQUIRE(byAnalysis.ok());
    CHECK(byAnalysis.value().analysisId == "0b6c3a52-7f0e-4b8c-9a51-2d3c4e5f6a7b");
    const auto noSong = assemble(replaced(lego, R"("song_path":"/cache/inputs/a/song.wav",)", ""));
    CHECK(noSong.error().code == "invalid_params");

    const auto sketch = replaced(replaced(lego, R"("mode":"lego")", R"("mode":"text_then_extract")"),
                                 R"("song_path":"/cache/inputs/a/song.wav",)", "");
    const auto withoutSong = assemble(sketch);
    REQUIRE(withoutSong.ok());
    CHECK(withoutSong.value().mode == GenerationRequest::Mode::textThenExtract);
    CHECK(assemble(replaced(lego, R"("mode":"lego")", R"("mode":"text_then_extract")")).error().code
          == "invalid_params");
}

TEST_CASE("The schema refuses what assembly could not map", "[generate]")
{
    const auto schema = embeddedSchema("audio-generate.json");
    REQUIRE(schema.ok());
    const std::vector<std::pair<std::string, std::string>> refusals{
        {R"("track":"bass")", R"("track":"vocals")"},            // not a part Sideman plays
        {R"("duration_s":32)", R"("duration_s":9.5)"},           // shorter than 10 s
        {R"("duration_s":32)", R"("duration_s":241)"},           // longer than 240 s
        {R"("takes":2)", R"("takes":4)"},                        // at most three takes
        {R"("quality":"good")", R"("quality":"ultra")"},         // no such quality
        {R"("keyscale":"D minor")", R"("keyscale":"D dorian")"}, // major or minor only
        {R"("time_signature":"4/4")", R"("time_signature":"four")"},
        {R"("bpm":96)", R"("bpm":0)"},
        {R"("seed":12345)", R"("seed":-1)"},
    };
    for (const auto& [from, to] : refusals)
    {
        INFO(to);
        CHECK(schema.value()->validate(parse(params(replaced(lego, from, to))).root()).has_value());
    }
    CHECK(schema.value()->validate(parse(params(std::string(lego) + R"(,"steps":7)")).root()).has_value());
    CHECK(schema.value()->validate(parse(params(std::string(lego) + R"(,"steps":65)")).root()).has_value());
    CHECK(schema.value()->validate(parse(params(std::string(lego) + R"(,"target":1)")).root()).has_value());
}

TEST_CASE("Study settings are accepted only by an engine started for the settings study", "[generate]")
{
    const auto studied = std::string(lego)
                         + R"(,"study":{"guidance_scale":5,"lm_temperature":0.7,"lm_negative_prompt":"vocals",)"
                           R"("use_cot_caption":true,"instrumental_suffix":false,"dominance_steps":8})";
    const auto document = parse(params(studied));
    const auto schema = embeddedSchema("audio-generate.json");
    REQUIRE(schema.ok());
    REQUIRE_FALSE(schema.value()->validate(document.root()).has_value());

    // The plugin's engine refuses them.
    const auto refused = GenerationRequest::fromParams(document.root(), 777, 240);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "invalid_params");

    const auto accepted = GenerationRequest::fromParams(document.root(), 777, 240, true);
    REQUIRE(accepted.ok());
    REQUIRE(accepted.value().study.has_value());
    const auto study = accepted.value().study.value_or(GenerationRequest::Study{});
    CHECK(study.guidanceScale == 5.0);
    CHECK(study.lmTemperature == 0.7);
    CHECK(study.lmNegativePrompt == "vocals");
    CHECK(study.useCotCaption);
    CHECK_FALSE(study.instrumentalSuffix);
    CHECK(study.dominanceSteps == 8);
    CHECK(accepted.value().caption == "fingerstyle electric bass, funk"); // no ", instrumental" when the study says so

    // Without study settings nothing changes.
    const auto plain = assemble(lego);
    REQUIRE(plain.ok());
    CHECK_FALSE(plain.value().study.has_value());
    CHECK(normaliseCaption("warm bass", false) == "warm bass");
}

TEST_CASE("The schema bounds the study settings", "[generate]")
{
    const auto schema = embeddedSchema("audio-generate.json");
    REQUIRE(schema.ok());
    const std::vector<std::string> refusals{
        R"({"guidance_scale":0.5})", R"({"guidance_scale":16})", R"({"lm_temperature":0})",
        R"({"lm_temperature":2.5})", R"({"dominance_steps":7})", R"({"use_cot_caption":"yes"})",
        R"({"unknown":1})",
    };
    for (const auto& study : refusals)
    {
        INFO(study);
        CHECK(schema.value()->validate(parse(params(std::string(lego) + R"(,"study":)" + study)).root()).has_value());
    }
}
