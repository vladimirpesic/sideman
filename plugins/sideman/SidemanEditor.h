#pragma once

#include "Preferences.h"
#include "SidemanCore.h"
#include "editor/Regions.h"
#include "editor/Tour.h"
#include "ui/SidemanLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace sideman
{
class SidemanProcessor;

// The plugin window (plan §5, UX_SPEC §3): the header and the Listen, Describe, Generate and Takes regions, top to
// bottom with step headings in the left gutter, in Sideman's own look. While it is open the engine is watched.
class SidemanEditor final
    : public juce::AudioProcessorEditor
    , private juce::ChangeListener
{
public:
    static constexpr int defaultWidth = ui::tokens::layout::windowDefaultWidth;
    static constexpr int defaultHeight = ui::tokens::layout::windowDefaultHeight;
    // The scales the layout is made for (UX_SPEC §3.1): the host's scale factor, kept within them.
    static constexpr float smallestScale = 0.75f;
    static constexpr float largestScale = 2.0f;

    explicit SidemanEditor(SidemanProcessor& owner);
    ~SidemanEditor() override;

    SidemanEditor(const SidemanEditor&) = delete;
    SidemanEditor& operator=(const SidemanEditor&) = delete;
    SidemanEditor(SidemanEditor&&) = delete;
    SidemanEditor& operator=(SidemanEditor&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void setScaleFactor(float newScale) override;
    // The window's shortcuts while Sideman has the keyboard focus (UX_SPEC §10): Ctrl/Cmd+Enter generates,
    // Ctrl/Cmd+D opens the description's variations, Esc closes the tour or a slide-over, and the keys no control
    // used: ←/→ choose a take, N shows or hides its notes.
    bool keyPressed(const juce::KeyPress& key) override;

private:
    struct Areas
    {
        juce::Rectangle<int> header;
        juce::Rectangle<int> listen;
        juce::Rectangle<int> describe;
        juce::Rectangle<int> generate;
        juce::Rectangle<int> takes;
    };

    [[nodiscard]] Areas areas() const;
    // A finished download's toast (UX_SPEC §6.1.3), the preferences changing, and the instrument the guide is for.
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    // Theme and Reduce motion & effects from the preferences (UX_SPEC §6.13).
    void applyPreferences();
    void showSettings(bool show);
    // The "How to describe a part" guide (UX_SPEC §7.5); only one slide-over at a time (UX_SPEC §3.3).
    void showGuide(bool show);
    // The ⓘ button's tooltip names the selected instrument.
    void updateGuideButton();
    // The first-session tour (UX_SPEC §6.16): once the engine is ready for the first time, with tips on, and again
    // after Show the tour again; never over Settings, the guide or the welcome card.
    void maybeStartTour();

    ui::SidemanLookAndFeel look;
    SidemanCore& core;
    ModelSetup& setup;
    Session& session;
    ui::Toast toast; // before the regions that show toasts
    HeaderBar header;
    ListenRegion listen;
    DescribeRegion describe;
    GenerateRegion generate;
    TakesRegion takes;
    WelcomeCard welcome;
    SettingsPanel settings;
    GuidePanel guide;
    ui::SidemanButton guideButton; // ⓘ beside the Describe heading
    Tour tour;
    juce::TooltipWindow tooltips{this, tooltipDelayMs};
    juce::SharedResourcePointer<Preferences> preferences;
    juce::SharedResourcePointer<ui::Announcer> announcer;
    bool settingsOpen = false;
    bool guideOpen = false;
    static constexpr int tooltipDelayMs = 600; // UX_SPEC §8
};
} // namespace sideman
