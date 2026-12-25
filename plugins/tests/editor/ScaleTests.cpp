// T1 test of the window's scale (UX_SPEC §3.1, task P10.4): it follows the host's scale factor from 75 % to 200 % and
// keeps within that range; the window draws at both ends. The plugin's own processor and editor, without the engine.

#include "SidemanEditor.h"
#include "SidemanProcessor.h"

#include "TestStorage.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>

TEST_CASE("The window follows the host's scale from 75 % to 200 %", "[editor][scale]")
{
    const sideman::test::ScopedTestStorage storage;
    sideman::SidemanProcessor processor;
    processor.prepareToPlay(48'000.0, 512);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    REQUIRE(editor != nullptr);
    const auto scaleOf = [&editor]
    {
        return editor->getTransform().mat00;
    };
    for (const float requested : {0.75f, 1.25f, 2.0f})
    {
        editor->setScaleFactor(requested);
        CHECK(scaleOf() == Catch::Approx(requested));
        // The layout is the same at every scale: the window draws whole.
        const auto frame = editor->createComponentSnapshot(editor->getLocalBounds(), true, requested);
        CHECK(frame.getWidth() == juce::roundToInt(static_cast<float>(editor->getWidth()) * requested));
    }
    editor->setScaleFactor(3.0f);
    CHECK(scaleOf() == Catch::Approx(sideman::SidemanEditor::largestScale));
    editor->setScaleFactor(0.5f);
    CHECK(scaleOf() == Catch::Approx(sideman::SidemanEditor::smallestScale));
}
