// T1 tests of the balance dots (task P6.5, UX_SPEC §4, §7.1): a dot fills in 200 ms on a stepped clock, at once with
// Reduce motion & effects; the tooltip names what is covered and what could be added; only an empty dot asks for its
// menu; lit dots are drawn in the accent colour; the measured width holds every dot and label.

#include "ui/BalanceDots.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
// The colour at the centre of a dot after drawing the component into an image.
juce::Colour centreOf(BalanceDots& dots, int dimension)
{
    const juce::Image image(juce::Image::ARGB, dots.getWidth(), dots.getHeight(), true, juce::SoftwareImageType());
    juce::Graphics g(image);
    dots.paintEntireComponent(g, false);
    const auto centre = dots.dotBounds(dimension).getCentre().roundToInt();
    return image.getPixelAt(centre.x, centre.y);
}

bool near(juce::Colour a, juce::Colour b)
{
    return std::abs(a.getRed() - b.getRed()) < 16 && std::abs(a.getGreen() - b.getGreen()) < 16
           && std::abs(a.getBlue() - b.getBlue()) < 16 && a.getAlpha() > 200;
}
} // namespace

TEST_CASE("A dot fills in 200 ms, or at once with reduced motion", "[balance]")
{
    double clock = 1000.0;
    BalanceDots dots([&clock] { return clock; });
    dots.setSize(320, 24);
    CHECK(dots.fill(0) == 0.0f);
    dots.setCoverage({true, false, false, false});
    CHECK(dots.fill(0) == 0.0f);
    clock += 100.0;
    CHECK(dots.fill(0) > 0.8f); // easeOutCubic halfway: 0.875
    CHECK(dots.fill(0) < 1.0f);
    clock += 100.0;
    CHECK(dots.fill(0) == 1.0f);
    dots.setCoverage({false, false, false, false});
    CHECK(dots.fill(0) == 0.0f); // empties at once

    SidemanLookAndFeel reduced(tokens::dark, true);
    BalanceDots calm([&clock] { return clock; });
    calm.setLookAndFeel(&reduced);
    calm.setCoverage({false, true, false, false});
    CHECK(calm.fill(1) == 1.0f);
    calm.setLookAndFeel(nullptr);
}

TEST_CASE("The tooltip says what is covered and what could be added", "[balance]")
{
    BalanceDots dots;
    CHECK(dots.getTooltip().startsWith("Lit dots show what your description covers"));
    CHECK_FALSE(dots.getTooltip().contains("Covered:"));
    dots.setCoverage({true, false, true, false});
    CHECK(dots.coverageText() == "Covered: Sound, Feel. Could add: Playing, Style.");
    CHECK(dots.getTooltip().contains("Covered: Sound, Feel. Could add: Playing, Style."));
    CHECK(dots.getTooltip().endsWith("Three or four lit dots usually give the most predictable takes."));
    CHECK(dots.getTitle() == "Description balance");
    CHECK(dots.getDescription() == "Description covers Sound, Feel.");
    dots.setCoverage({true, true, true, true});
    CHECK_FALSE(dots.getTooltip().contains("Could add"));
}

TEST_CASE("Only an empty dot asks for its menu", "[balance]")
{
    double clock = 0.0;
    BalanceDots dots([&clock] { return clock; });
    dots.setSize(320, 24);
    dots.setCoverage({true, false, false, false});
    const auto centre = [&](int dimension)
    {
        return dots.dotBounds(dimension).getCentre();
    };
    CHECK(dots.emptyDotAt(centre(0)) == -1); // lit: nothing to add
    CHECK(dots.emptyDotAt(centre(2)) == 2);
    CHECK(dots.emptyDotAt(centre(2).translated(12.0f, 0.0f)) == 2); // its label too
    CHECK(dots.emptyDotAt({319.0f, 12.0f}) == -1);
}

TEST_CASE("Lit dots are drawn in the accent colour, empty ones are not", "[balance]")
{
    double clock = 0.0;
    BalanceDots dots([&clock] { return clock; });
    SidemanLookAndFeel look(tokens::light);
    dots.setLookAndFeel(&look);
    dots.setSize(320, 24);
    dots.setCoverage({false, false, false, true});
    clock += 500.0;
    CHECK(near(centreOf(dots, 3), look.palette().accent));
    CHECK_FALSE(near(centreOf(dots, 0), look.palette().accent));
    dots.setLookAndFeel(nullptr);
}

TEST_CASE("The measured width holds every dot and label", "[balance]")
{
    double clock = 0.0;
    BalanceDots dots([&clock] { return clock; });
    dots.setSize(400, 24);
    const int width = dots.idealWidth();
    CHECK(static_cast<float>(width) > dots.dotBounds(BalanceDots::dimensions - 1).getRight());
    CHECK(dots.emptyDotAt({static_cast<float>(width) - 2.0f, 12.0f}) == BalanceDots::dimensions - 1); // "Style"
    CHECK(dots.emptyDotAt({static_cast<float>(width) + 2.0f, 12.0f}) == -1);
}
