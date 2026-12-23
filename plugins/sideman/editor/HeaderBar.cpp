#include "editor/Regions.h"

#include "ui/Format.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/Strings.h"

#include <sideman/Product.h>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

// The status chip's copy and dot colour (UX_SPEC §5.1): the engine's files first, once the engine has said.
std::pair<juce::String, juce::Colour> statusOf(const SidemanCore::EngineStatus& status, const ModelSetup& setup,
                                               const ui::Palette& palette)
{
    using State = SidemanCore::EngineState;
    using Setup = ModelSetup::State;
    if (status.state == State::ready)
    {
        switch (setup.state())
        {
        case Setup::missing:
        case Setup::postponed:
        case Setup::failed:
            return {utf8(strings::engine::filesNeeded), palette.warning};
        case Setup::downloading:
        case Setup::paused:
        case Setup::checking:
            return {
                utf8(strings::engine::downloading).replace("{percent}", ui::percentText(setup.progress().fraction())),
                palette.accent};
        case Setup::unknown:
        case Setup::ready:
            break;
        }
    }
    switch (status.state)
    {
    case State::notStarted:
        return {utf8(strings::engine::notStarted), palette.textSecondary};
    case State::starting:
        return {utf8(strings::engine::starting), palette.textSecondary};
    case State::restarting:
        return {utf8(strings::engine::restarting), palette.textSecondary};
    case State::ready:
    {
        const bool gpu = status.activeDevice.has_value() && *status.activeDevice != "CPU";
        // Before any model is loaded the engine names no device: the chip says "Engine ready".
        if (!status.activeDevice.has_value())
            return {utf8(strings::engine::ready), palette.success};
        return {
            utf8(strings::engine::readyOn).replace("{device}", utf8(gpu ? strings::engine::gpu : strings::engine::cpu)),
            palette.success};
    }
    case State::failed:
        break;
    }
    return {utf8(strings::engine::stopped), palette.danger};
}
} // namespace

HeaderBar::HeaderBar(SidemanCore& sidemanCore, ModelSetup& modelSetup)
    : core(sidemanCore)
    , setup(modelSetup)
    , restart(ui::SidemanButton::Kind::text, utf8(strings::engine::restart))
    , settings(ui::SidemanButton::Kind::icon, utf8(strings::settings::open), ui::tokens::icons::settings)
{
    settings.onClick = [this]
    {
        if (settingsPressed)
            settingsPressed();
    };
    addAndMakeVisible(settings);
    restart.setTooltip(utf8(strings::engine::restart) + "\n" + utf8(strings::engine::restartDescription));
    restart.onClick = [this]
    {
        core.restartEngine();
    };
    addChildComponent(restart);
    core.statusBroadcaster().addChangeListener(this);
    setup.changes().addChangeListener(this);
    changeListenerCallback(nullptr);
}

HeaderBar::~HeaderBar()
{
    core.statusBroadcaster().removeChangeListener(this);
    setup.changes().removeChangeListener(this);
}

void HeaderBar::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    restart.setVisible(core.engineStatus().state == SidemanCore::EngineState::failed);
    repaint();
}

void HeaderBar::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    auto area = getLocalBounds().reduced(static_cast<int>(ui::tokens::spacing::l), 0);
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::title)));
    g.drawText(juce::String(product::name), area.removeFromLeft(160), juce::Justification::centredLeft);

    const auto [text, colour] = statusOf(core.engineStatus(), setup, palette);
    const juce::Font font(look.typography().font(ui::tokens::type::caption));
    area.removeFromRight(settings.getWidth() + static_cast<int>(ui::tokens::spacing::s));
    if (restart.isVisible())
        area.removeFromRight(restart.getWidth() + static_cast<int>(ui::tokens::spacing::s));
    const auto width = static_cast<int>(juce::GlyphArrangement::getStringWidth(font, text)) + 30;
    auto chip = area.removeFromRight(width).withSizeKeepingCentre(width, 26).toFloat();
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(chip, ui::tokens::radius::small);
    g.setColour(colour);
    g.fillEllipse(juce::Rectangle<float>(8.0f, 8.0f).withCentre({chip.getX() + 12.0f, chip.getCentreY()}));
    g.setColour(palette.textPrimary);
    g.setFont(font);
    g.drawText(text, chip.withTrimmedLeft(22.0f), juce::Justification::centredLeft);
}

void HeaderBar::resized()
{
    const int right = getWidth() - static_cast<int>(ui::tokens::spacing::l);
    settings.setBounds(right - settings.idealWidth(), (getHeight() - settings.idealHeight()) / 2, settings.idealWidth(),
                       settings.idealHeight());
    const auto width = restart.idealWidth();
    restart.setBounds(settings.getX() - static_cast<int>(ui::tokens::spacing::s) - width, (getHeight() - 28) / 2, width,
                      restart.idealHeight());
}
} // namespace sideman
