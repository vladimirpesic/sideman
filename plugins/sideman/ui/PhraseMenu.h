#pragma once

#include "ui/SidemanLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace sideman::ui
{
// A dimension menu (UX_SPEC §7.2): a search field ("Search ideas") over the instrument's phrases. Phrases already in
// the description carry a tick; a phrase that needs explaining shows its one-line tooltip. Typing filters, the arrow
// keys move, Enter or a click chooses, Esc closes.
class PhraseMenu final : public juce::Component
{
public:
    struct Item
    {
        juce::String phrase;
        juce::String tooltip;
        bool ticked = false;
    };

    static constexpr int width = 260;
    static constexpr int rowHeight = 28;

    PhraseMenu(const juce::String& title, std::vector<Item> items, std::function<void(const juce::String&)> chosen);
    ~PhraseMenu() override;

    PhraseMenu(const PhraseMenu&) = delete;
    PhraseMenu& operator=(const PhraseMenu&) = delete;
    PhraseMenu(PhraseMenu&&) = delete;
    PhraseMenu& operator=(PhraseMenu&&) = delete;

    // The phrases the search leaves, in order.
    [[nodiscard]] juce::StringArray shown() const;

    [[nodiscard]] int highlighted() const noexcept { return current; }

    void setSearch(const juce::String& text);
    // Chooses the shown phrase at `row` (ignored outside the list) and closes the menu.
    void choose(int row);
    // Moves the highlight by `step` rows, within the list.
    void move(int step);

    // Moves the keyboard focus into the search field, once the menu is on screen.
    void focusSearch();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class SearchField;
    class List;

    void filter();
    void close();

    juce::String heading;
    std::vector<Item> all;
    std::vector<int> visible; // indexes into `all`
    int current = 0;
    std::function<void(const juce::String&)> onChosen;
    std::unique_ptr<SearchField> search;
    std::unique_ptr<List> list;
    juce::SharedResourcePointer<SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman::ui
