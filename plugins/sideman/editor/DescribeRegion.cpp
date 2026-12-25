#include "editor/Regions.h"

#include "StartingPoints.h"
#include "common/Json.h"
#include "editor/DescriptionText.h"
#include "ui/DescriptionChip.h"
#include "ui/PhraseMenu.h"
#include "ui/Popovers.h"
#include "ui/Strings.h"
#include "ui/Theme.h"
#include "ui/TooltipText.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <optional>
#include <ranges>
#include <utility>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

juce::String utf8(const std::string& text)
{
    return juce::String::fromUTF8(text.c_str(), static_cast<int>(text.size()));
}

constexpr int gap = 8;
constexpr int maxSuggestions = 24;
constexpr int maxCards = ui::tokens::layout::suggestionCardsWide;
constexpr int setStep = 3;       // ↻ starts the set three suggestions further on
constexpr int counterFrom = 300; // the counter shows from 300 characters (UX_SPEC §5.4)
constexpr int maxCharacters = 400;
constexpr double typingStepMs = 800.0; // a pause this long ends one undo step of typing
constexpr std::size_t maxUndoSteps = 100;
constexpr int boxPadding = 8;
constexpr int chipGap = 6;
constexpr int stripHeight = 24;
constexpr int menuGap = 12;
constexpr float markThickness = 1.5f;
constexpr const char* polishFailedId = "err.polishFailed"; // the check line's hint when Polish failed
constexpr float waveLength = 4.0f;                         // a warning's wavy underline: one rise and fall every 4 px
constexpr float waveHeight = 1.5f;

constexpr std::array<const char*, 4> dimensionNames{"sound", "playing", "feel", "style"};
constexpr std::array<const char*, 4> menuLabels{strings::guide::addSound, strings::guide::addPlaying,
                                                strings::guide::addFeel, strings::guide::addStyle};
constexpr std::array<const strings::Tooltip*, 4> menuTips{&strings::tips::addSound, &strings::tips::addPlaying,
                                                          &strings::tips::addFeel, &strings::tips::addStyle};

int dimensionIndex(std::string_view name)
{
    for (std::size_t i = 0; i < dimensionNames.size(); ++i)
    {
        if (name == dimensionNames.at(i))
            return static_cast<int>(i);
    }
    return -1;
}

std::vector<ui::InstrumentTiles::Instrument> tileList()
{
    std::vector<ui::InstrumentTiles::Instrument> list;
    list.reserve(strings::instruments.size());
    for (const auto& name : strings::instruments)
        list.push_back({utf8(name.tile), utf8(name.full), std::string(iconFor(name.track))});
    return list;
}

// The suggestions the engine last gave for each instrument in this process, for when it is not ready (UX_SPEC §5.4).
std::map<std::string, std::string, std::less<>>& lastAnswers()
{
    static std::map<std::string, std::string, std::less<>> answers;
    return answers;
}

int tileIndex(const std::string& track)
{
    for (std::size_t i = 0; i < std::size(strings::instruments); ++i)
    {
        if (track == strings::instruments[i].track)
            return static_cast<int>(i);
    }
    return -1;
}

std::string signatureText(const TimeSignature& signature)
{
    return std::to_string(signature.numerator) + "/" + std::to_string(signature.denominator);
}

std::vector<std::string> stringsOf(const json::Value& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        if (auto text = list.at(i).asString())
            result.push_back(std::move(*text));
    }
    return result;
}

