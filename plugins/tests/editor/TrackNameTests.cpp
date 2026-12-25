// T1 tests of the starting instrument (UX_SPEC §5.4, §6.6, ADR-069): a track's name chooses a new Sideman's instrument
// when it names exactly one; until one is chosen the window waits for it; a project keeps its instrument whatever the
// track is called. The plugin's own processor and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"
#include "TrackName.h"
#include "ui/Strings.h"

#include "Dispatch.h"
#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace
{
// Every component under `root`, depth first.
std::vector<juce::Component*> componentsOf(juce::Component& root)
{
    std::vector<juce::Component*> all;
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        all.push_back(component);
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return all;
}

juce::TextEditor* descriptionField(juce::Component& root)
{
    for (auto* component : componentsOf(root))
    {
        if (auto* field = dynamic_cast<juce::TextEditor*>(component);
            field != nullptr && field->getTitle() == "Description")
            return field;
    }
    return nullptr;
}

// Whether `component` and its parents up to `root` are visible (the window is on no screen in the tests).
bool visibleIn(const juce::Component& component, const juce::Component& root)
{
    for (const auto* at = &component; at != nullptr && at != &root; at = at->getParentComponent())
    {
        if (!at->isVisible())
            return false;
    }
    return true;
}

// Whether a label showing `text` is visible in the window.
bool showsLabel(juce::Component& root, const char* text)
{
    const auto all = componentsOf(root);
    return std::ranges::any_of(all,
                               [&root, text](juce::Component* component)
                               {
                                   const auto* label = dynamic_cast<juce::Label*>(component);
                                   return label != nullptr && label->getText() == juce::String::fromUTF8(text)
                                          && visibleIn(*label, root);
                               });
}

juce::Button* generateButton(juce::Component& root)
{
    for (auto* component : componentsOf(root))
    {
        if (auto* button = dynamic_cast<juce::Button*>(component);
            button != nullptr && button->getButtonText() == "Generate")
            return button;
    }
    return nullptr;
}

void nameTrack(sideman::SidemanProcessor& processor, const char* name)
{
    juce::AudioProcessor::TrackProperties properties;
    properties.name = juce::String(name);
    processor.updateTrackProperties(properties);
}
} // namespace

TEST_CASE("A track's name chooses the instrument when it names exactly one", "[editor][trackname]")
{
    using sideman::instrumentForTrackName;
    CHECK(instrumentForTrackName("Bass") == "bass");
    CHECK(instrumentForTrackName("BASS DI") == "bass");
    CHECK(instrumentForTrackName("Gtr_L") == "guitar");
    CHECK(instrumentForTrackName("Keys1") == "keyboard");
    CHECK(instrumentForTrackName("E-Piano") == "keyboard");
    CHECK(instrumentForTrackName("Drum Bus") == "drums");
    CHECK(instrumentForTrackName("Horns (Sideman)") == "brass");
    CHECK(instrumentForTrackName("perc 2") == "percussion");
    CHECK(instrumentForTrackName("Risers & FX") == "fx");
    CHECK(instrumentForTrackName("Pad + Pad 2") == "synth"); // two keywords of one instrument
    // No keyword as a whole word, or keywords of two instruments: nothing.
    CHECK_FALSE(instrumentForTrackName("Bassline"));
    CHECK_FALSE(instrumentForTrackName("Audio 3"));
    CHECK_FALSE(instrumentForTrackName(""));
    CHECK_FALSE(instrumentForTrackName("Synth Bass"));
    CHECK_FALSE(instrumentForTrackName("Bässe"));
}

TEST_CASE("Every instrument has track keywords, each keyword of one instrument", "[editor][trackname]")
{
    const auto table = sideman::trackKeywords();
    REQUIRE(table.size() == std::size(sideman::strings::instruments));
    std::set<std::string_view> seen;
    for (const auto& name : sideman::strings::instruments)
    {
        const auto entry = std::ranges::find(table, std::string_view(name.track), &sideman::TrackKeywords::instrument);
        REQUIRE(entry != table.end());
        CHECK_FALSE(entry->keywords.empty());
        for (const auto keyword : entry->keywords)
            CHECK(seen.insert(keyword).second);
    }
}

TEST_CASE("A new Sideman waits for an instrument, and its track's name chooses one once", "[editor][trackname]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100); // what the window does on its own first
    auto& session = processor.model();

    // No instrument: the sentence in the carousel's place, the editor disabled with its ghost text, Generate disabled.
    CHECK(session.instrument().empty());
    CHECK(session.generateBlocker() == "no_instrument");
    CHECK_FALSE(session.polish().ok());
    auto* field = descriptionField(*editor);
    REQUIRE(field != nullptr);
    CHECK_FALSE(field->isEnabled());
    CHECK(field->getTextToShowWhenEmpty() == juce::String::fromUTF8(sideman::strings::describe::ghostNoInstrument));
    CHECK(showsLabel(*editor, sideman::strings::describe::chooseInstrument));
    auto* generate = generateButton(*editor);
    REQUIRE(generate != nullptr);
    CHECK_FALSE(generate->isEnabled());

    // A name without a keyword chooses nothing; a name with one chooses its instrument.
    nameTrack(processor, "Audio 3");
    CHECK(session.instrument().empty());
    nameTrack(processor, "Bass DI");
    CHECK(session.instrument() == "bass");
    CHECK(sideman::test::dispatchUntil([field] { return field->isEnabled(); }));
    CHECK(field->getTextToShowWhenEmpty().isEmpty()); // the instrument's own comes with its guide
    CHECK_FALSE(showsLabel(*editor, sideman::strings::describe::chooseInstrument));
    CHECK(session.generateBlocker() == "no_description");

    // Renaming the track later changes nothing.
    nameTrack(processor, "Guitar");
    CHECK(session.instrument() == "bass");
}

TEST_CASE("A project keeps its instrument whatever its track is called", "[editor][trackname]")
{
    const sideman::test::ScopedTestStorage storage;
    juce::MemoryBlock saved;
    {
        sideman::SidemanProcessor first;
        first.model().setInstrument("guitar");
        first.getStateInformation(saved);
    }

    SECTION("the name arrives after the project")
    {
        sideman::SidemanProcessor reopened;
        reopened.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        nameTrack(reopened, "Bass");
        CHECK(reopened.model().instrument() == "guitar");
    }
    SECTION("the name arrives before the project")
    {
        sideman::SidemanProcessor reopened;
        nameTrack(reopened, "Bass");
        CHECK(reopened.model().instrument() == "bass");
        reopened.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        CHECK(reopened.model().instrument() == "guitar");
    }
}
