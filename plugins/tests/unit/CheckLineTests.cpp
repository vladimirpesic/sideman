// T1 tests of the description check line (task P6.5, UX_SPEC §4, §7.4): two hints at most share one line, each with its
// fix buttons and ×, the full text in its tooltip; buttons report which hint and fix; new hints fade in on a stepped
// clock, at once in 80 ms with reduced motion; an unchanged set of hints does not start over.

#include "ui/CheckLine.h"
#include "ui/SidemanLookAndFeel.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

std::vector<CheckHint> threeHints()
{
    return {
        {.id = "hint.g1",
         .warning = true,
         .message = utf8("Sideman takes the tempo and time signature from your project and the key from your song, so "
                         "you can leave out “120 bpm”."),
         .fixLabels = {"Remove"}},
        {.id = "hint.g4",
         .warning = true,
         .message = utf8("“dark” and “bright” pull in opposite directions."),
         .fixLabels = juce::StringArray{utf8("Keep “dark”"), utf8("Keep “bright”")}},
        {.id = "hint.g6",
         .warning = false,
         .message = "Add how it should sound or be played.",
         .fixLabels = juce::StringArray{utf8("Add…")}},
    };
}
} // namespace

TEST_CASE("Two hints at most share the line, each with its fixes and ×", "[checkline]")
{
    const juce::ScopedJuceInitialiser_GUI gui; // the components repaint on the message thread
    double clock = 0.0;
    CheckLine line([&clock] { return clock; });
    line.setSize(760, CheckLine::lineHeight);
    line.setHints(threeHints());
    REQUIRE(line.visibleHints() == 2);
    auto* first = line.row(0);
    auto* second = line.row(1);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(first->getRight() < second->getX()); // side by side on one line
    CHECK(first->getHeight() == CheckLine::lineHeight);
    auto* tooltip = dynamic_cast<juce::SettableTooltipClient*>(first);
    REQUIRE(tooltip != nullptr);
    CHECK(tooltip->getTooltip() == threeHints()[0].message);
}

TEST_CASE("Each shown hint has its fix buttons and ×", "[checkline]")
{
    const juce::ScopedJuceInitialiser_GUI gui; // the components repaint on the message thread
    CheckLine line;
    line.setSize(760, CheckLine::lineHeight);
    line.setHints(threeHints());
    REQUIRE(line.fixButton(1, 1) != nullptr);
    CHECK(line.fixButton(1, 1)->getButtonText() == juce::String::fromUTF8("Keep “bright”"));
    CHECK(line.fixButton(0, 1) == nullptr);
    REQUIRE(line.dismissButton(0) != nullptr);
    CHECK(line.dismissButton(0)->getTitle() == "Dismiss this tip");
    CHECK(line.row(2) == nullptr);
    line.setHints({});
    CHECK(line.visibleHints() == 0);
}

TEST_CASE("Buttons report the hint and the fix", "[checkline]")
{
    const juce::ScopedJuceInitialiser_GUI gui; // the components repaint on the message thread
    CheckLine line;
    line.setSize(760, CheckLine::lineHeight);
    line.setHints(threeHints());
    int fixedHint = -1;
    int fixedWith = -1;
    int dismissed = -1;
    line.onFix(
        [&](int hint, int fix)
        {
            fixedHint = hint;
            fixedWith = fix;
        });
    line.onDismiss([&](int hint) { dismissed = hint; });
    // What a click on each button does.
    line.fixButton(1, 0)->onClick();
    line.dismissButton(0)->onClick();
    CHECK(fixedHint == 1);
    CHECK(fixedWith == 0);
    CHECK(dismissed == 0);
}

TEST_CASE("New hints fade in; the same hints do not start over", "[checkline]")
{
    const juce::ScopedJuceInitialiser_GUI gui; // the components repaint on the message thread
    double clock = 0.0;
    CheckLine line([&clock] { return clock; });
    line.setSize(760, CheckLine::lineHeight);
    line.setHints(threeHints());
    CHECK(line.opacity() == 0.0f);
    clock += 200.0;
    CHECK(line.opacity() == 1.0f);
    line.setHints(threeHints()); // unchanged
    CHECK(line.opacity() == 1.0f);

    SidemanLookAndFeel reduced(tokens::dark, true);
    CheckLine calm([&clock] { return clock; });
    calm.setLookAndFeel(&reduced);
    calm.setHints(threeHints());
    clock += 40.0;
    CHECK(calm.opacity() > 0.5f); // an 80 ms fade
    clock += 40.0;
    CHECK(calm.opacity() == 1.0f);
    calm.setLookAndFeel(nullptr);
}
