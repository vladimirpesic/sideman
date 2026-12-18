#pragma once

#include "SidemanCore.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace sideman
{
class SidemanProcessor;

// The plugin window. This version shows the sound engine's status and lets the user restart the engine; the full
// interface of plan §5 replaces its contents in Phases 6–7.
class SidemanEditor final
    : public juce::AudioProcessorEditor
    , private juce::ChangeListener
{
public:
    explicit SidemanEditor(SidemanProcessor& owner);
    ~SidemanEditor() override;

    SidemanEditor(const SidemanEditor&) = delete;
    SidemanEditor& operator=(const SidemanEditor&) = delete;
    SidemanEditor(SidemanEditor&&) = delete;
    SidemanEditor& operator=(SidemanEditor&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void showStatus();

    SidemanCore& core;
    juce::Label title;
    juce::Label statusText;
    juce::TextButton restartButton;
    juce::Colour statusColour;
};
} // namespace sideman
