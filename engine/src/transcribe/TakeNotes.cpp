#include "transcribe/TakeNotes.h"

#include "KeyProfiles.h"
#include "common/Json.h"
#include "prompts/EmbeddedTexts.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>

namespace sideman::engine::transcribe
{
namespace
{
constexpr double singleLineShare = 0.95;
constexpr double ghostWindowSeconds = 0.06;
constexpr std::array<int, 3> ghostIntervals{12, 19, 24};
constexpr double centsPerBin = 100.0 / 3.0;
constexpr int bassNoteLimit = 52;
constexpr double keyConfidence = 0.3;
constexpr int lowestPianoKey = 21;
constexpr int highestPianoKey = 108;

Error invalid(const std::string& problem)
{
    return makeError("invalid_profiles", "The instrument profiles are incomplete: " + problem + ".");
}

std::optional<InstrumentProfile> profileFrom(json::Value entry)
{
    const auto instrument = entry["instrument"].asString();
    const auto lowest = entry["lowest_pitch"].asInt64();
    const auto highest = entry["highest_pitch"].asInt64();
    const auto singleLine = entry["single_line"].asBool();
    const auto onset = entry["onset_threshold"].asNumber();
    const auto frame = entry["frame_threshold"].asNumber();
    if (!instrument || instrument->empty() || !lowest || !highest || !singleLine || !onset || !frame)
        return std::nullopt;
    if (*lowest < lowestPianoKey || *highest > highestPianoKey || *lowest > *highest || *onset <= 0.0 || *onset >= 1.0
        || *frame <= 0.0 || *frame >= 1.0)
        return std::nullopt;
    return InstrumentProfile{.instrument = *instrument,
                             .lowestPitch = static_cast<int>(*lowest),
                             .highestPitch = static_cast<int>(*highest),
                             .singleLine = *singleLine,
                             .onsetThreshold = static_cast<float>(*onset),
                             .frameThreshold = static_cast<float>(*frame)};
}

// The share of the sounding time during which at most one note sounds (1 when nothing sounds).
double monophonicShare(const std::vector<notation::PlayedNote>& played)
{
    std::vector<std::pair<double, int>> edges; // time, +1 at a start, −1 at an end; ends first at equal times
    edges.reserve(played.size() * 2);
    for (const auto& note : played)
    {
        edges.emplace_back(note.startSeconds, 1);
        edges.emplace_back(note.endSeconds, -1);
    }
    std::ranges::sort(edges);
    double sounding = 0.0;
    double single = 0.0;
    int active = 0;
    double last = 0.0;
    for (const auto& [time, change] : edges)
    {
        const double span = time - last;
        if (active >= 1)
            sounding += span;
        if (active == 1)
            single += span;
        active += change;
        last = time;
    }
    return sounding > 0.0 ? single / sounding : 1.0;
}

// The median of a note's bends in cents; nothing when it is zero or there are none.
std::optional<double> medianBend(std::vector<int> bends)
{
    if (bends.empty())
        return std::nullopt;
    std::ranges::sort(bends);
    const std::size_t middle = bends.size() / 2;
    const double bins = bends.size() % 2 == 1 ? bends[middle] : (bends[middle - 1] + bends[middle]) / 2.0;
    if (bins == 0.0)
        return std::nullopt;
    return bins * centsPerBin;
}

struct Working
{
    notation::PlayedNote note;
    float amplitude = 0.0f;
    std::vector<int> bends;
};

// Single-line cleanup: overtone ghosts out, then each note cut at the next onset (of two notes starting together the
// stronger stays).
std::vector<Working> singleLine(std::vector<Working> notes)
{
    std::vector<Working> kept;
    for (const auto& candidate : notes)
    {
        const bool ghost = std::ranges::any_of(
            notes,
            [&candidate](const Working& other)
            {
                return other.amplitude > candidate.amplitude
                       && std::abs(other.note.startSeconds - candidate.note.startSeconds) <= ghostWindowSeconds
                       && std::ranges::any_of(ghostIntervals, [&](int interval)
                                              { return candidate.note.pitch - other.note.pitch == interval; });
            });
        if (!ghost)
            kept.push_back(candidate);
    }
    std::ranges::sort(kept,
                      [](const Working& a, const Working& b)
                      {
                          return a.note.startSeconds != b.note.startSeconds ? a.note.startSeconds < b.note.startSeconds
                                                                            : a.amplitude > b.amplitude;
                      });
    std::vector<Working> line;
    for (auto& note : kept)
    {
        if (!line.empty() && line.back().note.startSeconds == note.note.startSeconds)
            continue; // the weaker of two notes that start together
        if (!line.empty())
            line.back().note.endSeconds = std::min(line.back().note.endSeconds, note.note.startSeconds);
        line.push_back(std::move(note));
    }
    std::erase_if(line, [](const Working& w) { return w.note.endSeconds <= w.note.startSeconds; });
    return line;
}

// Looks for an augmenting path from reference note `start` (Kuhn's algorithm, with an explicit stack); true when the
// matching grew.
bool augment(std::size_t start, const std::vector<std::vector<std::size_t>>& candidates, std::vector<bool>& visited,
             std::vector<std::optional<std::size_t>>& matchOfEstimate)
{
    struct Frame
    {
        std::size_t reference = 0;
        std::size_t next = 0;               // the next candidate to try
        std::optional<std::size_t> entered; // the estimate matched to `reference` that led here
    };

    std::vector<Frame> stack{{.reference = start, .next = 0, .entered = std::nullopt}};
    while (!stack.empty())
    {
        const std::size_t reference = stack.back().reference;
        const auto& list = candidates[reference];
        if (stack.back().next == list.size())
        {
            stack.pop_back();
            continue;
        }
        const std::size_t estimate = list[stack.back().next++];
        if (visited[estimate])
            continue;
        visited[estimate] = true;
        if (const auto owner = matchOfEstimate[estimate])
        {
            stack.push_back({.reference = *owner, .next = 0, .entered = estimate});
            continue;
        }
        // A free estimate: each frame's reference takes the estimate found above it.
        std::optional<std::size_t> taken = estimate;
        for (auto frame = stack.rbegin(); frame != stack.rend() && taken; ++frame)
        {
            matchOfEstimate[*taken] = frame->reference;
            taken = frame->entered;
        }
        return true;
    }
    return false;
}
} // namespace

const InstrumentProfile* InstrumentProfiles::find(std::string_view instrument) const
{
    const auto found = profiles.find(instrument);
    return found == profiles.end() ? nullptr : &found->second;
}

std::string InstrumentProfiles::partName(int program, std::string_view instrument) const
{
    if (const auto found = partNames.find(program); found != partNames.end())
        return found->second;
    std::string name(instrument);
    if (!name.empty())
        name.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(name.front())));
    return name;
}