void closeCallOut(juce::Component& content)
{
    if (auto* box = content.findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
}

// One variation in the Variations popover: its phrases, the changed ones in the accent colour.
class VariationRow final : public juce::Button
{
public:
    VariationRow(std::vector<description::VariationPhrase> list, std::function<void()> choose)
        : juce::Button(utf8(strings::describe::variationsTitle))
        , phrases(std::move(list))
    {
        juce::StringArray parts;
        for (const auto& entry : phrases)
            parts.add(entry.phrase);
        setTitle(parts.joinIntoString(", "));
        setTooltip(utf8(strings::tips::variations.title) + "\n" + getTitle());
        onClick = std::move(choose);
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        // A bordered box, brighter under the pointer, with the focus ring in the accent colour.
        const auto box = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(highlighted || down ? palette.surface2.brighter(0.08f) : palette.surface2);
        g.fillRoundedRectangle(box, ui::tokens::radius::small);
        g.setColour(hasKeyboardFocus(false) ? palette.accent : palette.hairline);
        g.drawRoundedRectangle(box, ui::tokens::radius::small, hasKeyboardFocus(false) ? 2.0f : 1.0f);
        juce::AttributedString rich;
        const juce::Font body(look.typography().font(ui::tokens::type::body));
        const juce::Font strong(look.typography().font(ui::tokens::type::bodyStrong));
        for (std::size_t i = 0; i < phrases.size(); ++i)
        {
            if (i > 0)
                rich.append(", ", body, palette.textPrimary);
            rich.append(phrases[i].phrase, phrases[i].changed ? strong : body,
                        phrases[i].changed ? palette.accentText : palette.textPrimary);
        }
        rich.setWordWrap(juce::AttributedString::byWord);
        rich.draw(g, getLocalBounds().reduced(12, 8).toFloat());
    }

private:
    std::vector<description::VariationPhrase> phrases;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The Variations popover (UX_SPEC §6.7): three variations, or why there are none.
class VariationsPopover final : public juce::Component
{
public:
    static constexpr int width = 380;
    static constexpr int rowHeight = 48;
    static constexpr int rowGap = 8;
    static constexpr int padding = 12;
    static constexpr int titleHeight = 22;

    using Choose = std::function<void(const std::vector<description::VariationPhrase>&)>;

    VariationsPopover(const std::vector<std::vector<description::VariationPhrase>>& list, const Choose& choose)
    {
        for (const auto& variation : list)
        {
            auto& row = *rows.emplace_back(std::make_unique<VariationRow>(variation,
                                                                          [this, variation, choose]
                                                                          {
                                                                              closeCallOut(*this);
                                                                              choose(variation);
                                                                          }));
            addAndMakeVisible(row);
        }
        setTitle(utf8(strings::describe::variationsTitle));
        const int body = rows.empty() ? rowHeight : static_cast<int>(rows.size()) * (rowHeight + rowGap);
        setSize(width, padding + titleHeight + body + padding);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        auto area = getLocalBounds().reduced(padding);
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(utf8(strings::describe::variationsTitle), area.removeFromTop(titleHeight),
                   juce::Justification::centredLeft);
        if (rows.empty())
        {
            g.setColour(look.palette().textPrimary);
            g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
            g.drawFittedText(utf8(strings::describe::variationsNeedChips), area, juce::Justification::centredLeft, 2);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(padding);
        area.removeFromTop(titleHeight);
        for (auto& row : rows)
        {
            row->setBounds(area.removeFromTop(rowHeight));
            area.removeFromTop(rowGap);
        }
    }

private:
    std::vector<std::unique_ptr<VariationRow>> rows;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace

std::string_view iconFor(std::string_view track)
{
    namespace icons = ui::tokens::icons;
    if (track == "drums")
        return icons::drums;
    if (track == "bass")
        return icons::bass;
    if (track == "guitar")
        return icons::guitar;
    if (track == "keyboard")
        return icons::keys;
    if (track == "strings")
        return icons::strings;
    if (track == "synth")
        return icons::synth;
    if (track == "brass")
        return icons::brass;
    if (track == "woodwinds")
        return icons::woodwinds;
    if (track == "percussion")
        return icons::percussion;
    return icons::fx;
}

// The description's text: chip phrases and the text a shown hint is about are underlined; undo and redo are the
// region's (they also restore chips), and Ctrl/Cmd+Enter and Ctrl/Cmd+D reach the window's shortcuts.
class DescribeRegion::Field final : public juce::TextEditor
{
public:
    // An underline: solid under chip phrases, wavy under a warning's text, dotted under a tip's (the prototype's
    // marks).
    struct Mark
    {
        enum class Style
        {
            solid,
            wavy,
            dotted,
        };

        juce::Range<int> range;
        juce::Colour colour;
        Style style = Style::solid;
    };

    explicit Field(DescribeRegion& owner)
        : region(owner)
    {
    }

    void setMarks(std::vector<Mark> list)
    {
        marks = std::move(list);
        repaint();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        const auto command = juce::ModifierKeys::commandModifier;
        const auto shift = juce::ModifierKeys::shiftModifier;
        if (key == juce::KeyPress(juce::KeyPress::returnKey, command, 0) || key == juce::KeyPress('d', command, 0))
            return false; // Generate and Variations (UX_SPEC §10)
        if (key == juce::KeyPress('z', command, 0))
        {
            region.undo();
            return true;
        }
        if (key == juce::KeyPress('z', command | shift, 0) || key == juce::KeyPress('y', command, 0))
        {
            region.redo();
            return true;
        }
        return juce::TextEditor::keyPressed(key);
    }

    void focusGained(FocusChangeType cause) override
    {
        juce::TextEditor::focusGained(cause);
        region.repaint();
    }

    void focusLost(FocusChangeType cause) override
    {
        juce::TextEditor::focusLost(cause);
        region.repaint();
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        juce::TextEditor::paintOverChildren(g);
        g.reduceClipRegion(getLocalBounds());
        for (const auto& mark : marks)
        {
            g.setColour(mark.colour);
            for (const auto& line : getTextBounds(mark.range))
            {
                const auto left = static_cast<float>(line.getX());
                const auto right = static_cast<float>(line.getRight());
                const auto bottom = static_cast<float>(line.getBottom()) - markThickness;
                if (mark.style == Mark::Style::solid)
                {
                    g.fillRect(juce::Rectangle<float>(left, bottom, right - left, markThickness));
                    continue;
                }
                juce::Path path;
                if (mark.style == Mark::Style::wavy)
                {
                    // Half waves, up and down in turn.
                    constexpr float half = waveLength / 2.0f;
                    path.startNewSubPath(left, bottom);
                    const auto halves = static_cast<int>(std::ceil((right - left) / half));
                    for (int i = 0; i < halves; ++i)
                    {
                        const float from = left + (static_cast<float>(i) * half);
                        const float to = std::min(right, from + half);
                        path.quadraticTo((from + to) / 2.0f, bottom + ((i % 2) == 0 ? -waveHeight : waveHeight), to,
                                         bottom);
                    }
                    g.strokePath(path, juce::PathStrokeType(1.0f));
                    continue;
                }
                const auto count = static_cast<int>((right - left) / (2.0f * markThickness));
                for (int i = 0; i <= count; ++i)
                    g.fillRect(juce::Rectangle<float>(left + (static_cast<float>(i) * 2.0f * markThickness), bottom,
                                                      markThickness, markThickness));
            }
        }
    }

private:
    DescribeRegion& region;
    std::vector<Mark> marks;
};

// The chips under the text, in one row that scrolls sideways when they do not fit.
class DescribeRegion::ChipRow final : public juce::Viewport
{
public:
    struct Actions
    {
        std::function<void(std::size_t)> toggle;
        std::function<void(std::size_t)> remove;
        std::function<void(std::size_t)> alternatives;
    };

    explicit ChipRow(Actions handlers)
        : actions(std::move(handlers))
    {
        setViewedComponent(&content, false);
        setScrollBarsShown(false, false, false, true);
        setWantsKeyboardFocus(false); // the chips take the focus, one by one
        setTitle(utf8(strings::tips::editor.title));
    }

    ChipRow(const ChipRow&) = delete;
    ChipRow& operator=(const ChipRow&) = delete;
    ChipRow(ChipRow&&) = delete;
    ChipRow& operator=(ChipRow&&) = delete;

    ~ChipRow() override { setViewedComponent(nullptr, false); }

    void show(const std::vector<Session::Chip>& chips)
    {
        bool same = chips.size() == shown.size();
        for (std::size_t i = 0; same && i < chips.size(); ++i)
            same = utf8(chips[i].phrase) == shown[i]->phrase();
        if (!same)
        {
            shown.clear();
            for (std::size_t i = 0; i < chips.size(); ++i)
            {
                auto& chip = *shown.emplace_back(std::make_unique<ui::DescriptionChip>(utf8(chips[i].phrase)));
                // Afterwards: the actions change the chips, which rebuilds this row.
                chip.onToggle([this, i](bool /*on*/) { later(actions.toggle, i); });
                chip.onRemove([this, i] { later(actions.remove, i); });
                chip.onAlternatives([this, i] { later(actions.alternatives, i); });
                content.addAndMakeVisible(chip);
            }
        }
        for (std::size_t i = 0; i < chips.size(); ++i)
            shown[i]->setOn(chips[i].on);
        layout();
    }

    [[nodiscard]] ui::DescriptionChip* chip(std::size_t index) const
    {
        return index < shown.size() ? shown[index].get() : nullptr;
    }

    void resized() override
    {
        juce::Viewport::resized();
        layout();
    }

private:
    void later(const std::function<void(std::size_t)>& action, std::size_t index)
    {
        juce::MessageManager::callAsync(
            [safe = juce::Component::SafePointer<ChipRow>(this), action, index]
            {
                if (safe != nullptr && action)
                    action(index);
            });
    }

    void layout()
    {
        int x = 0;
        for (auto& chip : shown)
        {
            chip->setBounds(x, 0, chip->idealWidth(), ui::DescriptionChip::height);
            x += chip->getWidth() + chipGap;
        }
        content.setSize(std::max(x, getWidth()), ui::DescriptionChip::height);
    }

    Actions actions;
    juce::Component content;
    std::vector<std::unique_ptr<ui::DescriptionChip>> shown;
};

// The polished description as changes over the editor (UX_SPEC §6.7): removed words struck through, added words
// underlined in the accent colour.
class DescribeRegion::ChangesView final : public juce::Component
{
public:
    void show(const juce::String& before, const juce::String& after)
    {
        parts = description::changes(before, after);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        const juce::Font body(look.typography().font(ui::tokens::type::body));
        const auto removed = palette.textSecondary;
        const auto added = palette.accentText;
        juce::AttributedString text;
        text.setWordWrap(juce::AttributedString::byWord);
        using Kind = description::Change::Kind;
        const auto* earlier = static_cast<const description::Change*>(nullptr);
        for (const auto& part : parts)
        {
            auto colour = palette.textPrimary;
            if (part.kind == Kind::removed)
                colour = removed;
            else if (part.kind == Kind::added)
                colour = added;
            // A removed run and the added run that replaces it are kept apart by a space, unmarked.
            if (earlier != nullptr && earlier->kind != Kind::same && part.kind != Kind::same
                && earlier->kind != part.kind && !earlier->text.endsWithChar(' ') && !part.text.startsWithChar(' '))
                text.append(" ", body, palette.textPrimary);
            text.append(part.text, body, colour);
            earlier = &part;
        }
        const auto area = getLocalBounds().toFloat().reduced(inset);
        juce::TextLayout layout;
        layout.createLayout(text, area.getWidth());
        layout.draw(g, area);
        // A line through each removed run and under each added one, not under the spaces at either end.
        const auto& characters = text.getText();
        for (int l = 0; l < layout.getNumLines(); ++l)
        {
            const auto& line = layout.getLine(l);
            for (const auto* run : line.runs)
            {
                if (run->glyphs.isEmpty() || (run->colour != removed && run->colour != added))
                    continue;
                // A glyph for each character (plain text): the spaces at either end are left out; otherwise the whole
                // run is marked.
                const auto runText = characters.substring(run->stringRange.getStart(), run->stringRange.getEnd());
                const bool glyphPerCharacter = runText.length() == run->glyphs.size();
                const int leading = glyphPerCharacter ? runText.length() - runText.trimStart().length() : 0;
                const int trailing = glyphPerCharacter ? runText.length() - runText.trimEnd().length() : 0;
                if (leading + trailing >= run->glyphs.size())
                    continue;
                const auto& first = run->glyphs.getReference(leading);
                const auto& last = run->glyphs.getReference(run->glyphs.size() - 1 - trailing);
                const float left = area.getX() + line.lineOrigin.x + first.anchor.x;
                const float right = area.getX() + line.lineOrigin.x + last.anchor.x + last.width;
                const float baseline = area.getY() + line.lineOrigin.y;
                const float y = run->colour == removed ? baseline - (line.ascent * 0.32f) : baseline + 2.0f;
                g.setColour(run->colour);
                g.fillRect(juce::Rectangle<float>(left, y, right - left, 1.0f));
            }
        }
    }

private:
    static constexpr float inset = 4.0f; // as the editor's text sits in its box
    std::vector<description::Change> parts;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

DescribeRegion::DescribeRegion(Session& songSession, SidemanCore& sidemanCore)
    : session(songSession)
    , core(sidemanCore)
    , tiles(std::make_unique<ui::InstrumentTiles>(tileList()))
    , previous(ui::SidemanButton::Kind::icon, utf8(strings::tips::previousSuggestions.title),
               ui::tokens::icons::chevronLeft)
    , next(ui::SidemanButton::Kind::icon, utf8(strings::tips::nextSuggestions.title), ui::tokens::icons::chevronRight)
    , more(ui::SidemanButton::Kind::icon, utf8(strings::tips::moreSuggestions.title),
           ui::tokens::icons::moreSuggestions)
    , editor(std::make_unique<Field>(*this))
    , chipRow(
          std::make_unique<ChipRow>(ChipRow::Actions{.toggle = [this](std::size_t i) { toggleChip(i); },
                                                     .remove = [this](std::size_t i) { removeChip(i); },
                                                     .alternatives = [this](std::size_t i) { showAlternatives(i); }}))
    , variations(ui::SidemanButton::Kind::icon, utf8(strings::tips::variations.title), ui::tokens::icons::variations)
    , polishButton(ui::SidemanButton::Kind::secondary, utf8(strings::describe::polish), ui::tokens::icons::polish)
    , keepButton(ui::SidemanButton::Kind::secondary, utf8(strings::describe::polishKeep))
    , useButton(ui::SidemanButton::Kind::primary, utf8(strings::describe::polishUse))
    , changesView(std::make_unique<ChangesView>())
{
    tiles->setSelected(tileIndex(session.instrument()), juce::dontSendNotification);
    tiles->onSelect([this](int index)
                    { chooseInstrument(strings::instruments.at(static_cast<std::size_t>(index)).track); });
    carouselList.setTitle(utf8(strings::describe::suggestionsTitle));
    addAndMakeVisible(carouselList);
    chooseFirst.setText(utf8(strings::describe::chooseInstrument), juce::dontSendNotification);
    chooseFirst.setJustificationType(juce::Justification::centred);
    addChildComponent(chooseFirst);
    tilesView.setViewedComponent(tiles.get(), false);
    tilesView.setScrollBarsShown(false, false, false, true);
    tilesView.setWantsKeyboardFocus(false);
    addAndMakeVisible(tilesView);

    for (auto* button : {&previous, &next, &more})
    {
        button->setSmall(true);
        addAndMakeVisible(*button);
    }
    previous.setTooltip(ui::tooltipText(strings::tips::previousSuggestions));
    next.setTooltip(ui::tooltipText(strings::tips::nextSuggestions));
    more.setTooltip(ui::tooltipText(strings::tips::moreSuggestions));
    previous.onClick = [this]
    {
        turnPage(-1);
    };
    next.onClick = [this]
    {
        turnPage(1);
    };
    more.onClick = [this]
    {
        ++set;
        page = 0;
        showPage();
    };
    for (int i = 0; i < maxCards; ++i)
    {
        auto& card = *cards.emplace_back(std::make_unique<ui::SuggestionCard>());
        card.setTooltip(utf8(strings::describe::suggestionBody) + "\n" + utf8(strings::describe::suggestionTip));
        card.onLoad(
            [this, i]
            {
                const auto order = pageOrder();
                const auto at = (static_cast<std::size_t>(page) * static_cast<std::size_t>(cardsPerPage()))
                                + static_cast<std::size_t>(i);
                if (!order.empty())
                    loadSuggestion(static_cast<std::size_t>(order[at % order.size()]));
            });
        carouselList.addChildComponent(card);
    }

    editor->setMultiLine(true, true);
    editor->setTooltip(ui::tooltipText(strings::tips::editor));
    editor->setTitle(utf8(strings::tips::editor.title));
    editor->setReturnKeyStartsNewLine(false);
    editor->setInputRestrictions(maxCharacters);
    editor->setText(utf8(session.description()), false);
    written = session.description();
    editor->onTextChange = [this]
    {
        typed();
    };
    addAndMakeVisible(*editor);
    addAndMakeVisible(*chipRow);
    variations.setSmall(true);
    variations.setTooltip(ui::tooltipText(strings::tips::variations));
    variations.onClick = [this]
    {
        showVariations();
    };
    addAndMakeVisible(variations);
    for (auto* button : {&polishButton, &keepButton, &useButton})
    {
        button->setSmall(true);
        addChildComponent(*button);
    }
    keepButton.setTooltip(ui::tooltipText(strings::tips::polishKeep));
    useButton.setTooltip(ui::tooltipText(strings::tips::polishUse));
    polishButton.onClick = [this]
    {
        static_cast<void>(session.polish());
    };
    keepButton.onClick = [this]
    {
        session.clearPolish();
        requestCheck(); // the dots and the check line are the description's again
    };
    useButton.onClick = [this]
    {
        usePolish();
    };
    addChildComponent(*changesView);

    addAndMakeVisible(dots);
    dots.onEmptyDotClicked([this](int dimension) { openMenu(dimension); });
    for (std::size_t i = 0; i < menuButtons.size(); ++i)
    {
        auto& button = menuButtons.at(i);
        button = std::make_unique<ui::SidemanButton>(ui::SidemanButton::Kind::text, utf8(menuLabels.at(i)));
        button->setQuiet(true);
        button->setTooltip(ui::tooltipText(*menuTips.at(i)));
        button->onClick = [this, i]
        {
            openMenu(static_cast<int>(i));
        };
        button->setEnabled(false); // until the instrument's phrases arrive
        addAndMakeVisible(*button);
    }
    addAndMakeVisible(checkLine);
    checkLine.onFix([this](int hint, int fix) { applyFix(hint, fix); });
    checkLine.onDismiss([this](int hint) { dismiss(hint); });

    // The chips of this description, or, for a description loaded without them, those its check finds.
    if (!session.chips().empty())
        updateChips();
    else if (!session.description().empty())
        adoptFor = session.description();
    // A new Sideman: the instrument's top suggestion goes into the editor (UX_SPEC §5.4, §6.6).
    loadTop = session.description().empty() && session.takes().empty();
    showPage();
    updateInstrumentChoice();

    session.changes().addChangeListener(this);
    core.statusBroadcaster().addChangeListener(this);
    requestSuggestions();
    requestGuide();
    requestCheck();
    updatePolish(); // Polish's tooltip, or why it cannot be used yet
}

DescribeRegion::~DescribeRegion()
{
    tilesView.setViewedComponent(nullptr, false);
    stopTimer();
    session.changes().removeChangeListener(this);
    core.statusBroadcaster().removeChangeListener(this);
}

void DescribeRegion::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &core.statusBroadcaster())
    {
        // The engine became ready: what could not be asked before is asked now.
        if (core.engineStatus().state == SidemanCore::EngineState::ready)
        {
            requestSuggestions();
            requestGuide();
            requestCheck();
        }
        updatePolish();
        return;
    }
    // The description changed elsewhere (a take refined, a project restored): its chips come from its check. Compared
    // with what this region last wrote, not the editor's text, which may hold typing not yet passed on.
    if (session.description() != written)
    {
        written = session.description();
        editor->setText(utf8(written), false);
        session.setChips({});
        adoptFor = session.description();
        updateChips();
        requestCheck();
    }
    tiles->setSelected(tileIndex(session.instrument()), juce::dontSendNotification);
    revealTile();
    updateInstrumentChoice();
    requestSuggestions();
    requestGuide();
    updatePolish();
}

void DescribeRegion::updateInstrumentChoice()
{
    const bool none = session.instrument().empty();
    chooseFirst.setVisible(none);
    carouselList.setVisible(!none);
    for (auto* button : {&previous, &next, &more})
        button->setVisible(!none);
    editor->setEnabled(!none);
    if (none == choosing)
        return;
    // The ghost text: this sentence until an instrument is chosen; then the instrument's own, from its guide.
    choosing = none;
    if (none)
        variations.setEnabled(false);
    else
        updateChips(); // Variations as the description's chips allow
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    editor->setTextToShowWhenEmpty(none ? utf8(strings::describe::ghostNoInstrument) : juce::String(),
                                   look.palette().textSecondary);
    editor->repaint();
}

void DescribeRegion::revealTile()
{
    const auto* selected = tiles->tile(tileIndex(session.instrument()));
    if (selected == nullptr)
        return;
    const auto bounds = selected->getBounds();
    const auto view = tilesView.getViewPosition();
    const int width = tilesView.getViewWidth();
    if (bounds.getX() < view.x)
        tilesView.setViewPosition(bounds.getX(), 0);
    else if (bounds.getRight() > view.x + width)
        tilesView.setViewPosition(bounds.getRight() - width, 0);
    repaint(tilesView.getBounds());
}

void DescribeRegion::paintOverChildren(juce::Graphics& g)
{
    // Fade edges where more tiles are out of view.
    const auto area = tilesView.getBounds().toFloat();
    const auto background = ui::lookOf(*this, &fallbackLook.get()).palette().background;
    constexpr float fade = 24.0f;
    if (tilesView.getViewPositionX() > 0)
    {
        g.setGradientFill(juce::ColourGradient(background, area.getX(), 0.0f, background.withAlpha(0.0f),
                                               area.getX() + fade, 0.0f, false));
        g.fillRect(area.withWidth(fade));
    }
    if (tilesView.getViewPositionX() + tilesView.getViewWidth() < tiles->getWidth())
    {
        g.setGradientFill(juce::ColourGradient(background.withAlpha(0.0f), area.getRight() - fade, 0.0f, background,
                                               area.getRight(), 0.0f, false));
        g.fillRect(area.withLeft(area.getRight() - fade));
    }
}

void DescribeRegion::timerCallback()
{
    stopTimer();
    requestCheck();
}

void DescribeRegion::chooseInstrument(const std::string& track)
{
    if (track == session.instrument())
        return;
    // The top suggestion replaces an empty description or a suggestion the user has not changed (UX_SPEC §6.6).
    loadTop = session.description().empty() || session.description() == loadedCaption;
    page = 0;
    set = 0;
    session.setInstrument(track);
    requestCheck();
}

// --- the suggestion carousel ---------------------------------------------------------------------------------------

void DescribeRegion::requestSuggestions()
{
    const auto& song = session.song();
    const auto key = session.instrument() + "|" + song.analysisId + "|" + std::to_string(song.bpm);
    if (session.instrument().empty())
        return;
    if (core.engineStatus().state != SidemanCore::EngineState::ready)
    {
        showWithoutEngine();
        return;
    }
    if (key == suggestedFor)
        return;
    suggestedFor = key;
    const json::Writer writer;
    auto body = writer.root();
    body.set("instrument", session.instrument())
        .set("host_bpm", song.bpm)
        .set("time_signature", signatureText(song.signature))
        .set("count", maxSuggestions);
    if (!song.analysisId.empty())
        body.set("analysis_id", song.analysisId);
    core.post("/v1/prompts/suggest", writer.toString(),
              [safe = juce::Component::SafePointer<DescribeRegion>(this), key,
               instrument = session.instrument()](Result<std::string> response)
              {
                  auto* self = safe.getComponent();
                  if (self == nullptr || key != self->suggestedFor)
                      return;
                  if (!response.ok())
                  {
                      self->suggestedFor.clear(); // asked again with the next change
                      return;
                  }
                  lastAnswers()[instrument] = response.value();
                  self->showSuggestions(response.value());
              });
}

void DescribeRegion::showWithoutEngine()
{
    // Engine not ready (UX_SPEC §5.4): the last suggestions Sideman received for the instrument, else its built-in
    // starting points; the engine's own replace them once it answers.
    const auto& instrument = session.instrument();
    if (instrument == suggestionsFor && !suggestions.empty())
        return;
    if (const auto last = lastAnswers().find(instrument); last != lastAnswers().end())
    {
        showSuggestions(last->second, false);
        return;
    }
    suggestions.clear();
    for (auto& point : startingPoints(instrument, static_cast<std::size_t>(maxSuggestions)))
        suggestions.push_back(
            {.title = std::move(point.title), .caption = std::move(point.caption), .chips = std::move(point.chips)});
    suggestionsFor = instrument;
    page = 0;
    set = 0;
    showPage();
}

void DescribeRegion::showSuggestions(const std::string& json, bool fromEngine)
{
    auto document = json::Document::parse(json);
    if (!document.ok())
    {
        suggestedFor.clear();
        return;
    }
    const auto list = document.value().root();
    suggestions.clear();
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto entry = list.at(i);
        Suggestion made{.title = entry["title"].asString().value_or(""),
                        .caption = entry["caption"].asString().value_or(""),
                        .chips = {}};
        const auto chips = entry["chips"];
        for (std::size_t c = 0; c < chips.size(); ++c)
        {
            const auto chip = chips.at(c);
            made.chips.push_back({.phrase = chip["text"].asString().value_or(""),
                                  .dimension = chip["dimension"].asString().value_or(""),
                                  .on = chip["active"].asBool().value_or(true),
                                  .alternatives = stringsOf(chip["alternatives"]),
                                  .slot = -1});
        }
        if (!made.caption.empty())
            suggestions.push_back(std::move(made));
    }
    suggestionsFor = session.instrument();
    page = 0;
    set = 0;
    showPage();
    if (!fromEngine)
        return; // the top suggestion waits for the engine's own
    // Only over an empty description or a suggestion the user has not changed: typing while the suggestions were on
    // their way is kept (UX_SPEC §6.6).
    const auto& current = session.description();
    if (loadTop && !suggestions.empty() && (current.empty() || current == loadedCaption))
        loadSuggestion(0);
    loadTop = false;
}

int DescribeRegion::cardsPerPage() const
{
    // By the window's width (UX_SPEC §3.4): two below 900 px, six from 1280 px.
    // The window's width when in it (getParentWidth() would ask the monitor before then).
    const auto* parent = getParentComponent();
    const int window = parent != nullptr ? parent->getWidth() : getWidth();
    if (window < ui::tokens::layout::narrowWidth)
        return ui::tokens::layout::suggestionCardsNarrow;
    if (window >= ui::tokens::layout::wideWidth)
        return ui::tokens::layout::suggestionCardsWide;
    return ui::tokens::layout::suggestionCardsRegular;
}

std::vector<int> DescribeRegion::pageOrder() const
{
    const auto count = static_cast<int>(suggestions.size());
    std::vector<int> order;
    order.reserve(suggestions.size());
    if (count == 0)
        return order;
    const int offset = (set * setStep) % count;
    for (int i = 0; i < count; ++i)
        order.push_back((offset + i) % count);
    return order;
}

void DescribeRegion::showPage()
{
    const auto order = pageOrder();
    const int perPage = cardsPerPage();
    const auto& text = session.description();
    for (int i = 0; i < maxCards; ++i)
    {
        auto& card = *cards[static_cast<std::size_t>(i)];
        card.setVisible(i < perPage);
        if (i >= perPage)
            continue;
        if (order.empty())
        {
            card.setLoading();
            continue;
        }
        const auto at =
            (static_cast<std::size_t>(page) * static_cast<std::size_t>(perPage)) + static_cast<std::size_t>(i);
        const auto& suggestion = suggestions[static_cast<std::size_t>(order[at % order.size()])];
        card.setSuggestion(utf8(suggestion.title), utf8(suggestion.caption));
        card.setLoaded(suggestion.caption == text);
    }
    const bool pages = std::cmp_greater(order.size(), perPage);
    previous.setEnabled(pages);
    next.setEnabled(pages);
    more.setEnabled(std::cmp_greater(order.size(), setStep));
}

bool DescribeRegion::keyPressed(const juce::KeyPress& key)
{
    const int perPage = std::min(cardsPerPage(), maxCards);
    int focused = -1;
    for (int i = 0; i < perPage; ++i)
    {
        if (cards[static_cast<std::size_t>(i)]->hasKeyboardFocus(true))
            focused = i;
    }
    if (focused < 0 || suggestions.empty() || key.getModifiers().isAnyModifierKeyDown())
        return false;
    // Home, End, or the neighbour; past either end, the previous or next page at its last or first card.
    const auto targetFor = [&]() -> std::optional<int>
    {
        if (key == juce::KeyPress::homeKey)
            return 0;
        if (key == juce::KeyPress::endKey)
            return perPage - 1;
        if (key != juce::KeyPress::leftKey && key != juce::KeyPress::rightKey)
            return std::nullopt;
        const int step = key == juce::KeyPress::leftKey ? -1 : 1;
        if (const int neighbour = focused + step; neighbour >= 0 && neighbour < perPage)
            return neighbour;
        turnPage(step);
        return step < 0 ? perPage - 1 : 0;
    };
    const auto target = targetFor();
    if (!target)
        return false;
    if (auto& card = *cards[static_cast<std::size_t>(*target)]; card.isShowing())
        card.grabKeyboardFocus();
    return true;
}

void DescribeRegion::turnPage(int step)
{
    const auto count = static_cast<int>(suggestions.size());
    const int perPage = cardsPerPage();
    const int pages = std::max(1, (count + perPage - 1) / perPage);
    page = (page + step + pages) % pages;
    showPage();
}

void DescribeRegion::loadSuggestion(std::size_t index)
{
    if (index >= suggestions.size())
        return;
    const auto suggestion = suggestions[index];
    loadedCaption = suggestion.caption;
    changeDescription(utf8(suggestion.caption), suggestion.chips);
}

void DescribeRegion::loadText(const juce::String& text)
{
    changeDescription(text, {});
    adoptFor = session.description();
    requestCheck();
}

// --- the guide's phrases and the description check -----------------------------------------------------------------

void DescribeRegion::requestGuide()
{
    if (session.instrument().empty() || session.instrument() == guideFor
        || core.engineStatus().state != SidemanCore::EngineState::ready)
        return;
    const auto instrument = session.instrument();
    guideFor = instrument;
    core.get("/v1/prompts/guide?instrument=" + instrument,
             [safe = juce::Component::SafePointer<DescribeRegion>(this), instrument](Result<std::string> response)
             {
                 auto* self = safe.getComponent();
                 if (self == nullptr || instrument != self->guideFor)
                     return;
                 if (!response.ok())
                 {
                     self->guideFor.clear();
                     return;
                 }
                 self->showGuide(response.value());
             });
}

void DescribeRegion::showGuide(const std::string& json)
{
    auto document = json::Document::parse(json);
    if (!document.ok())
    {
        guideFor.clear();
        return;
    }
    const auto root = document.value().root();
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    editor->setTextToShowWhenEmpty(utf8(root["ghost_text"].asString().value_or("")), look.palette().textSecondary);
    editor->repaint();
    for (auto& menu : menus)
        menu.clear();
    const auto dimensions = root["dimensions"];
    for (std::size_t d = 0; d < dimensions.size(); ++d)
    {
        const auto entry = dimensions.at(d);
        const int index = dimensionIndex(entry["dimension"].asString().value_or(""));
        if (index < 0)
            continue;
        const auto menu = entry["menu"];
        for (std::size_t m = 0; m < menu.size(); ++m)
            menus.at(static_cast<std::size_t>(index))
                .push_back({.phrase = menu.at(m)["phrase"].asString().value_or(""),
                            .tooltip = menu.at(m)["tooltip"].asString().value_or("")});
    }
    for (std::size_t i = 0; i < menuButtons.size(); ++i)
        menuButtons.at(i)->setEnabled(!menus.at(i).empty());
}

void DescribeRegion::requestCheck()
{
    const auto text = session.description();
    if (juce::String(text).trim().isEmpty() || session.instrument().empty())
    {
        hints.clear();
        checkLine.setHints({});
        dots.setCoverage({false, false, false, false});
        updateMarks();
        return;
    }
    const auto& song = session.song();
    const json::Writer writer;
    writer.root()
        .set("instrument", session.instrument())
        .set("caption", text)
        .set("host_bpm", song.bpm)
        .set("time_signature", signatureText(song.signature));
    core.post("/v1/prompts/check", writer.toString(),
              [safe = juce::Component::SafePointer<DescribeRegion>(this), text](Result<std::string> response)
              {
                  // Only the answer for the description as it still stands is shown.
                  auto* self = safe.getComponent();
                  if (self != nullptr && response.ok() && text == self->session.description())
                      self->showCheck(response.value());
              });
}

void DescribeRegion::showCheck(const std::string& json)
{
    auto document = json::Document::parse(json);
    if (!document.ok())
        return;
    const auto root = document.value().root();
    const auto coverage = root["coverage"];
    dots.setCoverage({coverage["sound"].asBool().value_or(false), coverage["playing"].asBool().value_or(false),
                      coverage["feel"].asBool().value_or(false), coverage["style"].asBool().value_or(false)});
    if (!adoptFor.empty() && adoptFor == session.description())
        adoptChips(root["chips"]);
    adoptFor.clear();
    hints.clear();
    std::vector<ui::CheckHint> shown;
    const auto list = root["hints"];
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto entry = list.at(i);
        Hint hint;
        hint.id = entry["id"].asString().value_or("");
        if (std::ranges::find(dismissed, hint.id) != dismissed.end())
            continue;
        hint.warning = entry["severity"].asString() == "warning";
        hint.message = entry["message"].asString().value_or("");
        hint.spanStart = static_cast<int>(entry["span"].at(0).asInt64().value_or(0));
        hint.spanEnd = static_cast<int>(entry["span"].at(1).asInt64().value_or(0));
        juce::StringArray labels;
        const auto fixes = entry["fixes"];
        for (std::size_t f = 0; f < fixes.size(); ++f)
        {
            const auto fix = fixes.at(f);
            Hint::Fix made{.kind = fix["kind"].asString().value_or(""),
                           .label = fix["text"].asString().value_or(""),
                           .replacement = fix["replacement"].asString().value_or(""),
                           .instrument = fix["instrument"].asString().value_or(""),
                           .dimension = fix["dimension"].asString().value_or(""),
                           .spanStart = static_cast<int>(fix["span"].at(0).asInt64().value_or(hint.spanStart)),
                           .spanEnd = static_cast<int>(fix["span"].at(1).asInt64().value_or(hint.spanEnd))};
            labels.add(utf8(made.label));
            hint.fixes.push_back(std::move(made));
        }
        shown.push_back(
            {.id = utf8(hint.id), .warning = hint.warning, .message = utf8(hint.message), .fixLabels = labels});
        hints.push_back(std::move(hint));
    }
    checkLine.setHints(std::move(shown));
    updateMarks();
}

void DescribeRegion::adoptChips(const json::Value& list)
{
    std::vector<Session::Chip> chips;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto entry = list.at(i);
        chips.push_back({.phrase = entry["phrase"].asString().value_or(""),
                         .dimension = entry["dimension"].asString().value_or(""),
                         .on = true,
                         .alternatives = {},
                         .slot = -1});
    }
    session.setChips(std::move(chips));
    updateChips();
}

