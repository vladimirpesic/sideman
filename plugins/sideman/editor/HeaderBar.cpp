#include "editor/Regions.h"

#include "ui/Format.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/Strings.h"
#include "ui/TooltipText.h"

#include <sideman/Product.h>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int chipPadding = 30;
constexpr float chipHeight = 26.0f;
constexpr int nameWidth = 160;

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

namespace
{
// The engine popover (UX_SPEC §6.1.5): the status, where it runs, the error when it stopped, Restart engine and the
// way to the sound engine's settings.
class EnginePopover final : public juce::Component
{
public:
    EnginePopover(juce::String statusText, juce::String deviceText, juce::String errorText,
                  std::function<void()> onRestart, std::function<void()> onSettings)
        : status(std::move(statusText))
        , device(std::move(deviceText))
        , error(std::move(errorText))
        , restart(ui::SidemanButton::Kind::secondary, utf8(strings::engine::restart), ui::tokens::icons::restart)
        , settings(ui::SidemanButton::Kind::text, utf8(strings::engine::openSettings))
    {
        restart.setTooltip(ui::tooltipText(strings::tips::restart));
        restart.onClick = [this, onRestart = std::move(onRestart)]
        {
            onRestart();
            close();
        };
        settings.onClick = [this, onSettings = std::move(onSettings)]
        {
            onSettings();
            close();
        };
        addAndMakeVisible(restart);
        addAndMakeVisible(settings);
        setSize(popoverWidth, error.isEmpty() ? popoverHeight : popoverHeight + errorHeight);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        auto area = getLocalBounds().reduced(padding);
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(utf8(strings::engine::statusTitle), area.removeFromTop(lineHeight),
                   juce::Justification::centredLeft);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(status, area.removeFromTop(lineHeight), juce::Justification::centredLeft);
        g.setColour(look.palette().textSecondary);
        if (device.isNotEmpty())
            g.drawText(device, area.removeFromTop(lineHeight), juce::Justification::centredLeft);
        if (error.isNotEmpty())
        {
            g.setColour(look.palette().danger);
            g.drawFittedText(error, area.removeFromTop(errorHeight), juce::Justification::topLeft, 3, 1.0f);
        }
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced(padding).removeFromBottom(restart.idealHeight());
        restart.setBounds(row.removeFromLeft(restart.idealWidth()));
        settings.setBounds(row.removeFromRight(settings.idealWidth()));
    }

private:
    static constexpr int popoverWidth = 340;
    static constexpr int popoverHeight = 126;
    static constexpr int errorHeight = 54;
    static constexpr int padding = 14;
    static constexpr int lineHeight = 20;

