#include "SidemanEditor.h"

#include "SidemanProcessor.h"
#include "ui/Strings.h"

#include <sideman/Product.h>

namespace sideman
{
namespace
{
constexpr int editorWidth = 560;
constexpr int editorHeight = 200;
constexpr int margin = 24;
constexpr int dotSize = 10;
constexpr float titleFontHeight = 22.0f;
constexpr float statusFontHeight = 15.0f;

// Copy in Strings.h is UTF-8.
juce::String text(const char* utf8)
{
    return juce::String::fromUTF8(utf8);
}

// Plain-language copy for an engine status (plan §5.8): engine error codes are mapped here, never shown verbatim.
juce::String describe(const SidemanCore::EngineStatus& status)
{
    using State = SidemanCore::EngineState;
    switch (status.state)
    {
    case State::notStarted:
        return text(strings::engine::notStarted);
    case State::starting:
        return text(strings::engine::starting);
    case State::restarting:
        return text(strings::engine::restarting);
    case State::ready:
        return text(strings::engine::ready)
               + (status.activeDevice.has_value() ? text(" · ") + *status.activeDevice : "");
    case State::failed:
        if (status.errorCode == "engine_missing")
            return text(strings::engine::missing);
        if (status.errorCode == "engine_start_timeout")
            return text(strings::engine::startTimeout);
        if (status.errorCode == "no_home_directory" || status.errorCode == "invalid_models_dir"
            || status.errorCode == "io_error")
            return text(strings::engine::storageUnavailable);
        if (status.errorCode == "engine_unreachable" || status.errorCode == "unauthorized"
            || status.errorCode == "protocol_mismatch")
            return text(strings::engine::unreachable);
        return text(strings::engine::launchFailed);
    }
    return {};
}

juce::Colour colourFor(SidemanCore::EngineState state, const juce::LookAndFeel& lookAndFeel)
{
    switch (state)
    {
    case SidemanCore::EngineState::ready:
        return juce::Colours::limegreen;
    case SidemanCore::EngineState::failed:
        return juce::Colours::orangered;
    case SidemanCore::EngineState::notStarted:
    case SidemanCore::EngineState::starting:
    case SidemanCore::EngineState::restarting:
        return lookAndFeel.findColour(juce::Label::textColourId).withAlpha(0.5f);
    }
    return lookAndFeel.findColour(juce::Label::textColourId);
}
} // namespace

SidemanEditor::SidemanEditor(SidemanProcessor& owner)
    : juce::AudioProcessorEditor(owner)
    , core(owner.core())
{
    title.setText(product::name, juce::dontSendNotification);
    title.setFont(juce::FontOptions(titleFontHeight, juce::Font::bold));
    title.setTitle(product::name);
    addAndMakeVisible(title);

    statusText.setFont(juce::FontOptions(statusFontHeight));
    statusText.setTitle(text(strings::engine::statusTitle));
    statusText.setJustificationType(juce::Justification::topLeft);
    statusText.setMinimumHorizontalScale(1.0f);
    addAndMakeVisible(statusText);

    restartButton.setButtonText(text(strings::engine::restart));
    restartButton.setTitle(text(strings::engine::restart));
    restartButton.setDescription(text(strings::engine::restartDescription));
    restartButton.onClick = [this]
    {
        core.restartEngine();
    };
    addAndMakeVisible(restartButton);

    setSize(editorWidth, editorHeight);
    core.statusBroadcaster().addChangeListener(this);
    showStatus();
    core.setEngineWatched(true);
}

SidemanEditor::~SidemanEditor()
{
    core.setEngineWatched(false);
    core.statusBroadcaster().removeChangeListener(this);
}

void SidemanEditor::paint(juce::Graphics& g)
{
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
    // The status dot sits beside the first line of the status text.
    const auto size = static_cast<float>(dotSize);
    const auto top = static_cast<float>(statusText.getY()) + ((statusFontHeight - size) / 2.0f) + 2.0f;
    g.setColour(statusColour);
    g.fillEllipse(static_cast<float>(margin), top, size, size);
}

void SidemanEditor::resized()
{
    auto area = getLocalBounds().reduced(margin);
    title.setBounds(area.removeFromTop(32));
    area.removeFromTop(12);
    restartButton.setBounds(area.removeFromBottom(32).removeFromLeft(160));
    statusText.setBounds(area.withTrimmedLeft(dotSize + 6));
}

void SidemanEditor::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    showStatus();
}

void SidemanEditor::showStatus()
{
    const auto status = core.engineStatus();
    statusText.setText(describe(status), juce::dontSendNotification);
    statusColour = colourFor(status.state, getLookAndFeel());
    restartButton.setEnabled(status.state != SidemanCore::EngineState::starting
                             && status.state != SidemanCore::EngineState::restarting);
    repaint();
}
} // namespace sideman
