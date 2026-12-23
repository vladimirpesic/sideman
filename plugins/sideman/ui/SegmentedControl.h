#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace sideman::ui
{
// A segmented control (UX_SPEC §4, task P6.5): two or three segments in a surface-2 track; the selection is a pill that
// slides to the chosen segment in 200 ms (state change; with Reduce motion & effects it appears there in an 80 ms
// fade). Click chooses; Left/Right and Home/End move the selection; a segment's label brightens on hover in 120 ms.
// Screen readers see a group of radio buttons.
class SegmentedControl final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    enum class Size
    {
        regular, // 26 px segments: Quality, Takes, With song / Alone
        small,   // 22 px segments: the More options choices
    };

    using Clock = std::function<double()>; // milliseconds

    SegmentedControl(
        const juce::String& name, const juce::StringArray& labels, Size size = Size::regular,
        Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~SegmentedControl() override;

    SegmentedControl(const SegmentedControl&) = delete;
    SegmentedControl& operator=(const SegmentedControl&) = delete;
    SegmentedControl(SegmentedControl&&) = delete;
    SegmentedControl& operator=(SegmentedControl&&) = delete;

    // Selects a segment (ignored outside 0…segments() - 1); sendNotification calls the change handler.
    void setSelected(int index, juce::NotificationType notification);

    [[nodiscard]] int selected() const noexcept { return chosen; }

    [[nodiscard]] int segments() const noexcept { return static_cast<int>(parts.size()); }

    // Called when the user chooses another segment.
    void onChange(std::function<void(int index)> handler) { changed = std::move(handler); }

    // The control's tooltip, also its accessible description.
    void setTooltip(const juce::String& tooltip) override;
    // A segment's own tooltip (and accessible description); a segment without one shows the control's.
    void setSegmentTooltip(int index, const juce::String& tooltip);

    // The size the labels need, with the focus ring's margin.
    [[nodiscard]] int idealWidth() const;
    [[nodiscard]] int idealHeight() const noexcept;

    [[nodiscard]] juce::Rectangle<float> segmentBounds(int index) const;
    // Where the selection pill is drawn now, and how opaque (below 1 only while it fades in with reduced motion).
    [[nodiscard]] juce::Rectangle<float> pillBounds() const;
    [[nodiscard]] float pillOpacity() const;
    // How bright a segment's label is drawn now (0 secondary … 1 primary text).
    [[nodiscard]] float labelBrightness(int index) const;

    [[nodiscard]] juce::Component* segment(int index) const;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;
    void enablementChanged() override;

private:
    class Segment;

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void choose(int index);
    [[nodiscard]] juce::Rectangle<float> trackBounds() const;
    [[nodiscard]] bool animating() const;

    Size size;
    Clock now;
    std::vector<std::unique_ptr<Segment>> parts;
    std::vector<juce::String> segmentTips; // the segments' own tooltips, empty for the control's
    int chosen = 0;
    juce::Rectangle<float> pillFrom;
    TransitionClock slide;
    juce::VBlankAttachment frames;
    std::function<void(int)> changed;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