void DescribeRegion::applyFix(int hintIndex, int fixIndex)
{
    if (hintIndex < 0 || static_cast<std::size_t>(hintIndex) >= hints.size())
        return;
    const auto& hint = hints[static_cast<std::size_t>(hintIndex)];
    if (fixIndex < 0 || static_cast<std::size_t>(fixIndex) >= hint.fixes.size())
        return;
    const auto fix = hint.fixes[static_cast<std::size_t>(fixIndex)];
    if (fix.kind == "polish_again")
    {
        hints.clear();
        checkLine.setHints({});
        static_cast<void>(session.polish());
        return;
    }
    if (fix.kind == "switch_instrument")
    {
        session.setInstrument(fix.instrument); // the text stays (UX_SPEC §7.4)
        requestCheck();
        return;
    }
    if (fix.kind == "add")
    {
        openMenu(dimensionIndex(fix.dimension));
        return;
    }
    // Spans count characters (code points), as juce::String does.
    const auto text = utf8(session.description());
    const auto start = std::clamp(fix.spanStart, 0, text.length());
    const auto end = std::clamp(fix.spanEnd, start, text.length());
    const auto with = fix.kind == "replace" ? utf8(fix.replacement) : juce::String();
    const auto changed = description::tidy(text.substring(0, start) + with + text.substring(end));
    auto chips = session.chips();
    std::erase_if(chips, [&changed](const Session::Chip& chip)
                  { return chip.on && !description::contains(changed, utf8(chip.phrase)); });
    changeDescription(changed, std::move(chips));
}

