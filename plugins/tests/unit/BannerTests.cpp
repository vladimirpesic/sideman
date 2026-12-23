// T1 tests of the banner (task P6.5, UX_SPEC §3.3, §4): at most two small fix buttons and ×, which report; the copy
// wraps and the banner grows to hold it; the parts are laid out icon, text, fixes, × without overlapping; it fades in
// over 200 ms once it appears, and at once in 80 ms with reduced motion.

#include "ui/Banner.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
const char* const engineStopped =
    "The sound engine stopped responding: it may have closed unexpectedly. Restart the engine to continue.";
} // namespace

TEST_CASE("Fix buttons and Close report; at most two fixes", "[banner]")
{
    Banner banner(Banner::Level::error, engineStopped, {"Restart engine", "Copy diagnostics", "Third"});
    std::vector<int> fixes;
    int dismissals = 0;
    banner.onFix([&](int fix) { fixes.push_back(fix); });
    banner.onDismiss([&] { ++dismissals; });
    REQUIRE(banner.fixButton(0) != nullptr);
    REQUIRE(banner.fixButton(1) != nullptr);
    CHECK(banner.fixButton(2) == nullptr);
    CHECK(banner.fixButton(0)->isSmall());
    CHECK(banner.fixButton(0)->kind() == SidemanButton::Kind::secondary);
    banner.fixButton(1)->onClick();
    banner.fixButton(0)->onClick();
    banner.dismissButton().onClick();
    CHECK(fixes == std::vector<int>{1, 0});
    CHECK(dismissals == 1);
    CHECK(banner.dismissButton().getTooltip() == "Close");
    CHECK(banner.getTitle() == engineStopped);
}

TEST_CASE("The copy wraps and the banner grows to hold it", "[banner]")
{
    SidemanLookAndFeel look(tokens::dark);
    Banner banner(Banner::Level::warning, engineStopped, {"Restart engine"});
    banner.setLookAndFeel(&look);
    const int wide = banner.idealHeight(1400);
    const int narrow = banner.idealHeight(420);
    CHECK(wide == tokens::layout::hitTarget + 12); // one line: the buttons set the height
    CHECK(narrow > wide);
    banner.setSize(420, narrow);
    CHECK(banner.textArea().getBottom() <= static_cast<float>(narrow));
    banner.setLookAndFeel(nullptr);
}

TEST_CASE("Icon, text, fixes and Close sit in order without overlapping", "[banner]")
{
    SidemanLookAndFeel look(tokens::light);
    Banner banner(Banner::Level::error, engineStopped, {"Restart engine", "Copy diagnostics"});
    banner.setLookAndFeel(&look);
    banner.setSize(900, banner.idealHeight(900));
    const auto text = banner.textArea();
    const auto first = banner.fixButton(0)->getBounds().reduced(tokens::layout::focusRingWidth).toFloat();
    const auto second = banner.fixButton(1)->getBounds().reduced(tokens::layout::focusRingWidth).toFloat();
    const auto close = banner.dismissButton().getBounds().toFloat();
    CHECK(text.getX() > 12.0f);
    CHECK(text.getRight() <= first.getX());
    CHECK(first.getRight() < second.getX());
    CHECK(second.getRight() < close.getX());
    CHECK(close.getRight() <= 900.0f - 6.0f);
    CHECK(close.getWidth() == static_cast<float>(tokens::layout::hitTarget));
    banner.setLookAndFeel(nullptr);
}

TEST_CASE("It fades in over 200 ms once it appears, in 80 ms with reduced motion", "[banner]")
{
    double clock = 0.0;
    juce::Component region;
    region.setSize(900, 200);
    Banner banner(Banner::Level::error, engineStopped, {}, [&clock] { return clock; });
    region.addAndMakeVisible(banner);
    CHECK(banner.opacity() == 0.0f);
    clock += 100.0;
    CHECK(banner.opacity() > 0.0f);
    CHECK(banner.opacity() < 1.0f);
    clock += 100.0;
    CHECK(banner.opacity() == 1.0f);

    SidemanLookAndFeel reduced(tokens::dark, true);
    juce::Component calmRegion;
    calmRegion.setLookAndFeel(&reduced);
    Banner calm(Banner::Level::warning, engineStopped, {}, [&clock] { return clock; });
    calmRegion.addAndMakeVisible(calm);
    clock += 80.0;
    CHECK(calm.opacity() == 1.0f);
    calmRegion.removeChildComponent(&calm);
    calmRegion.setLookAndFeel(nullptr);
    region.removeChildComponent(&banner);
}
