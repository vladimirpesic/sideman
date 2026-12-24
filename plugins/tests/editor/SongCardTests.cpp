// T1 tests of the song card (UX_SPEC §6.5, task P7.3): the tempo and time signature chips warn, with the copy in their
// tooltips, when Sideman plays the song at another tempo or in another metre; the plugin window from the plugin's own
// processor and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"
#include "common/Json.h"
#include "ui/SongChip.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

namespace
{
// A song of `bpm` in `numerator`/`denominator`, from a short silent file, as a saved project brings it back.
sideman::SessionState songState(const juce::File& folder, double bpm, int numerator, int denominator)
{
    const auto file = folder.getChildFile("song.wav");
    juce::AudioBuffer<float> audio(2, 48'000 * 2);
    audio.clear();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(
        stream, juce::AudioFormatWriterOptions{}.withSampleRate(48'000.0).withNumChannels(2).withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    REQUIRE(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
    writer.reset();
    const sideman::json::Writer json;
    json.root()
        .set("file", file.getFullPathName().toStdString())
        .set("source", "file")
        .set("name", "song.wav")
        .set("start_s", 0.0)
        .set("duration_s", 2.0)
        .set("bpm", bpm)
        .set("numerator", numerator)
        .set("denominator", denominator)
        .set("keyscale", "E minor")
        .set("caption", "bright pop");
    sideman::SessionState state;
    state.projectId = sideman::TakeStore::newId();
    state.songJson = json.toString();
    return state;
}

// The window's song chips, in order: tempo, time signature, key, style.
std::vector<sideman::ui::SongChip*> songChips(juce::Component& root)
{
    std::vector<sideman::ui::SongChip*> chips;
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* chip = dynamic_cast<sideman::ui::SongChip*>(component))
            chips.push_back(chip);
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    std::ranges::sort(chips, {}, [](const auto* chip) { return chip->getX(); });
    return chips;
}

// The Listen region's button whose tooltip begins with `tip` (two buttons there say "Cancel").
juce::Button* listenButton(juce::Component& root, const juce::String& tip)
{
    std::vector<juce::Component*> pending{&root};
    while (!pending.empty())
    {
        auto* component = pending.back();
        pending.pop_back();
        if (auto* found = dynamic_cast<juce::Button*>(component);
            found != nullptr && found->getTooltip().startsWith(tip)
            && dynamic_cast<sideman::ListenRegion*>(found->getParentComponent()) != nullptr)
            return found;
        for (auto* child : component->getChildren())
            pending.push_back(child);
    }
    return nullptr;
}
} // namespace

TEST_CASE("The tempo and time signature chips warn when Sideman plays the song differently", "[editor][song]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);

    processor.model().restore(songState(folder.path(), 320.0, 5, 4));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    auto chips = songChips(*editor);
    REQUIRE(chips.size() == 4);
    CHECK(chips[0]->hasWarning());
    CHECK(chips[0]->getTooltip().contains("Sideman plays the part at 160 BPM"));
    CHECK(chips[1]->hasWarning());
    CHECK(chips[1]->getTooltip().contains("Sideman plays 5/4 as 4/4"));

    processor.model().restore(songState(folder.path(), 100.0, 4, 4));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    chips = songChips(*editor);
    REQUIRE(chips.size() == 4);
    CHECK_FALSE(chips[0]->hasWarning());
    CHECK_FALSE(chips[1]->hasWarning());
    CHECK_FALSE(chips[1]->getTooltip().contains("Sideman plays"));
}

TEST_CASE("Replace shows the ways in and keeps the song until a new one comes; Cancel brings the card back",
          "[editor][song]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    processor.model().restore(songState(folder.path(), 100.0, 4, 4));
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);

    auto* replace = listenButton(*editor, "Replace the song");
    auto* cancel = listenButton(*editor, "Cancel\nKeeps the song you have.");
    REQUIRE(replace != nullptr);
    REQUIRE(cancel != nullptr);
    CHECK(replace->isVisible());
    CHECK_FALSE(cancel->isVisible());

    replace->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    CHECK_FALSE(songChips(*editor).front()->isVisible()); // the ways in, not the card
    CHECK(cancel->isVisible());
    CHECK(processor.model().song().state != sideman::Session::SongState::none); // the song stays

    cancel->triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    CHECK(songChips(*editor).front()->isVisible());
    CHECK_FALSE(cancel->isVisible());
}

TEST_CASE("A key the user chose carries a pin, kept with the project", "[editor][song]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    juce::MemoryBlock saved;
    int pinnedWidth = 0;
    {
        sideman::SidemanProcessor processor;
        processor.prepareToPlay(48'000.0, 512);
        const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        REQUIRE(editor != nullptr);
        editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
        processor.model().restore(songState(folder.path(), 100.0, 4, 4)); // E minor, as Sideman heard it
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        const int heardWidth = songChips(*editor).at(2)->idealWidth();

        processor.model().setKey("E minor"); // the same key, now the user's
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        const auto* key = songChips(*editor).at(2);
        CHECK(key->value() == "E minor");
        pinnedWidth = key->idealWidth();
        CHECK(pinnedWidth > heardWidth); // the pin
        processor.getStateInformation(saved);
    }
    sideman::SidemanProcessor reopened;
    reopened.prepareToPlay(48'000.0, 512);
    reopened.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    const std::unique_ptr<juce::AudioProcessorEditor> editor(reopened.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    CHECK(reopened.model().song().keyPinned);
    CHECK(songChips(*editor).at(2)->idealWidth() == pinnedWidth);
}

TEST_CASE("A song that changes key says so on its key chip, with the keys and their times", "[editor][song]")
{
    const sideman::test::ScopedTestStorage storage;
    const sideman::test::TemporaryFolder folder;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    editor->setSize(sideman::SidemanEditor::defaultWidth, sideman::SidemanEditor::defaultHeight);

    // The song of songState(), with a key timeline: E minor, then G major.
    auto state = songState(folder.path(), 100.0, 4, 4);
    const auto song = sideman::json::Document::parse(state.songJson.value_or(""));
    REQUIRE(song.ok());
    const sideman::json::Writer json;
    auto root = json.root();
    song.value().root().forEachMember([&root](std::string_view name, sideman::json::Value value)
                                      { root.set(name, value); });
    auto timeline = root.setObject("key_timeline");
    timeline.set("changes_key", true);
    auto segments = timeline.setArray("segments");
    segments.appendObject().set("start_s", 0.0).set("end_s", 64.0).set("keyscale", "E minor");
    segments.appendObject().set("start_s", 64.0).set("end_s", 96.0).set("keyscale", "G major");
    state.songJson = json.toString();
    processor.model().restore(state);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);

    auto* key = songChips(*editor).at(2);
    CHECK(key->value() == juce::String::fromUTF8("E minor · changes key"));
    CHECK(key->hasWarning());
    CHECK(key->getTooltip().contains(
        juce::String::fromUTF8("The song changes key: E minor 0:00–1:04, G major 1:04–1:36.")));
    CHECK(key->getTooltip().contains("Sideman plays the part in E minor."));
}
