#include "ui/Motion.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <numbers>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace sideman::ui
{
namespace motion = tokens::motion;

namespace
{
constexpr int instant = 0;

MotionSpec fullMotion(Transition transition) noexcept
{
    switch (transition)
    {
    case Transition::hoverPress:
    case Transition::chipMorph:
        return {.durationMs = motion::quickMs, .easing = motion::enter};
    case Transition::tooltip:
        return {.durationMs = motion::quickMs, .easing = motion::enter, .fade = true};
    case Transition::popover:
        return {.durationMs = motion::quickMs,
                .easing = motion::enter,
                .fade = true,
                .startScale = motion::popoverStartScale};
    case Transition::balanceDot:
        return {.durationMs = motion::stateMs, .easing = motion::enter};
    case Transition::stateChange:
        return {.durationMs = motion::stateMs, .easing = motion::move, .fade = true};
    case Transition::toast:
        return {.durationMs = motion::stateMs, .easing = motion::enter, .fade = true, .slide = motion::toastSlide};
    case Transition::panelEnter:
        return {.durationMs = motion::panelMs, .easing = motion::enter};
    case Transition::panelMove:
        return {.durationMs = motion::panelMs, .easing = motion::move};
    case Transition::listReveal:
        return {.durationMs = motion::stateMs, .easing = motion::enter, .fade = true, .staggerMs = motion::staggerMs};
    case Transition::cardLift:
        return {.durationMs = motion::quickMs, .easing = motion::enter, .startScale = motion::liftScale, .lift = true};
    case Transition::dragRelease:
        return {.durationMs = motion::springResponseMs, .easing = motion::enter, .spring = true};
    }
    return {};
}

MotionSpec reducedMotion(Transition transition) noexcept
{
    switch (transition)
    {
    case Transition::hoverPress:
    case Transition::chipMorph:
    case Transition::balanceDot:
    case Transition::dragRelease:
        return {.durationMs = instant, .easing = motion::enter};
    case Transition::tooltip:
    case Transition::popover:
    case Transition::stateChange:
    case Transition::toast:
    case Transition::panelEnter:
    case Transition::panelMove:
    case Transition::listReveal: // no stagger
        return {.durationMs = motion::reducedFadeMs, .easing = motion::enter, .fade = true};
    case Transition::cardLift:
        return {.durationMs = instant, .easing = motion::enter, .lift = true}; // elevation only
    }
    return {};
}

#if defined(__linux__)
// KDE: kdeglobals, [KDE] AnimationDurationFactor=0 turns animations off.
std::optional<bool> kdePrefersReducedMotion()
{
    const auto configHome = juce::SystemStats::getEnvironmentVariable(
        "XDG_CONFIG_HOME",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".config").getFullPathName());
    const auto file = juce::File(configHome).getChildFile("kdeglobals");
    if (!file.existsAsFile())
        return std::nullopt;
    bool inKdeSection = false;
    for (const auto& line : juce::StringArray::fromLines(file.loadFileAsString()))
    {
        const auto trimmed = line.trim();
        if (trimmed.startsWith("["))
            inKdeSection = trimmed == "[KDE]";
        else if (inKdeSection && trimmed.startsWith("AnimationDurationFactor="))
            return trimmed.fromFirstOccurrenceOf("=", false, false).getDoubleValue() <= 0.0;
    }
    return std::nullopt;
}

// GNOME and other GTK desktops: org.gnome.desktop.interface enable-animations.
std::optional<bool> gnomePrefersReducedMotion()
{
    juce::ChildProcess gsettings;
    if (!gsettings.start(juce::StringArray{"gsettings", "get", "org.gnome.desktop.interface", "enable-animations"},
                         juce::ChildProcess::wantStdOut))
        return std::nullopt;
    const auto output = gsettings.readAllProcessOutput().trim();
    if (!gsettings.waitForProcessToFinish(1000) || gsettings.getExitCode() != 0)
        return std::nullopt;
    if (output == "false")
        return true;
    if (output == "true")
        return false;
    return std::nullopt;
}
#endif
} // namespace

MotionSpec motionFor(Transition transition, bool reduced) noexcept
{
    return reduced ? reducedMotion(transition) : fullMotion(transition);
}

float ease(motion::Easing easing, float t) noexcept
{
    const float x = std::clamp(t, 0.0f, 1.0f);
    switch (easing)
    {
    case motion::Easing::easeInOutCubic:
        return x < 0.5f ? 4.0f * x * x * x : 1.0f - (std::pow((-2.0f * x) + 2.0f, 3.0f) / 2.0f);
    case motion::Easing::easeOutCubic:
        break;
    }
    return 1.0f - std::pow(1.0f - x, 3.0f);
}

void TransitionClock::start(double nowMs, const MotionSpec& spec) noexcept
{
    startedMs = nowMs;
    running = spec;
}

float TransitionClock::progress(double nowMs) const noexcept
{
    if (running.durationMs <= 0)
        return 1.0f;
    const auto t = static_cast<float>((nowMs - startedMs) / running.durationMs);
    return ease(running.easing, t);
}

bool TransitionClock::finished(double nowMs) const noexcept
{
    return running.durationMs <= 0 || nowMs - startedMs >= running.durationMs;
}

void Spring::advance(double target, double seconds) noexcept
{
    // x(t) = target + (x0 + (v0 + ω·x0)·t)·e^(−ω·t) with x0 relative to the target and ω = 2π / response.
    const double omega = 2.0 * std::numbers::pi / (motion::springResponseMs / 1000.0);
    const double offset = position - target;
    const double decay = std::exp(-omega * seconds);
    const double linear = velocity + (omega * offset);
    position = target + ((offset + (linear * seconds)) * decay);
    velocity = (linear - (omega * (offset + (linear * seconds)))) * decay;
}

bool Spring::settled(double target, double tolerance) const noexcept
{
    return std::abs(position - target) <= tolerance && std::abs(velocity) <= tolerance;
}

bool reduceMotion(ReduceMotionSetting setting, bool systemPrefersReduced) noexcept
{
    switch (setting)
    {
    case ReduceMotionSetting::on:
        return true;
    case ReduceMotionSetting::off:
        return false;
    case ReduceMotionSetting::matchSystem:
        break;
    }
    return systemPrefersReduced;
}

#if defined(__APPLE__)
bool macPrefersReducedMotion(); // Motion_mac.mm
#endif

bool systemPrefersReducedMotion()
{
#if defined(__APPLE__)
    return macPrefersReducedMotion();
#elif defined(_WIN32)
    BOOL animations = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) == 0)
        return false;
    return animations == FALSE;
#elif defined(__linux__)
    if (const auto kde = kdePrefersReducedMotion())
        return *kde;
    return gnomePrefersReducedMotion().value_or(false);
#else
    return false;
#endif
}
} // namespace sideman::ui
