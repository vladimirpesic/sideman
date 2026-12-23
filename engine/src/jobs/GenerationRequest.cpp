#include "jobs/GenerationRequest.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <set>

namespace sideman::engine
{
namespace
{
constexpr std::size_t maxCaptionLength = 400; // the editor's limit (plan §6.7)
constexpr int minBpm = 30;
constexpr int maxBpm = 300;
constexpr double minDuration = 10.0;
constexpr double maxDuration = 240.0;

std::string lowercase(std::string_view text)
{
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

Error invalidParams(const std::string& why)
{
    return makeError("invalid_params", why);
}

std::optional<int> positiveNumber(std::string_view digits)
{
    const std::string text(digits);
    int value = 0;
    const auto* end = text.data() + text.size();
    const auto [stop, problem] = std::from_chars(text.data(), end, value);
    if (text.empty() || problem != std::errc{} || stop != end || value <= 0)
        return std::nullopt;
    return value;
}

// The study settings (plan §6.11), already checked against the schema's ranges.
Result<GenerationRequest::Study> studyFromParams(const json::Value& study)
{
    GenerationRequest::Study settings;
    settings.guidanceScale = study["guidance_scale"].asNumber();
    settings.lmTemperature = study["lm_temperature"].asNumber();
    if (const auto negative = study["lm_negative_prompt"].asString())
    {
        if (negative->size() > maxCaptionLength)
            return invalidParams("The negative prompt is longer than 400 characters.");
        settings.lmNegativePrompt = *negative;
    }
    settings.useCotCaption = study["use_cot_caption"].asBool().value_or(false);
    settings.instrumentalSuffix = study["instrumental_suffix"].asBool().value_or(true);
    if (const auto steps = study["dominance_steps"].asInt64())
    {
        if (*steps < 8 || *steps > 64)
            return invalidParams("Dominance steps must be 8 to 64.");
        settings.dominanceSteps = static_cast<int>(*steps);
    }
    if (settings.guidanceScale && (*settings.guidanceScale < 1.0 || *settings.guidanceScale > 15.0))
        return invalidParams("The guidance scale must be 1 to 15.");
    if (settings.lmTemperature && (*settings.lmTemperature <= 0.0 || *settings.lmTemperature > 2.0))
        return invalidParams("The arranger's temperature must be above 0 and at most 2.");
    return settings;
}

// The request's study settings, if it has any and the engine accepts them (sideman-engine --study).
Result<std::optional<GenerationRequest::Study>> studyOf(const json::Value& params, bool allowed)
{
    if (!params["study"].exists())
        return std::optional<GenerationRequest::Study>{};
    if (!allowed)
        return invalidParams("Study settings are accepted only by an engine started with --study.");
    auto study = studyFromParams(params["study"]);
    if (!study.ok())
        return study.error();
    return std::optional(std::move(study).value());
}
} // namespace

std::string tidyPolishedCaption(std::string_view text)
{
    std::string tidy;
    bool pendingSpace = false;
    for (const char c : text)
    {
        if (isSpace(c))
        {
            pendingSpace = !tidy.empty();
            continue;
        }
        if (pendingSpace)
            tidy.push_back(' ');
        pendingSpace = false;
        tidy.push_back(c);
    }
    while (!tidy.empty() && (tidy.back() == '.' || tidy.back() == ',' || tidy.back() == ' '))
        tidy.pop_back();
    if (tidy.size() <= maxCaptionLength)
        return tidy;
    auto cut = tidy.rfind(',', maxCaptionLength);
    if (cut == std::string::npos || cut == 0)
        cut = tidy.rfind(' ', maxCaptionLength);
    tidy.resize(cut == std::string::npos || cut == 0 ? maxCaptionLength : cut);
    while (!tidy.empty() && (tidy.back() == ',' || tidy.back() == ' '))
        tidy.pop_back();
    return tidy;
}

std::string normaliseCaption(std::string_view caption, bool appendInstrumental)
{
    // Collapse every run of white space to one space.
    std::string collapsed;
    bool pendingSpace = false;
    for (const char c : caption)
    {
        if (isSpace(c))
        {
            pendingSpace = !collapsed.empty();
            continue;
        }
        if (pendingSpace)
            collapsed.push_back(' ');
        pendingSpace = false;
        collapsed.push_back(c);
    }
    // Split into comma-separated phrases; drop empty and repeated ones (compared without case).
    std::vector<std::string> phrases;
    std::set<std::string, std::less<>> seen;
    std::size_t start = 0;
    while (start <= collapsed.size())
    {
        const auto comma = collapsed.find(',', start);
        auto phrase =
            std::string_view(collapsed).substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        while (!phrase.empty() && phrase.front() == ' ')
            phrase.remove_prefix(1);
        while (!phrase.empty() && phrase.back() == ' ')
            phrase.remove_suffix(1);
        if (!phrase.empty() && seen.insert(lowercase(phrase)).second)
            phrases.emplace_back(phrase);
        if (comma == std::string::npos)
            break;
        start = comma + 1;
    }
    // The model's no-vocal condition; appended when absent (plan §6.7, verified in P5.6).
    if (appendInstrumental && !seen.contains("instrumental"))
        phrases.emplace_back("instrumental");
    std::string joined;
    for (const auto& phrase : phrases)
        joined += (joined.empty() ? "" : ", ") + phrase;
    return joined;
}

int mapBpm(double hostBpm)
{
    auto bpm = static_cast<int>(std::lround(hostBpm));
    while (bpm > 0 && bpm < minBpm)
        bpm *= 2;
    while (bpm > maxBpm)
        bpm = static_cast<int>(std::lround(bpm / 2.0));
    return bpm;
}

std::optional<std::pair<std::string, bool>> mapTimeSignature(std::string_view metre)
{
    const auto slash = metre.find('/');
    if (slash == std::string_view::npos)
        return std::nullopt;
    const auto numerator = positiveNumber(metre.substr(0, slash));
    const auto denominator = positiveNumber(metre.substr(slash + 1));
    if (!numerator || !denominator)
        return std::nullopt;
    const auto is = [&](int n, int d)
    {
        return *numerator == n && *denominator == d;
    };
    if (is(2, 4) || is(2, 2))
        return std::pair<std::string, bool>{"2", false};
    if (is(3, 4) || is(3, 8) || is(9, 8))
        return std::pair<std::string, bool>{"3", false};
    if (is(4, 4) || is(4, 2) || is(12, 8))
        return std::pair<std::string, bool>{"4", false};
    if (is(6, 8) || is(6, 4))
        return std::pair<std::string, bool>{"6", false};
    return std::pair<std::string, bool>{"4", true}; // any other metre: "4" with the metre-chip warning
}

bool isKeyscale(std::string_view keyscale)
{
    if (keyscale.size() < 7 || keyscale.front() < 'A' || keyscale.front() > 'G')
        return false;
    auto rest = keyscale.substr(1);
    if (rest.front() == '#' || rest.front() == 'b')
        rest.remove_prefix(1);
    return rest == " major" || rest == " minor";
}

int stepsForQuality(std::string_view quality)
{
    if (quality == "draft")
        return 20;
    if (quality == "best")
        return 50;
    return 32;
}

Result<GenerationRequest> GenerationRequest::fromParams(const json::Value& params, std::uint32_t randomSeed,
                                                        int maxSongSeconds, bool studyAllowed)
{
    GenerationRequest request;
    const auto mode = params["mode"].asString().value_or("");
    request.mode = mode == "text_then_extract" ? Mode::textThenExtract : Mode::lego;

    request.track = params["track"].asString().value_or("");
    if (std::ranges::find(allowedTracks, request.track) == allowedTracks.end())
        return invalidParams(R"(The part ")" + request.track + R"(" is not one Sideman plays.)");

    const auto caption = params["caption"].asString().value_or("");
    if (caption.size() > maxCaptionLength)
        return invalidParams("The description is longer than 400 characters.");
    auto study = studyOf(params, studyAllowed);
    if (!study.ok())
        return study.error();
    request.study = std::move(study).value();
    request.caption = normaliseCaption(caption, !request.study || request.study->instrumentalSuffix);

    request.bpm = mapBpm(params["bpm"].asNumber().value_or(0.0));
    if (request.bpm < minBpm || request.bpm > maxBpm)
        return invalidParams("The tempo must be a positive number of beats per minute.");

    const auto metre = mapTimeSignature(params["time_signature"].asString().value_or(""));
    if (!metre)
        return invalidParams("The time signature must look like 4/4.");
    request.timeSignature = metre->first;
    request.metreApproximated = metre->second;

    if (const auto key = params["keyscale"].asString())
    {
        if (!isKeyscale(*key))
            return invalidParams(R"(The key must look like "F# minor" or "Bb major".)");
        request.keyscale = *key;
    }

    request.durationSeconds = params["duration_s"].asNumber().value_or(0.0);
    if (request.durationSeconds < minDuration || request.durationSeconds > maxDuration)
        return invalidParams("The song must be 10 to 240 seconds long.");
    if (request.durationSeconds > maxSongSeconds)
    {
        return makeError("song_too_long",
                         "On this computer songs can be at most " + std::to_string(maxSongSeconds) + " seconds long.");
    }

    request.steps = params["steps"].exists() ? static_cast<int>(params["steps"].asInt64().value_or(0))
                                             : stepsForQuality(params["quality"].asString().value_or("good"));
    if (request.steps < 8 || request.steps > 64)
        return invalidParams("Steps must be 8 to 64.");

    const auto takes = params["takes"].asInt64().value_or(1);
    if (takes < 1 || takes > 3)
        return invalidParams("One to three takes can be generated at a time.");
    const auto seed =
        params["seed"].exists() ? params["seed"].asInt64().value_or(0) : static_cast<std::int64_t>(randomSeed);
    if (seed < 0 || seed > 0xFFFFFFFFLL - 2)
        return invalidParams("The seed must be a whole number from 0 to 4294967293.");
    for (std::int64_t take = 0; take < takes; ++take)
        request.seeds.push_back(seed + take);

    request.targetLufs = params["target_lufs"].asNumber().value_or(request.targetLufs);
    if (const auto song = params["song_path"].asString())
        request.songPath = *song;
    if (const auto analysis = params["analysis_id"].asString())
        request.analysisId = *analysis;
    if (request.mode == Mode::lego && !request.songPath && !request.analysisId)
        return invalidParams("A part over the song needs the song (song_path or analysis_id).");
    if (request.mode == Mode::textThenExtract && (request.songPath || request.analysisId))
        return invalidParams("Without a song, no song_path or analysis_id is given.");
    return request;
}
} // namespace sideman::engine
