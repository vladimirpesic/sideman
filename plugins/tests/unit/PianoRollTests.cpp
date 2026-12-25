// T1 test of the notes preview on a take card (UX_SPEC §6.12, plan §10.4): a frame of a long, dense take is drawn
// within the budget.

#include "ui/PianoRoll.h"
#include "ui/Theme.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <vector>

#if defined(NDEBUG)
namespace
{
// Three minutes of a dense keyboard part at 120 BPM: a three-note chord on every 8th under a 16th-note line.
sideman::notation::Notes denseTake()
{
    sideman::notation::Notes notes;
    for (int eighth = 0; eighth < 720; ++eighth)
    {
        const double start = eighth * 0.25;
        for (const int pitch : {48 + (eighth % 4), 52 + (eighth % 3), 55})
            notes.played.push_back({.startSeconds = start,
                                    .endSeconds = start + 0.22,
                                    .pitch = pitch,
                                    .velocity = 70,
                                    .bendCents = std::nullopt});
        notes.played.push_back({.startSeconds = start,
                                .endSeconds = start + 0.12,
                                .pitch = 72 + (eighth % 7),
                                .velocity = 90,
                                .bendCents = std::nullopt});
        notes.played.push_back({.startSeconds = start + 0.125,
                                .endSeconds = start + 0.245,
                                .pitch = 74 + (eighth % 5),
                                .velocity = 85,
                                .bendCents = std::nullopt});
    }
    return notes;
}
} // namespace

TEST_CASE("A frame of a long take's notes preview is drawn within the time budget", "[ui][pianoroll]")
{
    // Plan §10.4: the notes preview draws in at most 2 ms a frame (optimised builds), here at 200 % on the card's
    // waveform area, with the playhead moving as while the DAW plays. JUCE's software renderer is the measure on every
    // system: a CI runner has no graphics card for Direct2D or Core Graphics to draw with.
    const auto notes = denseTake();
    const auto palette = sideman::ui::paletteOf(sideman::ui::tokens::dark);
    const juce::Image frame(juce::Image::ARGB, 720, 80, true, juce::SoftwareImageType());
    constexpr int frames = 60;
    const auto started = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i)
    {
        juce::Graphics g(frame);
        g.addTransform(juce::AffineTransform::scale(2.0f));
        sideman::ui::paintPianoRoll(g, {0.0f, 0.0f, 360.0f, 40.0f}, notes, 180.0, i * 3.0, palette);
    }
    const auto perFrame = (std::chrono::steady_clock::now() - started) / frames;
    CHECK(perFrame <= std::chrono::milliseconds(2));
}
#endif
