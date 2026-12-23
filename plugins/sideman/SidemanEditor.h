#pragma once

#include "SidemanCore.h"
#include "editor/Regions.h"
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

    explicit SidemanEditor(SidemanProcessor& owner);
    ~SidemanEditor() override;

    SidemanEditor(const SidemanEditor&) = delete;
    SidemanEditor& operator=(const SidemanEditor&) = delete;
    SidemanEditor(SidemanEditor&&) = delete;
    SidemanEditor& operator=(SidemanEditor&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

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
    // A finished download's toast (UX_SPEC §6.1.3).
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    ui::SidemanLookAndFeel look;
    SidemanCore& core;
    ModelSetup& setup;
    ui::Toast toast; // before the regions that show toasts
    HeaderBar header;
    ListenRegion listen;
    DescribeRegion describe;
    GenerateRegion generate;
    TakesRegion takes;
    WelcomeCard welcome;
};
} // namespace sideman
