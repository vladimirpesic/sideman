// T1 tests of the slider (task P6.5, UX_SPEC §4): values clamp and round to the fine step; arrow keys step, Shift+arrow
// steps finer, Home and End go to the ends, and each change reports; clicks and drags on the track set it in steps
// (fine with Shift); a disabled slider ignores input; the halo on hover in 120 ms and while dragging; the readout and
// its width; the thumb follows the value.

#include "ui/SidemanLookAndFeel.h"
#include "ui/ValueSlider.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <utility>
#include <vector>

using namespace sideman::ui;

namespace
{
ValueSlider::Range level()
{
    return {.minimum = -60.0, .maximum = 12.0, .step = 0.5, .fineStep = 0.1};
}

juce::String decibels(double value)
{
    return juce::String(value, 1) + " dB";
}

juce::MouseEvent mouseAt(juce::Component& component, float x, juce::ModifierKeys modifiers = {})
{
    const juce::Point<float> position(x, static_cast<float>(component.getHeight()) / 2.0f);
    return {juce::Desktop::getInstance().getMainMouseSource(),
            position,
            modifiers,
            juce::MouseInputSource::defaultPressure,
            juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation,
            juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY,
            &component,
            &component,
            juce::Time::getCurrentTime(),
            position,
            juce::Time::getCurrentTime(),
            1,
            false};
}
} // namespace

TEST_CASE("Values clamp to the range and round to the fine step", "[slider]")
{
    ValueSlider slider("Take level", level(), decibels);
    CHECK(slider.value() == -60.0);
    slider.setValue(-3.47, juce::dontSendNotification);
    CHECK(slider.value() == Catch::Approx(-3.5));
    slider.setValue(40.0, juce::dontSendNotification);
    CHECK(slider.value() == 12.0);
    CHECK(slider.readout() == "12.0 dB");
    slider.setTooltip("How loud the takes play, from -60 to +12 dB.");
    CHECK(slider.getDescription() == "How loud the takes play, from -60 to +12 dB.");
    CHECK(slider.getTitle() == "Take level");
}

TEST_CASE("Arrow keys step, Shift+arrow steps finer, Home and End go to the ends", "[slider]")
{
    ValueSlider slider("Take level", level(), decibels);
    slider.setValue(0.0, juce::dontSendNotification);
    std::vector<double> reported;
    slider.onChange([&](double value) { reported.push_back(value); });
    const auto press = [&slider](int key, bool shift)
    {
        return slider.keyPressed(
            juce::KeyPress(key, shift ? juce::ModifierKeys::shiftModifier : juce::ModifierKeys::noModifiers, 0));
    };
    const std::vector<std::pair<int, bool>> keys{{juce::KeyPress::rightKey, false}, {juce::KeyPress::upKey, true},
                                                 {juce::KeyPress::leftKey, true},   {juce::KeyPress::downKey, false},
                                                 {juce::KeyPress::endKey, false},   {juce::KeyPress::homeKey, false}};
    for (const auto& [key, shift] : keys)
        CHECK(press(key, shift));
    CHECK_FALSE(press('a', false));
    const std::vector<double> expected{0.5, 0.6, 0.5, 0.0, 12.0, -60.0};
    REQUIRE(reported.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i)
        CHECK(reported[i] == Catch::Approx(expected[i]).margin(1e-9));
}

TEST_CASE("Clicks and drags set the value in steps, fine with Shift; disabled ignores input", "[slider]")
{
    ValueSlider slider("Memory budget", {.minimum = 4.0, .maximum = 32.0, .step = 1.0, .fineStep = 1.0},
                       [](double value) { return juce::String(juce::roundToInt(value)) + " GB"; });
    slider.setSize(300, tokens::layout::hitTarget);
    const auto track = slider.trackBounds();
    slider.mouseDown(mouseAt(slider, track.getX() + (track.getWidth() / 2.0f) + 1.0f));
    CHECK(slider.isDragging());
    CHECK(slider.value() == 18.0);
    slider.mouseDrag(mouseAt(slider, track.getRight() + 50.0f)); // beyond the end
    CHECK(slider.value() == 32.0);
    slider.mouseUp(mouseAt(slider, track.getRight()));
    CHECK_FALSE(slider.isDragging());
    CHECK(slider.thumbBounds().getCentreX() == Catch::Approx(track.getRight()));

    ValueSlider fine("Take level", level(), decibels);
    fine.setSize(300, tokens::layout::hitTarget);
    const auto fineTrack = fine.trackBounds();
    const float x = fineTrack.getX() + (fineTrack.getWidth() * static_cast<float>(63.3 / 72.0));
    fine.mouseDown(mouseAt(fine, x, juce::ModifierKeys::shiftModifier));
    CHECK(fine.value() == Catch::Approx(3.3).margin(0.1));
    fine.mouseUp(mouseAt(fine, x));
    fine.setEnabled(false);
    fine.mouseDown(mouseAt(fine, fineTrack.getX()));
    CHECK_FALSE(fine.isDragging());
    CHECK_FALSE(fine.keyPressed(juce::KeyPress(juce::KeyPress::homeKey)));
    CHECK(fine.value() == Catch::Approx(3.3).margin(0.1));
}

TEST_CASE("The halo shows on hover in 120 ms and fully while dragging; the readout fits", "[slider]")
{
    double clock = 0.0;
    SidemanLookAndFeel look(tokens::dark);
    ValueSlider slider("Take level", level(), decibels, [&clock] { return clock; });
    slider.setLookAndFeel(&look);
    slider.setSize(240, tokens::layout::hitTarget);
    CHECK(slider.haloAmount() == 0.0f);
    slider.mouseEnter(mouseAt(slider, 10.0f));
    clock += 120.0;
    CHECK(slider.haloAmount() == 0.5f);
    slider.mouseDown(mouseAt(slider, 30.0f));
    CHECK(slider.haloAmount() == 1.0f);
    slider.mouseUp(mouseAt(slider, 30.0f));
    slider.mouseExit(mouseAt(slider, 300.0f));
    clock += 120.0;
    CHECK(slider.haloAmount() == 0.0f);

    const juce::Font font(look.typography().font(tokens::type::numeric));
    CHECK(static_cast<float>(slider.readoutWidth()) >= juce::GlyphArrangement::getStringWidth(font, "-60.0 dB"));
    CHECK(slider.trackBounds().getRight() + (ValueSlider::haloDiameter / 2.0f)
          <= static_cast<float>(slider.getWidth() - slider.readoutWidth()));
    slider.setLookAndFeel(nullptr);
}
