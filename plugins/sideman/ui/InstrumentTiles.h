#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sideman::ui
{
// The instrument tiles (UX_SPEC §4, §6.6, task P6.5): one row of tiles, each a 20 px icon and a short label in caption
// strong on a 32 px surface-2 tile with a hairline (28 px in short windows), sharing the row's width and at least 76 px
// wide; the selected tile has the accent fill. Hover brightens a tile in 120 ms. Click selects; the arrow keys move the
// focus along the row, Home and End to its ends, and Enter or Space selects the focused tile. Screen readers see the
// radio group "Instrument". In narrow windows the editor scrolls the row (its ideal width) with fading edges.
class InstrumentTiles final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    struct Instrument
    {
        juce::String label; // the tile's short label
        juce::String name;  // the full name, the tooltip's title
        std::string icon;   // tokens::icons
    };

    static constexpr float tileHeight = 32.0f;
    static constexpr float shortTileHeight = static_cast<float>(tokens::layout::hitTarget);
    static constexpr float minimumTileWidth = 76.0f;

    using Clock = std::function<double()>; // milliseconds

    explicit InstrumentTiles(
        const std::vector<Instrument>& instruments,
        Clock clock = [] { return juce::Time::getMillisecondCounterHiRes(); });
    ~InstrumentTiles() override;

    InstrumentTiles(const InstrumentTiles&) = delete;
    InstrumentTiles& operator=(const InstrumentTiles&) = delete;
    InstrumentTiles(InstrumentTiles&&) = delete;
    InstrumentTiles& operator=(InstrumentTiles&&) = delete;

    // Selects a tile (-1 for none); sendNotification calls the selection handler.
    void setSelected(int index, juce::NotificationType notification);

    [[nodiscard]] int selected() const noexcept { return chosen; }

    [[nodiscard]] int focused() const noexcept { return focusIndex; }

    [[nodiscard]] int tiles() const noexcept { return static_cast<int>(parts.size()); }

    // Called when the user selects a tile.
    void onSelect(std::function<void(int index)> handler) { selectedHandler = std::move(handler); }

    // Short windows (UX_SPEC §3.4): 28 px tiles.
    void setShort(bool isShort);

    // The width the row needs at the tiles' minimum width, and its height, with the focus ring's margin.
    [[nodiscard]] int idealWidth() const noexcept;
    [[nodiscard]] int idealHeight() const noexcept;

    [[nodiscard]] juce::Component* tile(int index) const;
    [[nodiscard]] float hoverAmount(int index) const;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void focusGained(FocusChangeType cause) override;
    void focusLost(FocusChangeType cause) override;

private:
    class Tile;

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void select(int index);

    Clock now;
    std::vector<std::unique_ptr<Tile>> parts;
    int chosen = -1;
    int focusIndex = 0;
    bool shortTiles = false;
    juce::VBlankAttachment frames;
    std::function<void(int)> selectedHandler;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