void DescribeRegion::dismiss(int hintIndex)
{
    if (!session.polishing().error.empty())
    {
        hints.clear();
        session.clearPolish(); // the failure is read: the check line is the description's again
        requestCheck();
        return;
    }
    if (hintIndex >= 0 && static_cast<std::size_t>(hintIndex) < hints.size())
        dismissed.push_back(hints[static_cast<std::size_t>(hintIndex)].id);
    requestCheck();
}

// --- description changes and undo ----------------------------------------------------------------------------------

void DescribeRegion::remember()
{
    undoSteps.push_back({.text = session.description(), .chips = session.chips()});
    if (undoSteps.size() > maxUndoSteps)
        undoSteps.erase(undoSteps.begin());
    redoSteps.clear();
}

void DescribeRegion::restore(const Snapshot& snapshot)
{
    session.setChips(snapshot.chips);
    editor->setText(utf8(snapshot.text), false);
    written = snapshot.text;
    session.setDescription(snapshot.text);
    dismissed.clear();
    updateChips();
    updateMarks();
    showPage();
    startTimer(ui::tokens::timing::checkDebounceMs);
}

void DescribeRegion::changeDescription(const juce::String& text, std::vector<Session::Chip> chips)
{
    remember();
    typingSince = -1.0;
    restore({.text = text.substring(0, maxCharacters).toStdString(), .chips = std::move(chips)});
}

