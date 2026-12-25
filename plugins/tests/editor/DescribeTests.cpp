// T1 tests of the description editor in the plugin window (UX_SPEC §6.7, task P7.4): typing is passed on to the session
// even when the session announces a change before the typing reaches it; the window from the plugin's own processor
// and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"

#include "Dispatch.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace
{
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
