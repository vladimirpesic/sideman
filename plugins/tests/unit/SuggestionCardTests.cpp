// T1 tests of the suggestion card (task P6.5, UX_SPEC §4, §6.6): the first suggestion shows at once and a new one
// cross-fades in over 200 ms on a stepped clock (80 ms with reduced motion); click, Space and Enter load it, not while
// it is a skeleton; the title above the description, or side by side in short windows; the hover and the tooltip.

#include "ui/SidemanLookAndFeel.h"
#include "ui/Strings.h"
#include "ui/SuggestionCard.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
juce::MouseEvent clickOn(juce::Component& component)
{
    const auto centre = component.getLocalBounds().getCentre().toFloat();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            centre,
            juce::ModifierKeys(),
            juce::MouseInputSource::defaultPressure,
            juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation,
            juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY,
            &component,
            &component,
            juce::Time::getCurrentTime(),
            centre,
            juce::Time::getCurrentTime(),
            1,
            false};
}
} // namespace

TEST_CASE("The first suggestion shows at once; a new one cross-fades in 200 ms, or 80 ms with reduced motion",
          "[suggestion]")
{
    double clock = 0.0;
    SuggestionCard card([&clock] { return clock; });
    CHECK(card.isLoading());
    card.setSuggestion("Walking bass", "warm upright bass, walking quarter notes");
    CHECK_FALSE(card.isLoading());
    CHECK(card.contentOpacity() == 1.0f);
    card.setSuggestion("Funk slap", "punchy slap bass, syncopated sixteenths");
    CHECK(card.contentOpacity() == 0.0f);
    clock += 100.0;
    CHECK(card.contentOpacity() > 0.0f);
    CHECK(card.contentOpacity() < 1.0f);
    clock += 100.0;
    CHECK(card.contentOpacity() == 1.0f);
    card.setSuggestion("Funk slap", "punchy slap bass, syncopated sixteenths"); // unchanged: no fade
    CHECK(card.contentOpacity() == 1.0f);

    SidemanLookAndFeel reduced(tokens::dark, true);
    card.setLookAndFeel(&reduced);
    card.setSuggestion("Root notes", "steady root notes locked to the kick");
    clock += 80.0;
    CHECK(card.contentOpacity() == 1.0f);
    card.setLookAndFeel(nullptr);
}

TEST_CASE("Click, Space and Enter load a card, but not its skeleton", "[suggestion]")
{
    SuggestionCard card;
    int loads = 0;
    card.onLoad([&] { ++loads; });
    card.mouseUp(clickOn(card));
    CHECK(card.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK(loads == 0);
    card.setSuggestion("Walking bass", "warm upright bass, walking quarter notes");
    card.mouseUp(clickOn(card));
    CHECK(card.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK(card.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK_FALSE(card.keyPressed(juce::KeyPress('a')));
    CHECK(loads == 3);
    card.setLoaded(true);
    CHECK(card.isLoaded());
}

TEST_CASE("The title sits above the description, or beside it in short windows", "[suggestion]")
{
    SidemanLookAndFeel look(tokens::light);
    SuggestionCard card;
    card.setLookAndFeel(&look);
    card.setSuggestion("A very long suggestion title that cannot fit", "warm upright bass, walking quarter notes");
    card.setSize(220, SuggestionCard::idealHeight(false));
    CHECK(card.titleArea().getBottom() <= card.descriptionArea().getY());
    CHECK(card.descriptionArea().getBottom() <= static_cast<float>(card.getHeight()));
    card.setShort(true);
    card.setSize(220, SuggestionCard::idealHeight(true));
    CHECK(card.titleArea().getWidth() <= (220.0f - (2.0f * tokens::layout::focusRingWidth) - 24.0f) / 2.0f);
    CHECK(card.descriptionArea().getX() > card.titleArea().getRight());
    CHECK(card.getHeight() == 32 + (2 * tokens::layout::focusRingWidth));
    card.setLookAndFeel(nullptr);
}

TEST_CASE("A card brightens on hover in 120 ms; its tooltip names it", "[suggestion]")
{
    double clock = 0.0;
    SuggestionCard card([&clock] { return clock; });
    card.setSuggestion("Walking bass", "warm upright bass, walking quarter notes");
    card.mouseEnter(clickOn(card));
    clock += 120.0;
    CHECK(card.hoverAmount() == 1.0f);
    card.mouseExit(clickOn(card));
    clock += 120.0;
    CHECK(card.hoverAmount() == 0.0f);
    CHECK(card.getTooltip().startsWith("Walking bass\n" + juce::String(sideman::strings::describe::suggestionBody)));
    CHECK(card.getTitle() == "Walking bass");
    CHECK(card.getDescription() == "warm upright bass, walking quarter notes");
}
