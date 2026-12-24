#pragma once

#include "ui/ProgressRing.h"
#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// The ♪ chip of a take card (UX_SPEC §4, §5.7; design/reference/59, 64–67): a small circle with the note icon. Writing
// shows a small ring; ready is filled dark; showing (while the notes preview is shown) is inverted; failed uses the
// warning colour; not written is hollow. A click and a drag (the take's MIDI drag) are reported separately.
class NotesChip final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    enum class State
    {
        notWritten,
        writing,
        ready,
        showing,
        failed,
    };

    static constexpr int chipWidth = 22;
    static constexpr int chipHeight = 22;

    NotesChip();

    void setState(State state);

    [[nodiscard]] State state() const noexcept { return current; }

    void setOnClick(std::function<void()> handler) { clicked = std::move(handler); }

    void setOnDragStart(std::function<void()> handler) { dragStarted = std::move(handler); }

    void setTooltip(const juce::String& tooltip) override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    State current = State::notWritten;
    ProgressRing ring{ProgressRing::smallDiameter};
    std::function<void()> clicked;
    std::function<void()> dragStarted;
    bool dragging = false;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
