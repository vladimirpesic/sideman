#pragma once

#include "common/Json.h"
#include "common/Result.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::engine
{
// The parts Sideman plays (plan §2.3, UX instrument tiles), as the generator's track names.
inline constexpr std::array<std::string_view, 10> allowedTracks{"drums", "bass",  "guitar",    "keyboard",   "strings",
                                                                "synth", "brass", "woodwinds", "percussion", "fx"};

// An audio.generate request assembled exactly as plan §6.7 prescribes, from params valid against
// engine/src/http/schemas/audio-generate.json.
struct GenerationRequest
{
    enum class Mode
    {
        lego,            // a part over the song
        textThenExtract, // no song: write the part, then pick the instrument out of it
    };

    Mode mode = Mode::lego;
    std::string track;
    std::string caption; // normalised, sent verbatim
    int bpm = 0;         // host tempo mapped into 30–300
    std::optional<std::string> keyscale;
    std::string timeSignature;      // the numerator string
    bool metreApproximated = false; // the metre had no direct equivalent and is sent as "4" (metre-chip warning)
    double durationSeconds = 0.0;
    int steps = 0;
    double shift = 1.0;
    std::vector<std::int64_t> seeds; // seed, seed+1, … one per take
    std::optional<std::string> songPath;
    std::optional<std::string> analysisId;
    double targetLufs = -18.0; // plan §8.5

    // The settings the generation settings study varies (plan §6.11, task P5.6). Only an engine started with --study
    // accepts them; the plugin never sends them.
    struct Study
    {
        std::optional<double> guidanceScale;         // the performer's guidance (default 1.0)
        std::optional<double> lmTemperature;         // the arranger's sampling temperature (default 0.85)
        std::optional<std::string> lmNegativePrompt; // what the arranger avoids
        bool useCotCaption = false;                  // the arranger rewrites the description (no-song mode)
        bool instrumentalSuffix = true;              // ", instrumental" appended when absent
        std::optional<int> dominanceSteps;           // measure each take's instrument dominance with an extract pass
    };

    std::optional<Study> study;

    // From validated params; `randomSeed` is used when the params name no seed. `maxSongSeconds` is the tier's limit
    // (60 s on computers with little memory, plan §8.7); `studyAllowed` is true in an engine started with --study.
    // Errors "invalid_params" (with the reason) and "song_too_long".
    static Result<GenerationRequest> fromParams(const json::Value& params, std::uint32_t randomSeed, int maxSongSeconds,
                                                bool studyAllowed = false);
};

// §6.7 rules, exposed for their tests.
// Trimmed, spaces collapsed, repeated phrases removed, ", instrumental" appended when absent (unless the study turns
// the suffix off).
std::string normaliseCaption(std::string_view caption, bool appendInstrumental = true);
// A polished description as the editor takes it (plan §6.3 layer 3): one line, spaces collapsed, no closing full stop,
// at most 400 characters, cut after the last whole phrase (or word) that fits.
std::string tidyPolishedCaption(std::string_view text);
int mapBpm(double hostBpm); // rounded, doubled below 30, halved above 300
// "2/4" → "2" … ; nothing for a metre that is not N/D with positive numbers.
std::optional<std::pair<std::string, bool>> mapTimeSignature(std::string_view metre);
bool isKeyscale(std::string_view keyscale);    // "F# minor", "Bb major"
int stepsForQuality(std::string_view quality); // Draft 20, Good 32, Best 50
} // namespace sideman::engine