Result<InstrumentProfiles> parseProfiles(std::string_view text)
{
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("the file is not JSON");
    const auto root = document.value().root();
    InstrumentProfiles result;
    const auto profiles = root["profiles"];
    if (profiles.size() == 0)
        return invalid("no profiles");
    for (std::size_t i = 0; i < profiles.size(); ++i)
    {
        auto profile = profileFrom(profiles.at(i));
        if (!profile)
            return invalid("profile " + std::to_string(i + 1) + " is incomplete or out of range");
        auto name = profile->instrument;
        result.profiles.emplace(std::move(name), std::move(*profile));
    }
    const auto names = root["part_names"];
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        const auto program = names.at(i)["program"].asInt64();
        const auto partName = names.at(i)["part_name"].asString();
        if (!program || *program < 0 || *program > 127 || !partName || partName->empty())
            return invalid("part name " + std::to_string(i + 1) + " is incomplete");
        result.partNames[static_cast<int>(*program)] = *partName;
    }
    return result;
}

const Result<InstrumentProfiles>& builtInProfiles()
{
    static const Result<InstrumentProfiles> profiles = []
    {
        const auto text = embeddedText("instrument_profiles.json");
        return text ? parseProfiles(*text) : Result<InstrumentProfiles>(invalid("instrument_profiles.json is missing"));
    }();
    return profiles;
}

NoteSettings settingsFor(const InstrumentProfile& profile)
{
    NoteSettings settings;
    settings.onsetThreshold = profile.onsetThreshold;
    settings.frameThreshold = profile.frameThreshold;
    settings.lowestPitch = profile.lowestPitch;
    settings.highestPitch = profile.highestPitch;
    return settings;
}