    void close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    juce::String status;
    juce::String device;
    juce::String error;
    ui::SidemanButton restart;
    ui::SidemanButton settings;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The copy of an engine that could not start or stopped answering (UX_SPEC §9.4).
juce::String engineError(const std::string& code)
{
    if (code.empty())
        return {};
    if (code == "engine_missing")
        return utf8(strings::engine::missing);
    if (code == "engine_start_timeout")
        return utf8(strings::engine::startTimeout);
    if (code == "storage_unavailable")
        return utf8(strings::engine::storageUnavailable);
    if (code == "engine_unreachable")
        return utf8(strings::engine::unreachable);
    return utf8(strings::engine::launchFailed);
}
} // namespace

HeaderBar::Chip::Chip(HeaderBar& header)
    : juce::Button(utf8(strings::engine::statusTitle))
    , owner(header)
{
    setTooltip(ui::tooltipText(strings::tips::engine));
    setTitle(utf8(strings::engine::statusTitle));
}

int HeaderBar::Chip::idealWidth() const
{
    const auto& look = ui::lookOf(*this, &owner.fallbackLook.get());
    const juce::Font font(look.typography().font(ui::tokens::type::caption));
    const auto label = statusOf(owner.core.engineStatus(), owner.setup, look.palette()).first;
    return static_cast<int>(juce::GlyphArrangement::getStringWidth(font, label)) + chipPadding;
}

void HeaderBar::Chip::paintButton(juce::Graphics& g, bool highlighted, bool /*down*/)
{
    const auto& look = ui::lookOf(*this, &owner.fallbackLook.get());
    const auto& palette = look.palette();
    const auto [label, colour] = statusOf(owner.core.engineStatus(), owner.setup, palette);
    auto box = getLocalBounds().toFloat().withSizeKeepingCentre(static_cast<float>(getWidth()), chipHeight);
    g.setColour(highlighted ? palette.surface2.brighter(0.08f) : palette.surface2);
    g.fillRoundedRectangle(box, ui::tokens::radius::small);
    if (hasKeyboardFocus(false))
    {
        g.setColour(palette.accent);
        g.drawRoundedRectangle(box.reduced(1.0f), ui::tokens::radius::small, 2.0f);
    }
    g.setColour(colour);
    g.fillEllipse(juce::Rectangle<float>(8.0f, 8.0f).withCentre({box.getX() + 12.0f, box.getCentreY()}));
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
    g.drawText(label, box.withTrimmedLeft(22.0f), juce::Justification::centredLeft);
}

HeaderBar::HeaderBar(SidemanCore& sidemanCore, ModelSetup& modelSetup)
    : core(sidemanCore)
    , setup(modelSetup)
    , chip(*this)
    , restart(ui::SidemanButton::Kind::text, utf8(strings::engine::restart))
    , settings(ui::SidemanButton::Kind::icon, utf8(strings::settings::open), ui::tokens::icons::settings)
{
    settings.setTooltip(ui::tooltipText(strings::tips::settings));
    settings.onClick = [this]
    {
        if (settingsPressed)
            settingsPressed();
    };
    chip.onClick = [this]
    {
        showEnginePopover();
    };
    addAndMakeVisible(chip);
    addAndMakeVisible(settings);
    restart.setTooltip(ui::tooltipText(strings::tips::restart));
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
    resized();
    repaint();
}

void HeaderBar::showEnginePopover()
{
    const auto status = core.engineStatus();
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    juce::String device;
    if (const auto& report = setup.report(); report && status.state == SidemanCore::EngineState::ready)
    {
        device = utf8(report->onGraphicsCard ? strings::engine::runsOnGpu : strings::engine::runsOnCpu)
                     .replace("{name}", report->onGraphicsCard ? juce::String(report->deviceName)
                                                               : juce::SystemStats::getCpuModel().trim());
    }
    auto popover = std::make_unique<EnginePopover>(
        statusOf(status, setup, look.palette()).first, device,
        status.state == SidemanCore::EngineState::failed ? engineError(status.errorCode) : juce::String(),
        [this] { core.restartEngine(); },
        [this]
        {
            if (settingsPressed)
                settingsPressed();
        });
    juce::CallOutBox::launchAsynchronously(std::move(popover), chip.getScreenBounds(), nullptr);
}

void HeaderBar::focusSettings()
{
    if (settings.isShowing())
        settings.grabKeyboardFocus();
}

void HeaderBar::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    auto area = getLocalBounds().reduced(static_cast<int>(ui::tokens::spacing::l), 0);
    // The mark: three bars on an accent tile (the prototype's 20 × 20 drawing), then the name.
    constexpr float markSize = 20.0f;
    const auto tile =
        area.removeFromLeft(static_cast<int>(markSize)).toFloat().withSizeKeepingCentre(markSize, markSize);
    g.setColour(palette.accentFill);
    g.fillRoundedRectangle(tile, 6.0f);
    juce::Path bars;
    const auto x = tile.getX();
    const auto y = tile.getY();
    bars.startNewSubPath(x + 6.0f, y + 12.5f);
    bars.lineTo(x + 6.0f, y + 7.5f);
    bars.startNewSubPath(x + 10.0f, y + 15.0f);
    bars.lineTo(x + 10.0f, y + 5.0f);
    bars.startNewSubPath(x + 14.0f, y + 12.5f);
    bars.lineTo(x + 14.0f, y + 7.5f);
    g.setColour(palette.onAccent);
    g.strokePath(bars, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    area.removeFromLeft(static_cast<int>(ui::tokens::spacing::s));
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::title)));
    g.drawText(juce::String(product::name), area.removeFromLeft(nameWidth), juce::Justification::centredLeft);
}

void HeaderBar::resized()
{
    const int gap = static_cast<int>(ui::tokens::spacing::s);
    int right = getWidth() - static_cast<int>(ui::tokens::spacing::l);
    settings.setBounds(right - settings.idealWidth(), (getHeight() - settings.idealHeight()) / 2, settings.idealWidth(),
                       settings.idealHeight());
    right = settings.getX() - gap;
    if (restart.isVisible())
    {
        restart.setBounds(right - restart.idealWidth(), (getHeight() - restart.idealHeight()) / 2, restart.idealWidth(),
                          restart.idealHeight());
        right = restart.getX() - gap;
    }
    const int width = chip.idealWidth();
    chip.setBounds(right - width, 0, width, getHeight());
}
} // namespace sideman