void DescribeRegion::typed()
{
    const auto text = editor->getText();
    if (text == utf8(session.description()))
        return;
    if (!session.polishing().jobId.empty())
        session.cancelPolish(); // typing while polishing cancels it (UX_SPEC §6.7)
    // One undo step for each run of typing.
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (typingSince < 0.0 || now - typingSince > typingStepMs)
        remember();
    typingSince = now;
    // Typing inside a chip's phrase turns that chip into plain text (UX_SPEC §6.7).
    auto chips = session.chips();
    std::erase_if(chips, [&text](const Session::Chip& chip)
                  { return chip.on && !description::contains(text, utf8(chip.phrase)); });
    session.setChips(std::move(chips));
    written = text.toStdString();
    session.setDescription(written);
    dismissed.clear();
    updateChips();
    updateMarks();
    showPage();
    startTimer(ui::tokens::timing::checkDebounceMs);
}

bool DescribeRegion::undo()
{
    if (undoSteps.empty())
        return false;
    redoSteps.push_back({.text = session.description(), .chips = session.chips()});
    const auto step = undoSteps.back();
    undoSteps.pop_back();
    typingSince = -1.0;
    restore(step);
    return true;
}

bool DescribeRegion::redo()
{
    if (redoSteps.empty())
        return false;
    undoSteps.push_back({.text = session.description(), .chips = session.chips()});
    const auto step = redoSteps.back();
    redoSteps.pop_back();
    typingSince = -1.0;
    restore(step);
    return true;
}

