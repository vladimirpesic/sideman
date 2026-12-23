// T1 tests of motion (task P6.5, UX_SPEC §12): the durations, easings and reduced forms of every transition, the
// easing curves, transitions stepped on a clock, the critically damped spring, and the Reduce motion & effects setting.

#include "ui/Motion.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

using namespace sideman::ui;
namespace motion = sideman::ui::tokens::motion;

TEST_CASE("Every transition has the duration and easing of UX_SPEC section 12", "[motion]")
{
    CHECK(motionFor(Transition::hoverPress, false).durationMs == 120);
    CHECK(motionFor(Transition::popover, false).startScale == 0.98f);
    CHECK(motionFor(Transition::balanceDot, false).durationMs == 200);
    CHECK(motionFor(Transition::stateChange, false).easing == motion::Easing::easeInOutCubic);
    CHECK(motionFor(Transition::toast, false).slide == 8.0f);
    CHECK(motionFor(Transition::panelEnter, false).durationMs == 320);
    CHECK(motionFor(Transition::panelEnter, false).easing == motion::Easing::easeOutCubic);
    CHECK(motionFor(Transition::panelMove, false).easing == motion::Easing::easeInOutCubic);
    CHECK(motionFor(Transition::listReveal, false).staggerMs == 30);
    CHECK(motionFor(Transition::cardLift, false).startScale == 1.03f);
    CHECK(motionFor(Transition::dragRelease, false).spring);
}

TEST_CASE("With Reduce motion & effects, transitions fade briefly or happen at once", "[motion]")
{
    CHECK(motionFor(Transition::hoverPress, true).durationMs == 0);
    CHECK(motionFor(Transition::popover, true).startScale == 1.0f); // a fade only
    CHECK(motionFor(Transition::popover, true).durationMs == 80);
    CHECK(motionFor(Transition::toast, true).slide == 0.0f);
    CHECK(motionFor(Transition::listReveal, true).staggerMs == 0);
    CHECK(motionFor(Transition::cardLift, true).lift); // elevation only
    CHECK(motionFor(Transition::cardLift, true).startScale == 1.0f);
    CHECK_FALSE(motionFor(Transition::dragRelease, true).spring);
}

TEST_CASE("Nothing lasts longer than 400 ms, or 80 ms with reduced motion", "[motion]")
{
    for (const auto transition :
         {Transition::hoverPress, Transition::chipMorph, Transition::tooltip, Transition::popover,
          Transition::balanceDot, Transition::stateChange, Transition::toast, Transition::panelEnter,
          Transition::panelMove, Transition::listReveal, Transition::cardLift, Transition::dragRelease})
    {
        CHECK(motionFor(transition, false).durationMs <= motion::maximumMs);
        CHECK(motionFor(transition, true).durationMs <= motion::reducedFadeMs);
    }
}

namespace
{
bool rises(motion::Easing easing)
{
    float previous = 0.0f;
    for (int i = 1; i <= 100; ++i)
    {
        const float value = ease(easing, static_cast<float>(i) / 100.0f);
        if (value < previous)
            return false;
        previous = value;
    }
    return true;
}
} // namespace

TEST_CASE("The easing curves start at 0, end at 1 and never go back", "[motion]")
{
    for (const auto easing : {motion::Easing::easeOutCubic, motion::Easing::easeInOutCubic})
    {
        const bool ends = ease(easing, 0.0f) == 0.0f && ease(easing, 1.0f) == 1.0f && ease(easing, -1.0f) == 0.0f
                          && ease(easing, 2.0f) == 1.0f;
        CHECK(ends);
        CHECK(rises(easing));
    }
    CHECK(std::abs(ease(motion::Easing::easeOutCubic, 0.5f) - 0.875f) < 1e-6f);
    CHECK(std::abs(ease(motion::Easing::easeInOutCubic, 0.5f) - 0.5f) < 1e-6f);
}

TEST_CASE("A transition stepped on a clock follows its easing and ends on time", "[motion]")
{
    TransitionClock clock;
    clock.start(1000.0, motionFor(Transition::balanceDot, false));
    CHECK(clock.progress(1000.0) == 0.0f);
    CHECK(std::abs(clock.progress(1100.0) - 0.875f) < 1e-6f); // halfway through 200 ms of easeOutCubic
    CHECK_FALSE(clock.finished(1199.0));
    CHECK(clock.finished(1200.0));
    CHECK(clock.progress(1500.0) == 1.0f);
    clock.start(2000.0, motionFor(Transition::balanceDot, true)); // reduced: no animation at all
    CHECK(clock.finished(2000.0));
    CHECK(clock.progress(2000.0) == 1.0f);
}

namespace
{
// Steps a spring at 120 Hz for up to two seconds; returns the seconds it took to settle and the furthest it went past
// the target, in the direction it travelled.
std::pair<double, double> settle(Spring& spring, double target)
{
    const double direction = spring.position <= target ? 1.0 : -1.0;
    double overshoot = 0.0;
    double elapsed = 0.0;
    while (!spring.settled(target) && elapsed < 2.0)
    {
        spring.advance(target, 1.0 / 120.0);
        overshoot = std::max(overshoot, (spring.position - target) * direction);
        elapsed += 1.0 / 120.0;
    }
    return {elapsed, overshoot};
}
} // namespace

TEST_CASE("A released card springs to its place without overshoot", "[motion]")
{
    Spring spring{.position = 0.0, .velocity = 0.0};
    const auto [elapsed, overshoot] = settle(spring, 240.0);
    CHECK(spring.settled(240.0));
    CHECK(overshoot <= 1e-9); // critically damped
    CHECK(elapsed < 0.6);     // well within a second at the tokens' response
    // A card thrown away from its place comes back without passing it.
    Spring thrown{.position = 240.0, .velocity = 3000.0};
    const auto [backIn, passed] = settle(thrown, 0.0);
    CHECK(thrown.settled(0.0));
    CHECK(backIn < 2.0);
    CHECK(passed <= 1e-6);
}

TEST_CASE("Reduce motion & effects follows the system unless set", "[motion]")
{
    CHECK(reduceMotion(ReduceMotionSetting::matchSystem, true));
    CHECK_FALSE(reduceMotion(ReduceMotionSetting::matchSystem, false));
    CHECK(reduceMotion(ReduceMotionSetting::on, false));
    CHECK_FALSE(reduceMotion(ReduceMotionSetting::off, true));
    // The system's preference is read without failing, whatever it is on this computer.
    const bool system = systemPrefersReducedMotion();
    CHECK(reduceMotion(ReduceMotionSetting::matchSystem, system) == system);
}
