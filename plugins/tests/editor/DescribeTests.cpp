// T1 tests of the description editor in the plugin window (UX_SPEC §6.7, task P7.4): typing is passed on to the session
// even when the session announces a change before the typing reaches it; the window from the plugin's own processor
// and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"
#include "StartingPoints.h"
#include "ui/SuggestionCard.h"

#include "Dispatch.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <vector>

namespace
{
// The suggestion cards of the carousel.
std::vector<sideman::ui::SuggestionCard*> cardsOf(juce::Component& root)
{
    std::vector<sideman::ui::SuggestionCard*> cards;
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* card = dynamic_cast<sideman::ui::SuggestionCard*>(component))
            cards.push_back(card);
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    std::ranges::sort(cards, {}, [](const juce::Component* card) { return card->getX(); });
    return cards;
}

// The description editor: the text field titled "Description".
juce::TextEditor* descriptionField(juce::Component& root)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* field = dynamic_cast<juce::TextEditor*>(component);
            field != nullptr && field->getTitle() == "Description")
            return field;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return nullptr;
}
} // namespace

TEST_CASE("Typing is kept when the session changes before the typing reaches it", "[editor][describe]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    auto& session = processor.model();
    session.setInstrument("bass");
    session.setDescription("warm bass");
    auto* field = descriptionField(*editor);
    REQUIRE(field != nullptr);
    REQUIRE(sideman::test::dispatchUntil([field] { return field->getText() == "warm bass"; }));

    // A change announced first (Quality), then a keystroke, both waiting for the message loop.
    session.setQuality("best");
    field->moveCaretToEnd();
    field->insertTextAtCaret(", laid-back");
    CHECK(sideman::test::dispatchUntil([&session] { return session.description() == "warm bass, laid-back"; }));
    CHECK(field->getText() == "warm bass, laid-back");

    // A description changed elsewhere still reaches the editor.
    session.setDescription("punchy drums");
    CHECK(sideman::test::dispatchUntil([field] { return field->getText() == "punchy drums"; }));
}

TEST_CASE("Without the engine the carousel offers the instrument's starting points", "[editor][describe]")
{
    // UX_SPEC §5.4 Engine not ready: with no suggestions received, the instrument's built-in starting points, and the
    // description stays as it is until the engine's own suggestions arrive.
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    processor.model().setInstrument("bass");
    const auto titles = [&editor]
    {
        juce::StringArray shown;
        for (auto* card : cardsOf(*editor))
        {
            if (card->isVisible() && !card->isLoading())
                shown.add(card->title());
        }
        return shown;
    };
    REQUIRE(sideman::test::dispatchUntil([&titles] { return !titles().isEmpty(); }));
    const auto expected = sideman::startingPoints("bass", 1);
    REQUIRE_FALSE(expected.empty());
    CHECK(titles()[0] == juce::String(expected.front().title));
    CHECK(expected.front().caption.find('{') == std::string::npos); // every chip filled in
    CHECK(processor.model().description().empty());
}
