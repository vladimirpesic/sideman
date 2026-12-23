#pragma once

#include "ui/DesignTokens.h"

namespace sideman::ui
{
// The transitions of UX_SPEC §12, each with its duration and easing from design/tokens.json.
enum class Transition
{
    hoverPress,  // hover, press
    chipMorph,   // chip on/off, tile selection, drag-over glow
    tooltip,     // appear and hide, after the delay
    popover,     // popovers and menus
    balanceDot,  // a dot filling
    stateChange, // controls ↔ progress, chips filled, cross-fades, hints
    toast,       // in and out
    panelEnter,  // slide-over, tray reveal, welcome card collapse
    panelMove,   // coach mark move, "Placed ✓" flight
    listReveal,  // new take cards, menu items
    cardLift,    // a card picked up for dragging
    dragRelease, // drag release, tray reorder
};

struct MotionSpec
{
    int durationMs = 0;
    tokens::motion::Easing easing = tokens::motion::Easing::easeOutCubic;
    bool fade = false;       // the transition fades (always, or instead of moving when motion is reduced)
    float startScale = 1.0f; // a scale-in starts here
    float slide = 0.0f;      // pixels slid while appearing
    int staggerMs = 0;       // between items of a list
    bool spring = false;     // a critically damped spring instead of a fixed duration
    bool lift = false;       // the card rises to elevation 2
};

// The spec of `transition`, or its reduced form when Reduce motion & effects is on (UX_SPEC §12).
MotionSpec motionFor(Transition transition, bool reduced) noexcept;

// An easing curve at `t` in 0…1.
float ease(tokens::motion::Easing easing, float t) noexcept;

// The progress of one transition on a clock in milliseconds (the editor's vertical blank; tests step it).
class TransitionClock
{
public:
    void start(double nowMs, const MotionSpec& spec) noexcept;
    // 0…1, eased; 1 once finished or for a duration of 0.
    [[nodiscard]] float progress(double nowMs) const noexcept;
    [[nodiscard]] bool finished(double nowMs) const noexcept;

private:
    double startedMs = 0.0;
    MotionSpec running;
};

// A critically damped spring (drag release, tray reorder): it reaches its target without overshoot, with the response
// time of the tokens.
struct Spring
{
    double position = 0.0;
    double velocity = 0.0;

    void advance(double target, double seconds) noexcept;
    [[nodiscard]] bool settled(double target, double tolerance = 0.5) const noexcept;
};

// Settings → Appearance → Reduce motion & effects (UX_SPEC §11–§12): follows the system by default.
enum class ReduceMotionSetting
{
    matchSystem,
    on,
    off,
};

bool reduceMotion(ReduceMotionSetting setting, bool systemPrefersReducedMotion) noexcept;
// The operating system's own reduce-motion preference (macOS Accessibility, Windows animation effects, GNOME and KDE
// animation settings on Linux); false when the system does not say. Message thread; may take a few milliseconds.
bool systemPrefersReducedMotion();
} // namespace sideman::ui
