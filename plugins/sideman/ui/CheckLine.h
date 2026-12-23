#pragma once

#include "ui/Buttons.h"
#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace sideman::ui
{
// A hint of the description check (POST /v1/prompts/check), as the check line shows it.
struct CheckHint
{
    juce::String id; // the copy id, "hint.g1" …; dismissal is per rule and description
    bool warning = false;
    juce::String message;
    juce::StringArray fixLabels; // the fix buttons, at most two
};

// The description check line (UX_SPEC §4, §7.4, task P6.5): under the editor, one reserved line for up to two hints,
// each with its icon (amber warning or neutral tip), its text (truncated, the full text in its tooltip), its fix
// buttons and ×. New hints cross-fade in (200 ms, an 80 ms fade with Reduce motion & effects); new warnings are
// announced to screen readers once.
class CheckLine final : public juce::Component
{
public:
    static constexpr int shownHints = 2;
    static constexpr int lineHeight = tokens::layout::hitTarget;

    using Clock = std::function<double()>; // milliseconds

    explicit CheckLine(Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~CheckLine() override;

    CheckLine(const CheckLine&) = delete;
    CheckLine& operator=(const CheckLine&) = delete;
    CheckLine(CheckLine&&) = delete;
    CheckLine& operator=(CheckLine&&) = delete;

    // The hints as the check orders them (warnings first); the first two are shown.
    void setHints(std::vector<CheckHint> hints);

    [[nodiscard]] int visibleHints() const noexcept { return static_cast<int>(rows.size()); }

    // How far the shown hints have faded in (0…1).
    [[nodiscard]] float opacity() const;

    // A fix button was pressed: the hint's index among the shown ones, and the fix's.
    void onFix(std::function<void(int hint, int fix)> handler) { fixPressed = std::move(handler); }

    // × was pressed on a shown hint.
    void onDismiss(std::function<void(int hint)> handler) { dismissPressed = std::move(handler); }

    // The parts of a shown hint, for layout checks and keyboard order.
    [[nodiscard]] juce::Component* row(int hint) const;
    [[nodiscard]] SidemanButton* fixButton(int hint, int fix) const;
    [[nodiscard]] SidemanButton* dismissButton(int hint) const;

    void resized() override;

private:
    class Row;

    void updateOpacity();

    Clock now;
    std::vector<std::unique_ptr<Row>> rows;
    juce::StringArray announced; // warnings already announced, by id and message
    TransitionClock fadeIn;
    juce::VBlankAttachment frames;
    std::function<void(int, int)> fixPressed;
    std::function<void(int)> dismissPressed;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