void DescribeRegion::toggleChip(std::size_t index)
{
    auto chips = session.chips();
    if (index >= chips.size())
        return;
    auto& chip = chips[index];
    auto text = utf8(session.description());
    const auto phrase = utf8(chip.phrase);
    if (chip.on)
    {
        chip.slot = description::slotOf(text, phrase);
        text = description::remove(text, phrase);
    }
    else
    {
        const auto back = description::insert(text, phrase, chip.slot < 0 ? INT_MAX : chip.slot);
        if (back.length() > maxCharacters)
        {
            updateChips(); // the chip stays off: there is no room for its phrase
            return;
        }
        text = back;
    }
    chip.on = !chip.on;
    changeDescription(text, std::move(chips));
}

void DescribeRegion::removeChip(std::size_t index)
{
    auto chips = session.chips();
    if (index >= chips.size())
        return;
    auto text = utf8(session.description());
    if (chips[index].on)
        text = description::remove(text, utf8(chips[index].phrase));
    chips.erase(chips.begin() + static_cast<std::ptrdiff_t>(index));
    changeDescription(text, std::move(chips));
}

std::vector<std::string> DescribeRegion::alternativesFor(const Session::Chip& chip) const
{
    if (!chip.alternatives.empty())
        return chip.alternatives;
    std::vector<std::string> result;
    const int index = dimensionIndex(chip.dimension);
    if (index < 0)
        return result;
    for (const auto& entry : menus.at(static_cast<std::size_t>(index)))
    {
        if (!utf8(entry.phrase).equalsIgnoreCase(utf8(chip.phrase)))
            result.push_back(entry.phrase);
    }
    return result;
}

