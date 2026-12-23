// T7 tooltip coverage (task P7.9, plan §6.8 item 10, UX_SPEC §8): the plugin window built from the plugin's own
// processor and editor, walked component by component in its states; every interactive control must carry a tooltip
// from the catalogue, which is also its accessible description.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace
{
// Controls the user can act on: buttons, choice lists, text fields, sliders and everything that takes keyboard focus.
// A hidden button without any label (a toast's action before a toast carries one) is not a control yet.
bool interactive(const juce::Component& component)
{
    if (dynamic_cast<const juce::ScrollBar*>(&component) != nullptr)
        return false; // a viewport's scroll bars
    if (const auto* button = dynamic_cast<const juce::Button*>(&component);
        button != nullptr && !button->isVisible() && button->getButtonText().isEmpty() && button->getTitle().isEmpty())
        return false;
    return dynamic_cast<const juce::Button*>(&component) != nullptr
           || dynamic_cast<const juce::ComboBox*>(&component) != nullptr
           || dynamic_cast<const juce::TextEditor*>(&component) != nullptr
           || dynamic_cast<const juce::Slider*>(&component) != nullptr || component.getWantsKeyboardFocus();
}

// The interactive components below `root` (inside the editor's own controls only) without a tooltip, by name.
std::vector<juce::String> withoutTooltips(juce::Component& root)
{
    std::vector<juce::String> missing;
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (component != &root && interactive(*component))
        {
            auto* client = dynamic_cast<juce::TooltipClient*>(component);
            if (client == nullptr || client->getTooltip().trim().isEmpty())
            {
                const auto* button = dynamic_cast<const juce::Button*>(component);
                missing.push_back(juce::String(typeid(*component).name()) + " \"" + component->getTitle() + "\" "
                                  + (button != nullptr ? button->getButtonText() : component->getName()) + " at "
                                  + component->getBounds().toString() + (component->isVisible() ? "" : " (hidden)"));
            }
            // A control's own parts (a text field's caret, a choice list's label) are covered by the control.
            continue;
        }
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return missing;
}

juce::String listed(const std::vector<juce::String>& names)
{
    juce::StringArray all;
    for (const auto& name : names)
        all.add(name);
    return all.joinIntoString("\n");
}

// A short take on disk, so the tray shows a card.
sideman::TakeInfo takeOnDisk(const juce::File& folder)
{
    const auto file = folder.getChildFile("take.wav");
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
} // namespace

TEST_CASE("Every interactive control of the plugin window has a tooltip, in every state", "[editor][tooltips]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);

    SECTION("no song yet")
    {
        const auto missing = withoutTooltips(*editor);
        INFO(listed(missing));
        CHECK(missing.empty());
    }

    SECTION("with a take, and Settings open")
    {
        const sideman::test::TemporaryFolder folder;
        sideman::SessionState state;
        state.projectId = sideman::TakeStore::newId();
        state.takes.push_back(takeOnDisk(folder.path()));
        state.activeTakeId = state.takes.front().id;
        processor.model().restore(state);
        juce::Button* settings = nullptr;
        std::vector<juce::Component*> pending{editor.get()};
        while (!pending.empty() && settings == nullptr)
        {
            auto* component = pending.back();
            pending.pop_back();
            if (auto* button = dynamic_cast<juce::Button*>(component);
                button != nullptr && button->getTitle() == "Settings")
                settings = button;
            for (auto* child : component->getChildren())
                pending.push_back(child);
        }
        REQUIRE(settings != nullptr);
        settings->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        const auto missing = withoutTooltips(*editor);
        INFO(listed(missing));
        CHECK(missing.empty());
    }
}
