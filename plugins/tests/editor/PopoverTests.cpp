// T1 test of the popovers' lifetime (ADR-069): a popover is a separate window that closes, at once, with the plugin
// window that opened it, so it never outlives the instance whose session it shows. Popovers are desktop windows: the
// test needs a display and is skipped without one (CI's headless runners).

#include "SidemanEditor.h"
#include "SidemanProcessor.h"
#include "ui/Popovers.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace
{
juce::Button* buttonTitled(juce::Component& root, const juce::String& title)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* button = dynamic_cast<juce::Button*>(component); button != nullptr && button->getTitle() == title)
            return button;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return nullptr;
}

juce::CallOutBox* openCallOut()
{
    auto& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
    {
        if (auto* box = dynamic_cast<juce::CallOutBox*>(desktop.getComponent(i)))
            return box;
    }
    return nullptr;
}
} // namespace

TEST_CASE("A popover closes with the plugin window that opened it", "[editor][popovers]")
{
    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        SKIP("popovers are desktop windows and there is no display");
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);

    auto* options = buttonTitled(*editor, "More options");
    REQUIRE(options != nullptr);
    options->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
    CHECK(sideman::ui::Popovers::openFrom(*editor) == 1);
    juce::Component::SafePointer<juce::CallOutBox> box(openCallOut());
    REQUIRE(box != nullptr);

    // Dismissed as usual (Esc or a click outside): it goes.
    box->dismiss();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
    CHECK(box == nullptr);
    CHECK(sideman::ui::Popovers::openFrom(*editor) == 0);

    options->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
    box = openCallOut();
    REQUIRE(box != nullptr);

    editor.reset();        // the host closes the window, or removes the plugin
    CHECK(box == nullptr); // closed at once, not on a later turn of the message loop
}
