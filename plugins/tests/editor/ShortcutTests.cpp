// T1 tests of the window's shortcuts (UX_SPEC §10, task P7.9): ←/→ choose the previous or next take, Esc closes the
// guide and Settings, and the guide and Settings never show together; the plugin window built from the plugin's own
// processor and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace
{
// A short silent take on disk.
sideman::TakeInfo takeOnDisk(const juce::File& folder, const juce::String& name)
{
    const auto file = folder.getChildFile(name + ".wav");
    juce::AudioBuffer<float> audio(2, 48'000);
    audio.clear();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(48'000.0).withNumChannels(2).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
    writer.reset();
    sideman::TakeInfo take;
    take.id = sideman::TakeStore::newId();
    take.file = file.getFullPathName().toStdString();
    take.lengthSeconds = 1.0;
    take.instrument = "bass";
    take.captionUsed = "warm fingerstyle bass";
    take.quality = "draft";
    take.timeSignature = "4/4";
    return take;
}

// The button titled `title` below `root`.
juce::Button* button(juce::Component& root, const juce::String& title)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* found = dynamic_cast<juce::Button*>(component); found != nullptr && found->getTitle() == title)
            return found;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return nullptr;
}

// Whether a panel (not a button) titled `title` shows below `root`.
bool panelShows(juce::Component& root, const juce::String& title)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (component->getTitle() == title && dynamic_cast<juce::Button*>(component) == nullptr
            && component->isVisible())
            return true;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return false;
}

void settle()
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
}
} // namespace

TEST_CASE("The arrow keys choose the previous or next take", "[editor][shortcuts]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);

    sideman::SessionState state;
    state.projectId = sideman::TakeStore::newId();
    for (const auto* name : {"one", "two", "three"})
        state.takes.push_back(takeOnDisk(folder.path(), name));
    state.activeTakeId = state.takes.front().id;
    processor.model().restore(state);
    settle();

    auto& session = processor.model();
    CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
    CHECK(session.activeTake() == state.takes[1].id);
    CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
    CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::rightKey))); // the last take stays chosen
    CHECK(session.activeTake() == state.takes[2].id);
    CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::leftKey)));
    CHECK(session.activeTake() == state.takes[1].id);
}

TEST_CASE("Home and End on a take card choose the first and last take", "[editor][shortcuts]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    sideman::SessionState state;
    state.projectId = sideman::TakeStore::newId();
    for (const auto* name : {"one", "two", "three"})
        state.takes.push_back(takeOnDisk(folder.path(), name));
    state.activeTakeId = state.takes[1].id;
    processor.model().restore(state);
    settle();

    // The second card ("Take 2, …") takes the keys.
    juce::Component* card = nullptr;
    std::vector<juce::Component*> pending{editor.get()};
    while (!pending.empty() && card == nullptr)
    {
        auto* component = pending.back();
        pending.pop_back();
        if (component->getTitle().startsWith("Take 2"))
            card = component;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    REQUIRE(card != nullptr);
    CHECK(card->keyPressed(juce::KeyPress(juce::KeyPress::endKey)));
    CHECK(processor.model().activeTake() == state.takes[2].id);
    CHECK(card->keyPressed(juce::KeyPress(juce::KeyPress::homeKey)));
    CHECK(processor.model().activeTake() == state.takes[0].id);
}

TEST_CASE("Without takes, or with a modifier, the keys are not the window's", "[editor][shortcuts]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    CHECK_FALSE(editor->keyPressed(juce::KeyPress(juce::KeyPress::rightKey)));
    CHECK_FALSE(editor->keyPressed(juce::KeyPress('n')));
    CHECK_FALSE(editor->keyPressed(juce::KeyPress('x', juce::ModifierKeys::commandModifier, 0)));
}

TEST_CASE("Esc closes the guide and Settings, which never show together", "[editor][shortcuts]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    const juce::String guideTitle = juce::String::fromUTF8("How to describe a part");

    // Nothing open: Esc is not the window's.
    CHECK_FALSE(editor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));

    auto* guideButton = button(*editor, guideTitle);
    auto* settingsButton = button(*editor, "Settings");
    REQUIRE(guideButton != nullptr);
    REQUIRE(settingsButton != nullptr);
    guideButton->triggerClick();
    settle();
    CHECK(panelShows(*editor, guideTitle));

    // Settings replaces the guide; Esc closes Settings, then has nothing to close.
    settingsButton->triggerClick();
    settle();
    CHECK(panelShows(*editor, "Settings"));
    CHECK_FALSE(panelShows(*editor, guideTitle));
    CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    CHECK_FALSE(panelShows(*editor, "Settings"));
    CHECK_FALSE(editor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));

    // The guide replaces Settings the other way round, and Esc closes it.
    settingsButton->triggerClick();
    guideButton->triggerClick();
    settle();
    CHECK(panelShows(*editor, guideTitle));
    CHECK_FALSE(panelShows(*editor, "Settings"));
    CHECK(editor->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    CHECK_FALSE(panelShows(*editor, guideTitle));
}