void DescribeRegion::showAlternatives(std::size_t index)
{
    const auto& chips = session.chips();
    if (index >= chips.size())
        return;
    const auto chip = chips[index];
    const auto choices = alternativesFor(chip);
    if (choices.empty())
        return;
    juce::PopupMenu menu;
    for (std::size_t i = 0; i < choices.size(); ++i)
        menu.addItem(static_cast<int>(i) + 1, utf8(choices[i]));
    auto* target = chipRow->chip(index);
    if (target != nullptr)
        target->setMenuOpen(true);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target),
                       [safe = juce::Component::SafePointer<DescribeRegion>(this), index, chip, choices](int chosen)
                       {
                           auto* self = safe.getComponent();
                           if (self == nullptr)
                               return;
                           if (auto* shown = self->chipRow->chip(index))
                               shown->setMenuOpen(false);
                           if (chosen <= 0 || static_cast<std::size_t>(chosen) > choices.size())
                               return;
                           self->replaceChip(index, chip.phrase, choices[static_cast<std::size_t>(chosen - 1)]);
                       });
}

void DescribeRegion::replaceChip(std::size_t index, const std::string& phrase, const std::string& replacement)
{
    auto chips = session.chips();
    if (index >= chips.size() || chips[index].phrase != phrase)
        return; // the chips changed while the menu was open
    auto text = utf8(session.description());
    if (chips[index].on)
        text = description::replace(text, utf8(phrase), utf8(replacement));
    chips[index].phrase = replacement;
    changeDescription(text, std::move(chips));
}

void DescribeRegion::openMenu(int dimension)
{
    if (dimension < 0 || std::cmp_greater_equal(dimension, menus.size()))
        return;
    const auto& phrases = menus.at(static_cast<std::size_t>(dimension));
    if (phrases.empty())
        return;
    const auto text = utf8(session.description());
    std::vector<ui::PhraseMenu::Item> items;
    items.reserve(phrases.size());
    for (const auto& entry : phrases)
        items.push_back({.phrase = utf8(entry.phrase),
                         .tooltip = utf8(entry.tooltip),
                         .ticked = description::contains(text, utf8(entry.phrase))});
    auto menu = std::make_unique<ui::PhraseMenu>(
        utf8(menuTips.at(static_cast<std::size_t>(dimension))->title), std::move(items),
        [safe = juce::Component::SafePointer<DescribeRegion>(this), dimension](const juce::String& phrase)
        {
            if (auto* self = safe.getComponent())
                self->togglePhrase(phrase.toStdString(), dimension);
        });
    const juce::Component::SafePointer<ui::PhraseMenu> shown(menu.get());
    ui::Popovers::open(std::move(menu), *menuButtons.at(static_cast<std::size_t>(dimension)));
    juce::MessageManager::callAsync(
        [shown]
        {
            if (shown != nullptr)
                shown->focusSearch();
        });
}

void DescribeRegion::togglePhrase(const std::string& phrase, int dimension)
{
    auto text = utf8(session.description());
    auto chips = session.chips();
    const auto words = utf8(phrase);
    if (description::contains(text, words))
    {
        // Chosen again: it leaves the description (UX_SPEC §7.2).
        text = description::remove(text, words);
        std::erase_if(chips, [&words](const Session::Chip& chip) { return utf8(chip.phrase).equalsIgnoreCase(words); });
    }
    else
    {
        const auto added = description::tidy(text.isEmpty() ? words : text + ", " + words);
        if (added.length() > maxCharacters)
            return;
        text = added;
        chips.push_back({.phrase = phrase,
                         .dimension = dimensionNames.at(static_cast<std::size_t>(dimension)),
                         .on = true,
                         .alternatives = {},
                         .slot = -1});
    }
    changeDescription(text, std::move(chips));
}

void DescribeRegion::showVariations()
{
    std::vector<description::ChipView> views;
    for (const auto& chip : session.chips())
    {
        if (chip.on)
            views.push_back(
                {.phrase = utf8(chip.phrase), .dimension = chip.dimension, .alternatives = alternativesFor(chip)});
    }
    auto popover = std::make_unique<VariationsPopover>(
        description::variations(views),
        [safe = juce::Component::SafePointer<DescribeRegion>(this)](
            const std::vector<description::VariationPhrase>& chosen)
        {
            auto* self = safe.getComponent();
            if (self == nullptr)
                return;
            juce::StringArray parts;
            std::vector<Session::Chip> chips;
            for (const auto& entry : chosen)
            {
                parts.add(entry.phrase);
                chips.push_back({.phrase = entry.phrase.toStdString(),
                                 .dimension = entry.dimension,
                                 .on = true,
                                 .alternatives = {},
                                 .slot = -1});
            }
            self->changeDescription(description::tidy(parts.joinIntoString(", ")), std::move(chips));
        });
    ui::Popovers::open(std::move(popover), variations);
}

// --- drawing -------------------------------------------------------------------------------------------------------

void DescribeRegion::updatePolish()
{
    const auto& state = session.polishing();
    const bool running = !state.jobId.empty();
    const bool showing = !state.result.empty();
    const bool hasText = juce::String(session.description()).trim().isNotEmpty() && !session.instrument().empty();
    const bool engineReady = core.engineStatus().state == SidemanCore::EngineState::ready;
    polishButton.setVisible(!showing);
    keepButton.setVisible(showing);
    useButton.setVisible(showing);
    polishButton.setButtonText(utf8(running ? strings::phase::polishing : strings::describe::polish));
    polishButton.setBusy(running);
    if (!running)
        polishButton.setEnabled(hasText && engineReady);
    // Disabled, it says why (UX_SPEC §4).
    if (!hasText)
        polishButton.setTooltip(utf8(strings::describe::reasonPolishEmpty));
    else if (!engineReady)
        polishButton.setTooltip(utf8(strings::describe::reasonPolishEngine));
    else
        polishButton.setTooltip(ui::tooltipText(strings::tips::polish));
    // The changes over the editor, with the dots and the check line of the polished text.
    editor->setVisible(!showing);
    changesView->setVisible(showing);
    if (showing && state.result != shownPolish)
    {
        shownPolish = state.result;
        changesView->show(utf8(state.source), utf8(state.result));
        showCheck(state.checkJson);
    }
    if (!showing)
        shownPolish.clear();
    // A failure shows in the check line, with Try again (UX_SPEC §9.4, err.polishFailed).
    if (!state.error.empty() && (hints.empty() || hints.front().id != polishFailedId))
    {
        Hint failure{.id = polishFailedId,
                     .warning = true,
                     .message = strings::errors::polishFailed,
                     .spanStart = 0,
                     .spanEnd = 0,
                     .fixes = {}};
        failure.fixes.push_back({.kind = "polish_again",
                                 .label = strings::editor::tryAgain,
                                 .replacement = {},
                                 .instrument = {},
                                 .dimension = {},
                                 .spanStart = 0,
                                 .spanEnd = 0});
        hints = {failure};
        checkLine.setHints({{.id = utf8(polishFailedId),
                             .warning = true,
                             .message = utf8(strings::errors::polishFailed),
                             .fixLabels = juce::StringArray(utf8(strings::editor::tryAgain))}});
    }
    // The actions' widths change only with these (Polish or Keep mine and Use this; "Polishing…" with its spinner).
    if (const auto layout = std::pair{showing, running}; layout != polishLayout)
    {
        polishLayout = layout;
        resized();
    }
}

