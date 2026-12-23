// T1 tests of the toggle (task P6.5, UX_SPEC §4, §12): the thumb slides in 120 ms on a stepped clock and at once with
// reduced motion; click, Space and Enter switch it and report; a disabled toggle ignores them; on draws the accent
// fill; and the accessibility handler of on/off controls reports their state.

#include "ui/Accessible.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/Toggle.h"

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

juce::Colour pixelAt(juce::Component& component, juce::Point<float> point)
{
    const juce::Image image(juce::Image::ARGB, component.getWidth(), component.getHeight(), true,
                            juce::SoftwareImageType());
    juce::Graphics g(image);
    component.paintEntireComponent(g, false);
    const auto at = point.roundToInt();
    return image.getPixelAt(at.x, at.y);
}

bool near(juce::Colour a, juce::Colour b)
{
    return std::abs(a.getRed() - b.getRed()) < 16 && std::abs(a.getGreen() - b.getGreen()) < 16
           && std::abs(a.getBlue() - b.getBlue()) < 16 && a.getAlpha() > 200;
}
} // namespace

TEST_CASE("The thumb slides in 120 ms, or at once with reduced motion", "[toggle]")
{
    double clock = 0.0;
    Toggle toggle("Show tips and hints", [&clock] { return clock; });
    CHECK_FALSE(toggle.isOn());
    CHECK(toggle.onAmount() == 0.0f);
    const float offX = toggle.thumbBounds().getX();
    toggle.setOn(true, juce::dontSendNotification);
    CHECK(toggle.onAmount() == 0.0f);
    clock += 60.0;
    CHECK(toggle.onAmount() > 0.5f); // easeOutCubic
    clock += 60.0;
    CHECK(toggle.onAmount() == 1.0f);
    CHECK(toggle.thumbBounds().getX() == offX + (Toggle::trackWidth - Toggle::trackHeight));
    CHECK(toggle.thumbBounds().getRight() <= toggle.trackBounds().getRight() - 1.0f);

    SidemanLookAndFeel reduced(tokens::dark, true);
    toggle.setLookAndFeel(&reduced);
    toggle.setOn(false, juce::dontSendNotification);
    CHECK(toggle.onAmount() == 0.0f);
    toggle.setLookAndFeel(nullptr);
}

TEST_CASE("Click, Space and Enter switch it and report; a disabled toggle ignores them", "[toggle]")
{
    Toggle toggle("Write out notes automatically");
    std::vector<bool> reported;
    toggle.onChange([&](bool on) { reported.push_back(on); });
    toggle.mouseUp(clickOn(toggle));
    CHECK(toggle.isOn());
    CHECK(toggle.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK(toggle.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    CHECK_FALSE(toggle.keyPressed(juce::KeyPress('a')));
    CHECK(reported == std::vector<bool>{true, false, true});
    toggle.setOn(false, juce::dontSendNotification);
    CHECK(reported.size() == 3);

    toggle.setEnabled(false);
    toggle.mouseUp(clickOn(toggle));
    CHECK_FALSE(toggle.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK_FALSE(toggle.isOn());
}

TEST_CASE("On draws the accent fill, off does not; the label and switch fit", "[toggle]")
{
    double clock = 0.0;
    SidemanLookAndFeel look(tokens::light);
    Toggle toggle("Reduce motion & effects", [&clock] { return clock; });
    toggle.setLookAndFeel(&look);
    toggle.setSize(toggle.idealWidth(), tokens::layout::hitTarget);
    toggle.setTooltip("Shortens or turns off animations and blur.");
    CHECK(toggle.getDescription() == "Shortens or turns off animations and blur.");
    CHECK(toggle.getTitle() == "Reduce motion & effects");
    CHECK(toggle.getWantsKeyboardFocus());
    // Off: no accent on the track.
    const auto middle = toggle.trackBounds().getCentre();
    CHECK_FALSE(near(pixelAt(toggle, middle), look.palette().accentFill));
    toggle.setOn(true, juce::dontSendNotification);
    clock += 200.0;
    CHECK(near(pixelAt(toggle, toggle.trackBounds().getCentre().translated(-6.0f, 0.0f)), look.palette().accentFill));
    CHECK(near(pixelAt(toggle, toggle.thumbBounds().getCentre()), look.palette().onAccent));
    CHECK(toggle.trackBounds().getRight() <= static_cast<float>(toggle.getWidth()));
    const juce::Font font(look.typography().font(tokens::type::body));
    CHECK(toggle.trackBounds().getX() - juce::GlyphArrangement::getStringWidth(font, "Reduce motion & effects")
          >= tokens::spacing::m - 1.0f);
    toggle.setLookAndFeel(nullptr);
}

TEST_CASE("On/off controls tell screen readers whether they are checked", "[toggle]")
{
    juce::Component control;
    bool on = false;
    int toggles = 0;
    const CheckableAccessibilityHandler handler(
        control, juce::AccessibilityRole::toggleButton,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::toggle, [&] { ++toggles; }),
        [&] { return on; });
    CHECK(handler.getRole() == juce::AccessibilityRole::toggleButton);
    CHECK(handler.getCurrentState().isCheckable());
    CHECK_FALSE(handler.getCurrentState().isChecked());
    on = true;
    CHECK(handler.getCurrentState().isChecked());
    CHECK(handler.getActions().invoke(juce::AccessibilityActionType::toggle));
    CHECK(toggles == 1);
}
