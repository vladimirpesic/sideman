// T1 tests of the progress ring (task P6.5, UX_SPEC §4, §12): the determinate fill eases in 200 ms on a stepped clock
// and jumps with reduced motion; the percentage shows only on large determinate rings; the indeterminate arc turns once
// per 1.2 s and stands still with reduced motion; done, and cancelled keeping the last progress; Esc asks to cancel;
// the arc is drawn in the accent colour.

#include "ui/ProgressRing.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
bool near(juce::Colour a, juce::Colour b)
{
    return std::abs(a.getRed() - b.getRed()) < 24 && std::abs(a.getGreen() - b.getGreen()) < 24
           && std::abs(a.getBlue() - b.getBlue()) < 24 && a.getAlpha() > 160;
}

juce::Image drawn(ProgressRing& ring)
{
    const juce::Image image(juce::Image::ARGB, ring.getWidth(), ring.getHeight(), true, juce::SoftwareImageType());
    juce::Graphics g(image);
    ring.paintEntireComponent(g, false);
    return image;
}
} // namespace

TEST_CASE("The fill eases to a new fraction in 200 ms, or jumps with reduced motion", "[ring]")
{
    double clock = 0.0;
    ProgressRing ring(ProgressRing::largeDiameter, [&clock] { return clock; });
    CHECK(ring.state() == ProgressRing::State::determinate);
    ring.setProgress(0.5);
    CHECK(ring.target() == 0.5);
    CHECK(ring.shownFraction() == 0.0);
    clock += 100.0;
    CHECK(ring.shownFraction() == Catch::Approx(0.25).margin(0.01)); // easeInOutCubic halfway
    clock += 100.0;
    CHECK(ring.shownFraction() == 0.5);
    ring.setProgress(1.7);
    CHECK(ring.target() == 1.0);

    SidemanLookAndFeel reduced(tokens::dark, true);
    ring.setLookAndFeel(&reduced);
    ring.setProgress(0.2);
    CHECK(ring.shownFraction() == 0.2);
    ring.setLookAndFeel(nullptr);
}

TEST_CASE("The percentage shows on large determinate rings only", "[ring]")
{
    double clock = 0.0;
    ProgressRing large(ProgressRing::largeDiameter, [&clock] { return clock; });
    ProgressRing small(ProgressRing::smallDiameter, [&clock] { return clock; });
    large.setProgress(0.42);
    small.setProgress(0.42);
    clock += 300.0;
    CHECK(large.percentText() == "42%");
    CHECK(small.percentText().isEmpty());
    CHECK(large.strokeWidth() == 3.0f);
    CHECK(small.strokeWidth() == 2.0f);
    large.setIndeterminate();
    CHECK(large.percentText().isEmpty());
    CHECK(large.getWidth() == 40 + (2 * tokens::layout::focusRingWidth));
}

TEST_CASE("The indeterminate arc turns once per 1.2 s, and stands still with reduced motion", "[ring]")
{
    double clock = 0.0;
    ProgressRing ring(ProgressRing::largeDiameter, [&clock] { return clock; });
    ring.setIndeterminate();
    CHECK(ring.state() == ProgressRing::State::indeterminate);
    clock = 300.0;
    CHECK(ring.sweepTurns() == Catch::Approx(0.25));
    clock = 1200.0;
    CHECK(ring.sweepTurns() == Catch::Approx(0.0));

    SidemanLookAndFeel reduced(tokens::dark, true);
    ring.setLookAndFeel(&reduced);
    clock = 300.0;
    CHECK(ring.sweepTurns() == 0.0);
    ring.setLookAndFeel(nullptr);
}

TEST_CASE("Done fills the ring, cancelled keeps the last progress; Esc asks to cancel", "[ring]")
{
    double clock = 0.0;
    ProgressRing ring(ProgressRing::largeDiameter, [&clock] { return clock; });
    ring.setProgress(0.6);
    ring.setCancelled(); // before the fill has eased there
    clock += 300.0;
    CHECK(ring.state() == ProgressRing::State::cancelled);
    CHECK(ring.shownFraction() == Catch::Approx(0.6));
    ring.setDone();
    clock += 300.0;
    CHECK(ring.state() == ProgressRing::State::done);
    CHECK(ring.target() == 1.0);

    int cancels = 0;
    CHECK_FALSE(ring.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey))); // nobody listens yet
    ring.onCancel([&] { ++cancels; });
    CHECK(ring.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    CHECK_FALSE(ring.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK(cancels == 1);
    ring.setTooltip("Cancel");
    CHECK(ring.getDescription() == "Cancel");
}

TEST_CASE("The arc is drawn in the accent colour from 12 o'clock", "[ring]")
{
    double clock = 0.0;
    SidemanLookAndFeel look(tokens::light);
    ProgressRing ring(ProgressRing::largeDiameter, [&clock] { return clock; });
    ring.setLookAndFeel(&look);
    ring.setProgress(0.25);
    clock += 300.0;
    const auto image = drawn(ring);
    const auto centre = ring.getLocalBounds().toFloat().getCentre();
    const float radius = (ProgressRing::largeDiameter - ring.strokeWidth()) / 2.0f;
    // A quarter: 12 to 3 o'clock is lit, 6 o'clock is the track only.
    const auto at = [&](float turns)
    {
        const auto angle = turns * juce::MathConstants<float>::twoPi;
        const auto point = centre + juce::Point<float>(std::sin(angle), -std::cos(angle)) * radius;
        return image.getPixelAt(juce::roundToInt(point.x), juce::roundToInt(point.y));
    };
    CHECK(near(at(0.125f), look.palette().accent));
    CHECK_FALSE(near(at(0.5f), look.palette().accent));
    ring.setLookAndFeel(nullptr);
}