void DescribeRegion::usePolish()
{
    const auto polished = session.polishing().result;
    session.clearPolish();
    changeDescription(utf8(polished), {});
    adoptFor = session.description(); // its chips come from its check
    requestCheck();
}

void DescribeRegion::updateChips()
{
    chipRow->show(session.chips());
    variations.setEnabled(std::ranges::any_of(session.chips(), [](const Session::Chip& chip) { return chip.on; }));
}

void DescribeRegion::updateMarks()
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto text = editor->getText();
    std::vector<Field::Mark> marks;
    for (const auto& chip : session.chips())
    {
        if (!chip.on)
            continue;
        if (const auto range = description::find(text, utf8(chip.phrase)); !range.isEmpty())
            marks.push_back(
                {.range = range, .colour = palette.accent.withAlpha(0.7f), .style = Field::Mark::Style::solid});
    }
    // The text the shown hints are about, in each hint's colour (UX_SPEC §7.4); not a hint about the whole text.
    for (std::size_t i = 0; std::cmp_less(i, checkLine.visibleHints()) && i < hints.size(); ++i)
    {
        const auto& hint = hints[i];
        const int start = std::clamp(hint.spanStart, 0, text.length());
        const int end = std::clamp(hint.spanEnd, start, text.length());
        if (end > start && end - start < text.length())
            marks.push_back({.range = {start, end},
                             .colour = hint.warning ? palette.warning : palette.textSecondary,
                             .style = hint.warning ? Field::Mark::Style::wavy : Field::Mark::Style::dotted});
    }
    editor->setMarks(std::move(marks));
}

void DescribeRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    editor->setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    editor->setColour(juce::TextEditor::textColourId, palette.textPrimary);
    editor->setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    editor->setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    editor->setColour(juce::CaretComponent::caretColourId, palette.accent);
    chooseFirst.setColour(juce::Label::textColourId, palette.textSecondary);
    chooseFirst.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
    const juce::Font body(look.typography().font(ui::tokens::type::body));
    if (editor->getFont() != body)
    {
        editor->setFont(body);
        editor->applyFontToAllText(body);
    }
    // The editor's box: the text above, the chips and the actions under it.
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(box.toFloat(), ui::tokens::radius::small);
    g.setColour(editor->hasKeyboardFocus(true) ? palette.accent : palette.hairline);
    g.drawRoundedRectangle(box.toFloat().reduced(0.5f), ui::tokens::radius::small, 1.0f);
    const auto length = editor->getText().length();
    if (length >= counterFrom)
    {
        g.setColour(length >= maxCharacters ? palette.warning : palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(utf8(strings::editor::counter).replace("{count}", juce::String(length)),
                   juce::Rectangle<int>(chipRow->getRight(), chipRow->getY(), variations.getX() - chipRow->getRight(),
                                        chipRow->getHeight()),
                   juce::Justification::centredRight);
    }
}

void DescribeRegion::resized()
{
    // Short windows (UX_SPEC §3.4): shorter tiles, one-line suggestion cards, tighter spacing, and the check line in
    // the guidance strip, so the editor keeps two lines.
    const auto* parent = getParentComponent();
    const bool isShort = (parent != nullptr ? parent->getHeight() : getHeight()) < ui::tokens::layout::shortHeight;
    const int space = isShort ? 2 : gap;
    const int boxInset = isShort ? 2 : boxPadding / 2;
    auto area = getLocalBounds();
    tiles->setShort(isShort);
    tilesView.setBounds(area.removeFromTop(tiles->idealHeight()));
    tiles->setSize(std::max(tilesView.getWidth(), tiles->idealWidth()), tiles->idealHeight());
    revealTile();
    area.removeFromTop(space);

    // The carousel: ‹, the cards, › and ↻.
    for (auto& card : cards)
        card->setShort(isShort);
    auto carousel = area.removeFromTop(ui::SuggestionCard::idealHeight(isShort));
    const int button = previous.idealWidth();
    previous.setBounds(carousel.removeFromLeft(button).withSizeKeepingCentre(button, button));
    more.setBounds(carousel.removeFromRight(button).withSizeKeepingCentre(button, button));
    next.setBounds(carousel.removeFromRight(button).withSizeKeepingCentre(button, button));
    chooseFirst.setBounds(carousel);
    carousel.reduce(gap / 2, 0);
    carouselList.setBounds(carousel);
    const int perPage = cardsPerPage();
    const int cardWidth = (carousel.getWidth() - ((perPage - 1) * gap)) / perPage;
    auto row = carouselList.getLocalBounds();
    int slot = 0;
    for (auto& card : cards)
    {
        if (slot++ < perPage)
        {
            card->setBounds(row.removeFromLeft(cardWidth));
            row.removeFromLeft(gap);
        }
    }
    showPage();
    area.removeFromTop(space);

    // The guidance strip, and the check line under it, or in it between the dots and the menus when short
    // (UX_SPEC §3.2, D22).
    if (!isShort)
        checkLine.setBounds(area.removeFromBottom(ui::CheckLine::lineHeight));
    auto strip = area.removeFromBottom(isShort ? std::max(stripHeight, ui::CheckLine::lineHeight) : stripHeight);
    dots.setBounds(strip.removeFromLeft(dots.idealWidth()).withSizeKeepingCentre(dots.idealWidth(), stripHeight));
    for (const auto& menuButton : std::views::reverse(menuButtons))
    {
        menuButton->setBounds(strip.removeFromRight(menuButton->idealWidth())
                                  .withSizeKeepingCentre(menuButton->idealWidth(), menuButton->idealHeight()));
        strip.removeFromRight(menuGap);
    }
    if (isShort)
        checkLine.setBounds(strip.withTrimmedLeft(menuGap));
    area.removeFromBottom(space / 2);

    // The editor's box: the text, then the chips with the counter and Variations.
    box = area;
    auto inside = area.reduced(boxInset);
    auto actions = inside.removeFromBottom(ui::DescriptionChip::height).withTrimmedLeft(boxInset);
    // From the right: Use this and Keep mine while the changes show, else Polish; then Variations and the counter.
    for (auto* action : {&useButton, &keepButton, &polishButton})
    {
        const int width = action->idealWidth();
        action->setBounds(
            actions.withLeft(actions.getRight() - width).withSizeKeepingCentre(width, action->idealHeight()));
        if (action->isVisible())
            actions.removeFromRight(width + chipGap);
    }
    variations.setBounds(actions.removeFromRight(ui::DescriptionChip::height));
    const juce::Font caption(ui::lookOf(*this, &fallbackLook.get()).typography().font(ui::tokens::type::caption));
    const auto counterWidth = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(
        caption, utf8(strings::editor::counter).replace("{count}", juce::String(maxCharacters)))));
    actions.removeFromRight(chipGap + counterWidth + chipGap);
    chipRow->setBounds(actions);
    inside.removeFromBottom(isShort ? 0 : boxPadding / 2);
    editor->setBounds(inside);
    changesView->setBounds(inside);
}
} // namespace sideman
