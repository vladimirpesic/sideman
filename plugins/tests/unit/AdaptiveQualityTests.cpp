// T1 tests of the adaptive quality monitor (task P6.5, plan §5.2, UX_SPEC §12): 30 frames in a row over 12 ms reduce
// the effects once and for good until reset, a fast frame starts the count again; the look's reduced effects and its
// raised shadow follow Reduce motion & effects and the monitor.

#include "ui/AdaptiveQuality.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

TEST_CASE("Thirty slow frames in a row reduce the effects once, until the window opens again", "[quality]")
{
    AdaptiveQuality monitor;
    int degradations = 0;
    monitor.onDegrade([&] { ++degradations; });
    for (int i = 0; i < 29; ++i)
        monitor.addFrame(13.0);
    CHECK(monitor.slowFrames() == 29);
    monitor.addFrame(12.0); // within the budget: the run starts again
    CHECK(monitor.slowFrames() == 0);
    for (int i = 0; i < 29; ++i)
        monitor.addFrame(20.0);
    CHECK_FALSE(monitor.degraded());
    monitor.addFrame(20.0);
    CHECK(monitor.degraded());
    for (int i = 0; i < 60; ++i)
        monitor.addFrame(i % 2 == 0 ? 4.0 : 30.0); // fast frames do not restore the effects
    CHECK(monitor.degraded());
    CHECK(degradations == 1);
    monitor.reset();
    CHECK_FALSE(monitor.degraded());
    CHECK(monitor.slowFrames() == 0);
}

TEST_CASE("Reduced effects follow Reduce motion & effects and the monitor; raised surfaces drop to level 1",
          "[quality]")
{
    SidemanLookAndFeel look(tokens::dark);
    CHECK_FALSE(look.reducedEffects());
    CHECK(look.raisedShadow().blur == tokens::dark.level2.blur);
    look.setEffectsDegraded(true);
    CHECK(look.reducedEffects());
    CHECK(look.raisedShadow().blur == tokens::dark.level1.blur);
    look.setEffectsDegraded(false);
    look.setReduceMotion(true);
    CHECK(look.reducedEffects());
    CHECK(look.raisedShadow().offsetY == tokens::dark.level1.offsetY);
}
