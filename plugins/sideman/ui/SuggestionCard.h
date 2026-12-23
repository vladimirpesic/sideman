#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace sideman::ui
{
// A suggestion card of the carousel (UX_SPEC §4, §6.6, task P6.5): a title in body strong and its description in
// secondary caption text, each on one line with an ellipsis, on a 48 px surface-2 card with a hairline (in short
// windows 32 px, the title and description side by side, the title at most half the width). Hover brightens it in
// 120 ms; the card whose description is in the editor has an accent outline; new content cross-fades in over 200 ms
// (80 ms with Reduce motion & effects); while suggestions load it is a skeleton. Click, Space or Enter loads it.
class SuggestionCard final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    static constexpr float cardHeight = 48.0f;
    static constexpr float shortCardHeight = 32.0f;

    using Clock = std::function<double()>; // milliseconds

    explicit SuggestionCard(Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~SuggestionCard() override;

    SuggestionCard(const SuggestionCard&) = delete;
    SuggestionCard& operator=(const SuggestionCard&) = delete;
    SuggestionCard(SuggestionCard&&) = delete;
    SuggestionCard& operator=(SuggestionCard&&) = delete;

    // Shows a suggestion; a different one than before cross-fades in. It also ends the skeleton.
    void setSuggestion(const juce::String& title, const juce::String& description);
    void setLoading();
    // Its description is the one in the editor.
    void setLoaded(bool loaded);
    void setShort(bool isShort);

    [[nodiscard]] bool isLoading() const noexcept { return loading; }

    [[nodiscard]] bool isLoaded() const noexcept { return loaded; }

    [[nodiscard]] const juce::String& title() const noexcept { return heading; }

    [[nodiscard]] const juce::String& description() const noexcept { return text; }

    // Called when the user loads it.
    void onLoad(std::function<void()> handler) { loadRequested = std::move(handler); }

    // How far new content has faded in (0 … 1), and how strongly the hover is drawn.
    [[nodiscard]] float contentOpacity() const;
    [[nodiscard]] float hoverAmount() const;

    [[nodiscard]] static int idealHeight(bool isShort) noexcept;
    [[nodiscard]] juce::Rectangle<float> titleArea() const;
    [[nodiscard]] juce::Rectangle<float> descriptionArea() const;

    void paint(juce::Graphics& g) override;
    void mouseEnter(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    [[nodiscard]] juce::Rectangle<float> cardBounds() const;
    void setHovered(bool hovered);
    void load();

    Clock now;
    juce::String heading;
    juce::String text;
    bool loading = true;
    bool loaded = false;
    bool shortCard = false;
    bool hovered = false;
    TransitionClock hover;
    TransitionClock swap;
    juce::VBlankAttachment frames;
    std::function<void()> loadRequested;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
