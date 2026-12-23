#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <string>
#include <string_view>

namespace sideman::ui
{
// A song chip (UX_SPEC §4, §6.5, task P6.5): tempo, time signature, key or style under the song's waveform. An
// optional icon, the value in tabular figures and, when the value needs a word of warning, an amber warning icon, on a
// 26 px surface-2 pill with a hairline; at most 260 px wide, the value truncated. While Sideman is still listening it
// is a skeleton (72 px, or 132 px for the style) with a shimmer that crosses it every 1.2 s (a still tint with Reduce
// motion & effects). Only the key and style chips are interactive: they brighten on hover in 120 ms and open with a
// click, Space or Enter; the others are focusable so their tooltips can be read.
class SongChip final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    enum class Skeleton
    {
        regular, // tempo, time signature, key
        wide,    // style
    };

    static constexpr float pillHeight = 26.0f;
    static constexpr float maximumWidth = 260.0f;

    using Clock = std::function<double()>; // milliseconds

    explicit SongChip(Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~SongChip() override;

    SongChip(const SongChip&) = delete;
    SongChip& operator=(const SongChip&) = delete;
    SongChip(SongChip&&) = delete;
    SongChip& operator=(SongChip&&) = delete;

    // Shows a value (it also ends the skeleton), with an icon from the tokens or none.
    void setValue(const juce::String& value, std::string_view symbol = {});
    void setLoading(Skeleton width);
    void setWarning(bool shouldWarn);
    void setInteractive(bool shouldBeInteractive);

    [[nodiscard]] bool isLoading() const noexcept { return loading; }

    [[nodiscard]] bool hasWarning() const noexcept { return warning; }

    [[nodiscard]] bool isInteractive() const noexcept { return interactive; }

    [[nodiscard]] const juce::String& value() const noexcept { return text; }

    // Called when an interactive chip is clicked or activated with the keyboard.
    void onOpen(std::function<void()> handler) { opened = std::move(handler); }

    // The tooltip, also the accessible description.
    void setTooltip(const juce::String& tooltip) override;

    // The size the chip needs, with the focus ring's margin.
    [[nodiscard]] int idealWidth() const;
    [[nodiscard]] static int idealHeight() noexcept;

    // Where the shimmer's highlight is across the skeleton now (0 … 1), or -1 when it stands still.
    [[nodiscard]] float shimmerPosition() const;
    [[nodiscard]] float hoverAmount() const;

    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void setHovered(bool hovered);
    void open();

    Clock now;
    juce::String text;
    std::string iconName;
    Skeleton skeleton = Skeleton::regular;
    bool loading = true;
    bool warning = false;
    bool interactive = false;
    bool hovered = false;
    TransitionClock hover;
    juce::VBlankAttachment frames;
    std::function<void()> opened;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