TakeNotes takeNotes(const std::vector<NoteEvent>& events, const InstrumentProfile& profile)
{
    std::vector<Working> notes;
    notes.reserve(events.size());
    for (const auto& event : events)
    {
        const auto velocity = static_cast<int>(std::lround(127.0 * static_cast<double>(event.amplitude)));
        notes.push_back({.note = {.startSeconds = frameToSeconds(event.startFrame),
                                  .endSeconds = frameToSeconds(event.endFrame),
                                  .pitch = event.pitch,
                                  .velocity = std::clamp(velocity, 1, 127),
                                  .bendCents = std::nullopt},
                         .amplitude = event.amplitude,
                         .bends = event.bends});
    }
    const auto byTime = [](const Working& a, const Working& b)
    {
        return a.note.startSeconds != b.note.startSeconds ? a.note.startSeconds < b.note.startSeconds
                                                          : a.note.pitch < b.note.pitch;
    };
    std::ranges::sort(notes, byTime);

    TakeNotes result;
    std::vector<notation::PlayedNote> plain;
    plain.reserve(notes.size());
    for (const auto& w : notes)
        plain.push_back(w.note);
    result.singleLine = profile.singleLine || monophonicShare(plain) >= singleLineShare;
    if (result.singleLine)
    {
        notes = singleLine(std::move(notes));
        for (auto& w : notes)
            w.note.bendCents = medianBend(w.bends);
        std::ranges::sort(notes, byTime);
    }
    result.played.reserve(notes.size());
    for (const auto& w : notes)
        result.played.push_back(w.note);
    return result;
}

std::optional<notation::Key> keyOfNotes(const std::vector<notation::PlayedNote>& played)
{
    notation::PitchClassProfile profile{};
    notation::PitchClassProfile bass{};
    bool anyBass = false;
    double total = 0.0;
    for (const auto& note : played)
    {
        const double weight = (note.endSeconds - note.startSeconds) * note.velocity;
        const auto pitchClass = static_cast<std::size_t>(((note.pitch % 12) + 12) % 12);
        profile[pitchClass] += weight;
        total += weight;
        if (note.pitch < bassNoteLimit)
        {
            bass[pitchClass] += weight;
            anyBass = true;
        }
    }
    if (total <= 0.0)
        return std::nullopt;
    const auto ranking =
        notation::rankKeys(profile, anyBass ? &bass : nullptr, notation::KeyProfileSet::albrechtShanahan, 1.0);
    if (ranking.confidence < keyConfidence)
        return std::nullopt;
    return ranking.candidates.front().key;
}

NoteScore scoreNotes(const std::vector<ScoredNote>& reference, const std::vector<ScoredNote>& estimated,
                     double tolerance)
{
    if (reference.empty() || estimated.empty())
        return {};
    std::vector<std::vector<std::size_t>> candidates(reference.size());
    for (std::size_t r = 0; r < reference.size(); ++r)
    {
        for (std::size_t e = 0; e < estimated.size(); ++e)
        {
            const double distance =
                std::nearbyint(std::abs(reference[r].onsetSeconds - estimated[e].onsetSeconds) * 10'000.0) / 10'000.0;
            if (reference[r].pitch == estimated[e].pitch && distance <= tolerance)
                candidates[r].push_back(e);
        }
    }
    std::vector<std::optional<std::size_t>> matchOfEstimate(estimated.size());
    std::size_t matched = 0;
    for (std::size_t r = 0; r < reference.size(); ++r)
    {
        std::vector<bool> visited(estimated.size(), false);
        if (augment(r, candidates, visited, matchOfEstimate))
            ++matched;
    }
    NoteScore score;
    score.matched = matched;
    score.precision = static_cast<double>(matched) / static_cast<double>(estimated.size());
    score.recall = static_cast<double>(matched) / static_cast<double>(reference.size());
    score.f1 = matched == 0 ? 0.0 : 2.0 * score.precision * score.recall / (score.precision + score.recall);
    return score;
}
} // namespace sideman::engine::transcribe
