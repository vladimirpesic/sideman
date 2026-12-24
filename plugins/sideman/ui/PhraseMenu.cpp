#include "ui/PhraseMenu.h"

#include "ui/Strings.h"
#include "ui/Theme.h"

#include <algorithm>
#include <utility>

namespace sideman::ui
{
namespace
{
constexpr int padding = 8;
constexpr int searchHeight = 28;
constexpr int titleHeight = 22;
constexpr float tickPixels = 14.0f;

juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}
} // namespace

// The search field: the arrow keys and Enter go to the list, Esc closes the menu.
class PhraseMenu::SearchField final : public juce::TextEditor
{
public:
    explicit SearchField(PhraseMenu& owner)
        : menu(owner)
    {
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::downKey)
        {
            menu.move(1);
            return true;
        }
        if (key == juce::KeyPress::upKey)
        {
            menu.move(-1);
            return true;
        }
        if (key == juce::KeyPress::returnKey)
        {
            menu.choose(menu.current);
            return true;
        }
        if (key == juce::KeyPress::escapeKey)
        {
            menu.close();
            return true;
        }
        return juce::TextEditor::keyPressed(key);
    }

private:
    PhraseMenu& menu;
};

// The phrases, one per row; a row's tooltip explains its phrase.
class PhraseMenu::List final
    : public juce::Component
    , public juce::TooltipClient
{
public:
    explicit List(PhraseMenu& owner)
        : menu(owner)
    {
    }

    juce::String getTooltip() override
    {
        const int row = rowAt(getMouseXYRelative().y);
        if (row < 0)
            return {};
        const auto& item = menu.all[static_cast<std::size_t>(menu.visible[static_cast<std::size_t>(row)])];
        return item.tooltip.isNotEmpty() ? item.phrase + "\n" + item.tooltip : juce::String();
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = lookOf(*this, &menu.fallbackLook.get());
        const auto& palette = look.palette();
        g.setFont(juce::Font(look.typography().font(tokens::type::body)));
        for (std::size_t row = 0; row < menu.visible.size(); ++row)
        {
            const auto& item = menu.all[static_cast<std::size_t>(menu.visible[row])];
            const auto bounds = juce::Rectangle<int>(0, static_cast<int>(row) * rowHeight, getWidth(), rowHeight);
            if (std::cmp_equal(row, menu.current))
            {
                g.setColour(palette.surface2);
                g.fillRoundedRectangle(bounds.toFloat(), tokens::radius::small);
            }
            auto text = bounds.reduced(padding, 0);
            const auto tickArea = text.removeFromLeft(static_cast<int>(tickPixels) + padding);
            if (item.ticked)
            {
                if (auto tick = icon(tokens::icons::check, palette.accentText))
                    tick->drawWithin(g,
                                     tickArea.toFloat()
                                         .withSizeKeepingCentre(tickPixels, tickPixels)
                                         .withX(static_cast<float>(tickArea.getX())),
                                     juce::RectanglePlacement::centred, 1.0f);
            }
            g.setColour(palette.textPrimary);
            g.drawText(item.phrase, text, juce::Justification::centredLeft, true);
        }
    }

    void mouseMove(const juce::MouseEvent& event) override
    {
        if (const int row = rowAt(event.y); row >= 0 && row != menu.current)
        {
            menu.current = row;
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (event.mouseWasClicked())
            menu.choose(rowAt(event.y));
    }

private:
    [[nodiscard]] int rowAt(int y) const
    {
        const int row = y / rowHeight;
        return y >= 0 && std::cmp_less(row, menu.visible.size()) ? row : -1;
    }

    PhraseMenu& menu;
};

PhraseMenu::PhraseMenu(const juce::String& title, std::vector<Item> items,
                       std::function<void(const juce::String&)> chosen)
    : heading(title)
    , all(std::move(items))
    , onChosen(std::move(chosen))
    , search(std::make_unique<SearchField>(*this))
    , list(std::make_unique<List>(*this))
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    search->setTextToShowWhenEmpty(utf8(strings::guide::search), palette.textSecondary);
    search->setTooltip(utf8(strings::guide::search));
    search->setTitle(utf8(strings::guide::search));
    search->setFont(juce::Font(look.typography().font(tokens::type::body)));
    search->setColour(juce::TextEditor::backgroundColourId, palette.surface2);
    search->setColour(juce::TextEditor::textColourId, palette.textPrimary);
    search->setColour(juce::TextEditor::outlineColourId, palette.hairline);
    search->setColour(juce::TextEditor::focusedOutlineColourId, palette.accent);
    search->setColour(juce::CaretComponent::caretColourId, palette.accent);
    search->setIndents(padding, (searchHeight - 18) / 2);
    search->onTextChange = [this]
    {
        filter();
    };
    addAndMakeVisible(*search);
    addAndMakeVisible(*list);
    setTitle(title);
    filter();
    const int rows = std::max(1, static_cast<int>(all.size()));
    setSize(width, padding + titleHeight + searchHeight + padding + (rows * rowHeight) + padding);
}

PhraseMenu::~PhraseMenu() = default;

juce::StringArray PhraseMenu::shown() const
{
    juce::StringArray phrases;
    for (const int index : visible)
        phrases.add(all[static_cast<std::size_t>(index)].phrase);
    return phrases;
}

void PhraseMenu::setSearch(const juce::String& text)
{
    search->setText(text, false);
    filter();
}

void PhraseMenu::filter()
{
    const auto query = search->getText().trim();
    visible.clear();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (query.isEmpty() || all[i].phrase.containsIgnoreCase(query))
            visible.push_back(static_cast<int>(i));
    }
    current = 0;
    list->repaint();
}

void PhraseMenu::move(int step)
{
    if (visible.empty())
        return;
    current = std::clamp(current + step, 0, static_cast<int>(visible.size()) - 1);
    list->repaint();
}

void PhraseMenu::choose(int row)
{
    if (row < 0 || std::cmp_greater_equal(row, visible.size()))
        return;
    const auto phrase = all[static_cast<std::size_t>(visible[static_cast<std::size_t>(row)])].phrase;
    auto chosen = onChosen;
    close();
    if (chosen)
        chosen(phrase);
}

void PhraseMenu::close()
{
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
}

void PhraseMenu::paint(juce::Graphics& g)
{
    const auto& look = lookOf(*this, &fallbackLook.get());
    g.setColour(look.palette().textSecondary);
    g.setFont(juce::Font(look.typography().font(tokens::type::captionStrong)));
    g.drawText(heading, getLocalBounds().reduced(padding).withHeight(titleHeight), juce::Justification::centredLeft);
}

void PhraseMenu::resized()
{
    auto area = getLocalBounds().reduced(padding);
    area.removeFromTop(titleHeight);
    search->setBounds(area.removeFromTop(searchHeight));
    area.removeFromTop(padding);
    list->setBounds(area);
}

void PhraseMenu::focusSearch()
{
    if (isShowing())
        search->grabKeyboardFocus();
}
} // namespace sideman::ui
