// T2 test of the suggestion carousel with the real engine (UX_SPEC §6.6, task P7.4): the window from the plugin's own
// processor and editor, with an engine already running for its folders, as when another Sideman started it.
// Suggestions need no model files. A description written while the suggestions are on their way stays; an empty one
// gets the instrument's top suggestion.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"
#include "common/EngineLauncher.h"
#include "ui/SuggestionCard.h"

#include "Dispatch.h"
#include "TestStorage.h"

#include <sideman/Product.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace
{
// Whether the carousel shows suggestions (cards with a title rather than loading).
bool suggestionsShown(juce::Component& root)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (const auto* card = dynamic_cast<sideman::ui::SuggestionCard*>(component);
            card != nullptr && card->isVisible() && !card->isLoading() && card->title().isNotEmpty())
            return true;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return false;
}

sideman::SidemanProcessor& prepared(sideman::SidemanProcessor& processor)
{
    processor.prepareToPlay(48'000.0, 512);
    return processor;
}

struct Window
{
    Window()
        : editor(prepared(processor).createEditor())
    {
        editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    }

    sideman::SidemanProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
};
} // namespace

TEST_CASE("A description written while the suggestions are on their way is kept", "[editor][describe]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::EngineLauncher launcher(juce::File(SIDEMAN_TEST_ENGINE_PATH), storage.locations(),
                                           sideman::product::engineProtocol);
    REQUIRE(launcher.connect([] { return false; }).ok());

    SECTION("written before they arrive")
    {
        Window window;
        auto& session = window.processor.model();
        session.setInstrument("bass");
        session.setDescription("my own bass line, slow and low");
        // The engine's suggestions follow the starting points shown until it is connected; its answer takes well under
        // the 2 s allowed here (plan §10.4: 50 ms).
        REQUIRE(sideman::test::dispatchUntil(
            [&window]
            { return window.processor.core().engineStatus().state == sideman::SidemanCore::EngineState::ready; },
            30'000));
        juce::MessageManager::getInstance()->runDispatchLoopUntil(2000);
        CHECK(suggestionsShown(*window.editor));
        CHECK(session.description() == "my own bass line, slow and low");
    }
    SECTION("an empty description")
    {
        Window window;
        auto& session = window.processor.model();
        session.setInstrument("drums");
        CHECK(sideman::test::dispatchUntil([&session] { return !session.description().empty(); }, 30'000));
    }

    if (const auto connection = launcher.discover(); connection.ok())
        CHECK(connection.value().client.shutdown().ok());
}
