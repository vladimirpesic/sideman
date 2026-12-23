// T1 tests of the segmented control (task P6.5, UX_SPEC §4, §12): the selection pill slides in 200 ms on a stepped
// clock and fades in at once in place with reduced motion; clicks and arrow keys choose and report; a disabled control
// ignores them; labels brighten on hover in 120 ms; tooltips fall back to the control's; every label fits.

#include "ui/SegmentedControl.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
juce::StringArray quality()
{
    return {"Draft", "Standard", "High"};
}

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

TEST_CASE("The selection pill slides in 200 ms", "[segmented]")
{
    double clock = 0.0;
    SegmentedControl control("Quality", quality(), SegmentedControl::Size::regular, [&clock] { return clock; });
    CHECK(control.selected() == 0);
    CHECK(control.pillBounds() == control.segmentBounds(0));
    control.setSelected(2, juce::dontSendNotification);
    CHECK(control.pillBounds().getX() == control.segmentBounds(0).getX());
    clock += 100.0;
    const float halfway = control.pillBounds().getX();
    CHECK(halfway > control.segmentBounds(0).getX());
    CHECK(halfway < control.segmentBounds(2).getX());
    clock += 100.0;
    CHECK(control.pillBounds() == control.segmentBounds(2));
    CHECK(control.pillOpacity() == 1.0f);
}

TEST_CASE("With reduced motion the pill fades in at the chosen segment in 80 ms", "[segmented]")
{
    double clock = 0.0;
    SidemanLookAndFeel reduced(tokens::dark, true);
    SegmentedControl control("Quality", quality(), SegmentedControl::Size::regular, [&clock] { return clock; });
    control.setLookAndFeel(&reduced);
    control.setSelected(1, juce::dontSendNotification);
    CHECK(control.pillBounds() == control.segmentBounds(1));
    CHECK(control.pillOpacity() == 0.0f);
    clock += 40.0;
    CHECK(control.pillOpacity() > 0.0f);
    CHECK(control.pillOpacity() < 1.0f);
    clock += 40.0;
    CHECK(control.pillOpacity() == 1.0f);
    control.setLookAndFeel(nullptr);
}

TEST_CASE("A click chooses a segment and reports it", "[segmented]")
{
    SegmentedControl control("Quality", quality());
    std::vector<int> reported;
    control.onChange([&](int index) { reported.push_back(index); });
    REQUIRE(control.segments() == 3);
    control.segment(1)->mouseUp(clickOn(*control.segment(1)));
    CHECK(control.selected() == 1);
    control.segment(1)->mouseUp(clickOn(*control.segment(1))); // already chosen
    CHECK(reported == std::vector<int>{1});
}

TEST_CASE("Arrow keys, Home and End move the selection and report", "[segmented]")
{
    SegmentedControl control("Quality", quality());
    std::vector<int> reported;
    control.onChange([&](int index) { reported.push_back(index); });
    const auto press = [&control](int key)
    {
        return control.keyPressed(juce::KeyPress(key));
    };
    CHECK(press(juce::KeyPress::rightKey));
    CHECK(press(juce::KeyPress::rightKey));
    CHECK(press(juce::KeyPress::rightKey)); // stays on the last
    CHECK(press(juce::KeyPress::homeKey));
    CHECK(press(juce::KeyPress::endKey));
    CHECK(press(juce::KeyPress::leftKey));
    CHECK_FALSE(press('a'));
    CHECK(control.selected() == 1);
    CHECK(reported == std::vector<int>{1, 2, 0, 2, 1});
}

TEST_CASE("Quiet and outside selections do not report; a disabled control ignores clicks and keys", "[segmented]")
{
    SegmentedControl control("Quality", quality());
    int reports = 0;
    control.onChange([&](int) { ++reports; });
    control.setSelected(2, juce::dontSendNotification);
    control.setSelected(7, juce::sendNotification);
    CHECK(control.selected() == 2);
    CHECK(reports == 0);
    control.setEnabled(false);
    CHECK_FALSE(control.keyPressed(juce::KeyPress(juce::KeyPress::leftKey)));
    control.segment(0)->mouseUp(clickOn(*control.segment(0)));
    CHECK(control.selected() == 2);
    CHECK(reports == 0);
}

TEST_CASE("A label brightens on hover in 120 ms; the chosen one is always bright", "[segmented]")
{
    double clock = 0.0;
    const SegmentedControl control("Takes", {"1", "2", "4"}, SegmentedControl::Size::small, [&clock] { return clock; });
    auto& four = *control.segment(2);
    CHECK(control.labelBrightness(0) == 1.0f);
    CHECK(control.labelBrightness(2) == 0.0f);
    four.mouseEnter(clickOn(four));
    clock += 60.0;
    CHECK(control.labelBrightness(2) > 0.5f); // easeOutCubic
    CHECK(control.labelBrightness(2) < 1.0f);
    clock += 60.0;
    CHECK(control.labelBrightness(2) == 1.0f);
    four.mouseExit(clickOn(four));
    clock += 120.0;
    CHECK(control.labelBrightness(2) == 0.0f);
}

TEST_CASE("Segments show their own tooltip or the control's, also as accessible descriptions", "[segmented]")
{
    SegmentedControl control("Play with", {"With song", "Alone"});
    control.setTooltip("Choose how to listen to the take.");
    control.setSegmentTooltip(1, "Hear the take on its own.");
    auto* withSong = dynamic_cast<juce::TooltipClient*>(control.segment(0));
    auto* alone = dynamic_cast<juce::TooltipClient*>(control.segment(1));
    REQUIRE(withSong != nullptr);
    REQUIRE(alone != nullptr);
    CHECK(withSong->getTooltip() == "Choose how to listen to the take.");
    CHECK(alone->getTooltip() == "Hear the take on its own.");
    CHECK(control.getDescription() == "Choose how to listen to the take.");
    CHECK(control.segment(1)->getDescription() == "Hear the take on its own.");
    CHECK(control.segment(0)->getTitle() == "With song");
    CHECK(control.getTitle() == "Play with");
}

TEST_CASE("Every label fits its segment at the control's own size", "[segmented]")
{
    SidemanLookAndFeel look(tokens::light);
    const juce::StringArray labels{"With song", "Alone"};
    SegmentedControl control("Play with", labels);
    control.setLookAndFeel(&look);
    control.setSize(control.idealWidth(), control.idealHeight());
    const juce::Font font(look.typography().font(tokens::type::captionStrong));
    for (int i = 0; i < control.segments(); ++i)
    {
        const auto bounds = control.segmentBounds(i);
        CHECK(bounds.getWidth() >= juce::GlyphArrangement::getStringWidth(font, labels[i]));
        CHECK(bounds.getRight() <= static_cast<float>(control.getWidth()));
        CHECK(control.segment(i)->getBounds().contains(bounds.getCentre().roundToInt()));
    }
    CHECK(control.idealHeight() == 26 + 6 + (2 * tokens::layout::focusRingWidth));
    control.setLookAndFeel(nullptr);
}
