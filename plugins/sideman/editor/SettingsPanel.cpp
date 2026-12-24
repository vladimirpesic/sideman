#include "editor/Regions.h"

#include "Preferences.h"
#include "common/EngineLauncher.h"
#include "common/Json.h"
#include "ui/Format.h"
#include "ui/Strings.h"
#include "ui/Toggle.h"

#include <sideman/Product.h>

#include <array>
#include <cmath>
#include <optional>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

namespace copy = strings::settings;

constexpr int padding = 16;
constexpr int headerHeight = 48;
constexpr int rowHeight = 30;
constexpr int textHeight = 20;
constexpr int sectionGap = 18;
constexpr int comboHeight = 28;
constexpr double bytesPerGibibyte = 1024.0 * 1024.0 * 1024.0;
constexpr std::array<int, 9> memoryChoices{4, 6, 8, 12, 16, 24, 32, 48, 64}; // GB, up to the computer's memory

juce::String qualityName(const std::string& quality)
{
    if (quality == "draft")
        return utf8(strings::editor::draft);
    if (quality == "best")
        return utf8(strings::editor::best);
    return utf8(strings::editor::good);
}

juce::String withBody(const char* title, const char* body)
{
    return utf8(title) + "\n" + utf8(body);
}

// A component's status in Settings (UX_SPEC §6.13).
juce::String statusText(const ModelSetup::Component& component, const ModelSetup& setup)
{
    if (component.status == "ready")
        return utf8(copy::statusReady);
    if (component.status == "downloading")
        return utf8(copy::statusDownloading).replace("{percent}", ui::percentText(setup.progress().fraction()));
    if (component.status == "paused")
        return utf8(copy::statusPaused);
    if (component.status == "verifying")
        return utf8(copy::statusChecking);
    if (component.status == "corrupt")
        return utf8(copy::statusDamaged);
    return utf8(copy::statusMissing);
}
} // namespace

// The panel's scrolling content: one control or line of text per row, with section headings.
class SettingsPanel::Body final
    : public juce::Component
    , private juce::ChangeListener
{
public:
    Body(ModelSetup& modelSetup, SidemanCore& sidemanCore, Session& songSession, ui::Toast& toasts)
        : setup(modelSetup)
        , core(sidemanCore)
        , session(songSession)
        , toast(toasts)
        , showFolder(ui::SidemanButton::Kind::text, utf8(strings::common::showInFolder))
        , notesAuto(utf8(copy::notesAuto))
        , midiTiming(utf8(copy::midiTiming), {utf8(copy::asPlayed), utf8(copy::quantised)},
                     ui::SegmentedControl::Size::small)
        , pitchBends(utf8(copy::pitchBends))
        , autoSelect(utf8(copy::autoSelect))
        , embed(utf8(copy::embed))
        , theme(utf8(copy::theme), {utf8(copy::dark), utf8(copy::light), utf8(copy::matchSystem)},
                ui::SegmentedControl::Size::small)
        , motion(utf8(copy::reduceMotion), {utf8(copy::matchSystem), utf8(copy::on), utf8(copy::off)},
                 ui::SegmentedControl::Size::small)
        , tips(utf8(copy::tips))
        , guide(ui::SidemanButton::Kind::text, utf8(strings::guide::title))
        , tour(ui::SidemanButton::Kind::text, utf8(copy::tour))
        , userGuide(ui::SidemanButton::Kind::text, utf8(copy::userGuide))
        , licences(ui::SidemanButton::Kind::text, utf8(copy::licences))
        , diagnostics(ui::SidemanButton::Kind::text, utf8(copy::diagnostics))
    {
        showFolder.setTooltip(withBody(strings::common::showInFolder, copy::showFolderBody));
        showFolder.onClick = [this]
        {
            if (setup.report())
                juce::File(juce::String(setup.report()->folder)).revealToUser();
        };
        device.setTooltip(withBody(copy::device, copy::deviceBody));
        quality.setTooltip(withBody(copy::defaultQuality, copy::defaultQualityBody));
        memory.setTooltip(withBody(copy::memory, copy::memoryBody));
        device.onChange = [this]
        {
            sendEngineSettings();
        };
        quality.onChange = [this]
        {
            sendEngineSettings();
        };
        memory.onChange = [this]
        {
            sendEngineSettings();
        };
        notesAuto.setTooltip(withBody(copy::notesAuto, copy::notesAutoBody));
        notesAuto.onChange(
            [this](bool on)
            {
                auto values = preferences->values();
                values.notesAuto = on;
                preferences->set(values);
            });
        midiTiming.setTooltip(withBody(copy::midiTiming, copy::midiTimingBody));
        midiTiming.onChange(
            [this](int index)
            {
                auto values = preferences->values();
                values.midiQuantised = index == 1;
                preferences->set(values);
            });
        pitchBends.setTooltip(withBody(copy::pitchBendsTitle, copy::pitchBendsBody));
        pitchBends.onChange(
            [this](bool on)
            {
                auto values = preferences->values();
                values.pitchBends = on;
                preferences->set(values);
            });
        autoSelect.setTooltip(withBody(copy::autoSelect, copy::autoSelectBody));
        autoSelect.onChange(
            [this](bool on)
            {
                auto values = preferences->values();
                values.autoSelect = on;
                preferences->set(values);
            });
        embed.setTooltip(withBody(copy::embed, copy::embedBody));
        embed.onChange([this](bool on) { session.setEmbedTakes(on); });
        theme.setTooltip(withBody(copy::theme, copy::themeBody));
        theme.onChange(
            [this](int index)
            {
                auto values = preferences->values();
                values.theme = static_cast<Preferences::Theme>(index);
                preferences->set(values);
            });
        motion.setTooltip(withBody(copy::reduceMotion, copy::reduceMotionBody));
        motion.onChange(
            [this](int index)
            {
                auto values = preferences->values();
                values.reduceMotion = static_cast<ui::ReduceMotionSetting>(index);
                preferences->set(values);
            });
        tips.setTooltip(withBody(copy::tips, copy::tipsBody));
        tips.onChange(
            [this](bool on)
            {
                auto values = preferences->values();
                values.tips = on;
                preferences->set(values);
            });
        guide.setTooltip(utf8(strings::guide::title) + "\n" + utf8(strings::guide::settingsBody));
        guide.onClick = [this]
        {
            if (auto* panel = findParentComponentOfClass<SettingsPanel>())
                panel->openGuide();
        };
        tour.setTooltip(utf8(copy::tour));
        tour.onClick = [this]
        {
            // The tour starts again once the panel closes (UX_SPEC §6.13).
            auto values = preferences->values();
            values.tourSeen = false;
            values.tips = true;
            preferences->set(values);
            if (auto* panel = findParentComponentOfClass<SettingsPanel>())
                panel->requestClose();
        };
        userGuide.setTooltip(withBody(copy::userGuide, copy::userGuideBody));
        userGuide.onClick = [this]
        {
            // The guide installed with Sideman, never a web address (UX_SPEC D14).
            const auto document = documentInPluginPackage(
                juce::File::getSpecialLocation(juce::File::currentExecutableFile), "USER_GUIDE.md");
            if (!document.existsAsFile() || !document.startAsProcess())
                toast.show(utf8(copy::licencesMissing).replace("{document}", utf8(copy::userGuide)));
        };
        licences.setTooltip(withBody(copy::licences, copy::licencesBody));
        licences.onClick = [this]
        {
            openLicences();
        };
        diagnostics.setTooltip(withBody(copy::diagnostics, copy::diagnosticsBody));
        diagnostics.onClick = [this]
        {
            copyDiagnostics();
        };
        for (auto* component : std::initializer_list<juce::Component*>{
                 &showFolder, &device, &quality, &memory, &notesAuto, &midiTiming, &pitchBends, &autoSelect, &embed,
                 &theme, &motion, &tips, &guide, &tour, &userGuide, &licences, &diagnostics})
            addAndMakeVisible(component);
        setup.changes().addChangeListener(this);
        session.changes().addChangeListener(this);
        preferences->changes().addChangeListener(this);
        update();
    }

    ~Body() override
    {
        setup.changes().removeChangeListener(this);
        session.changes().removeChangeListener(this);
        preferences->changes().removeChangeListener(this);
    }

    Body(const Body&) = delete;
    Body& operator=(const Body&) = delete;
    Body(Body&&) = delete;
    Body& operator=(Body&&) = delete;

    // The engine's settings and the computer's devices, from the engine.
    void refresh()
    {
        setup.refresh();
        core.get("/v1/system",
                 [this, safe = juce::Component::SafePointer<Body>(this)](Result<std::string> system)
                 {
                     if (safe.getComponent() == nullptr || !system.ok())
                         return;
                     systemJson = std::move(system).value();
                     core.get("/v1/settings",
                              [this, safe](Result<std::string> settings)
                              {
                                  if (safe.getComponent() == nullptr || !settings.ok())
                                      return;
                                  settingsJson = std::move(settings).value();
                                  fillEngineChoices();
                              });
                 });
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        const juce::Font heading(look.typography().font(ui::tokens::type::sectionHeading));
        const juce::Font caption(look.typography().font(ui::tokens::type::caption));
        for (const auto& line : lines)
        {
            g.setColour(line.heading ? palette.textSecondary : palette.textPrimary);
            g.setFont(line.heading ? heading : caption);
            g.drawText(line.heading ? line.text.toUpperCase() : line.text, line.area, juce::Justification::centredLeft,
                       true);
        }
    }

    // Lays out the rows; returns the height they need.
    int layout(int rowWidth)
    {
        lines.clear();
        componentButtons.clear();
        int y = 0;
        const auto text = [&](const juce::String& copyText, bool heading = false)
        {
            if (heading && y > 0)
                y += sectionGap;
            lines.push_back({.text = copyText, .area = {0, y, rowWidth, textHeight}, .heading = heading});
            y += textHeight + 4;
        };
        const auto control = [&](juce::Component& component, int height, const char* label = nullptr)
        {
            if (label != nullptr)
                text(utf8(label));
            component.setBounds(0, y, rowWidth, height);
            y += height + 6;
        };

        text(utf8(copy::sectionEngine), true);
        showFolder.setVisible(setup.report().has_value()); // the folder is known once the engine has reported it
        if (const auto& report = setup.report())
        {
            text(utf8(copy::folder).replace("{path}", juce::String(report->folder)));
            showFolder.setBounds(0, y, showFolder.idealWidth(), showFolder.idealHeight());
            y += showFolder.idealHeight() + 4;
            auto components = report->needed;
            if (report->sketch)
                components.push_back(*report->sketch);
            for (const auto& component : components)
                componentRow(component, rowWidth, y);
            text(utf8(copy::total).replace("{size}", ui::sizeText(report->totalOnDiskBytes)));
        }
        text(utf8(copy::sectionPerformance), true);
        control(device, comboHeight, copy::device);
        control(quality, comboHeight, copy::defaultQuality);
        control(memory, comboHeight, copy::memory);
        text(utf8(copy::sectionNotes), true);
        control(notesAuto, rowHeight);
        control(midiTiming, midiTiming.idealHeight(), copy::midiTiming);
        control(pitchBends, rowHeight);
        text(utf8(copy::sectionTakes), true);
        control(autoSelect, rowHeight);
        control(embed, rowHeight);
        text(utf8(copy::sectionAppearance), true);
        control(theme, theme.idealHeight(), copy::theme);
        control(motion, motion.idealHeight(), copy::reduceMotion);
        text(utf8(copy::sectionHelp), true);
        control(tips, rowHeight);
        guide.setBounds(0, y, guide.idealWidth(), guide.idealHeight());
        y += guide.idealHeight() + 4;
        tour.setBounds(0, y, tour.idealWidth(), tour.idealHeight());
        y += tour.idealHeight() + 4;
        userGuide.setBounds(0, y, userGuide.idealWidth(), userGuide.idealHeight());
        y += userGuide.idealHeight() + 4;
        text(utf8(copy::sectionAbout), true);
        text(utf8(copy::version).replace("{version}", juce::String(product::version)));
        licences.setBounds(0, y, licences.idealWidth(), licences.idealHeight());
        y += licences.idealHeight() + 4;
        diagnostics.setBounds(0, y, diagnostics.idealWidth(), diagnostics.idealHeight());
        y += diagnostics.idealHeight() + padding;
        repaint();
        return y;
    }

private:
    struct Line
    {
        juce::String text;
        juce::Rectangle<int> area;
        bool heading = false;
    };

    void changeListenerCallback(juce::ChangeBroadcaster* /*source*/) override { update(); }

    void update()
    {
        const auto& values = preferences->values();
        notesAuto.setOn(values.notesAuto, juce::dontSendNotification);
        midiTiming.setSelected(values.midiQuantised ? 1 : 0, juce::dontSendNotification);
        pitchBends.setOn(values.pitchBends, juce::dontSendNotification);
        autoSelect.setOn(values.autoSelect, juce::dontSendNotification);
        embed.setOn(session.embedsTakes(), juce::dontSendNotification);
        theme.setSelected(static_cast<int>(values.theme), juce::dontSendNotification);
        motion.setSelected(static_cast<int>(values.reduceMotion), juce::dontSendNotification);
        tips.setOn(values.tips, juce::dontSendNotification);
        if (auto* panel = findParentComponentOfClass<SettingsPanel>())
            panel->resized();
    }

    // One component: "Core · 1.2 GB · Ready", with Download or Repair when it needs one.
    void componentRow(const ModelSetup::Component& component, int rowWidth, int& y)
    {
        lines.push_back({.text = utf8(copy::componentRow)
                                     .replace("{component}", juce::String(component.name))
                                     .replace("{size}", ui::sizeText(component.sizeBytes))
                                     .replace("{status}", statusText(component, setup)),
                         .area = {0, y, rowWidth, rowHeight}});
        const bool missing = component.status == "missing";
        if (missing || component.status == "corrupt")
        {
            const auto size = ui::sizeText(component.sizeBytes - component.onDiskBytes);
            auto& button = *componentButtons.emplace_back(std::make_unique<ui::SidemanButton>(
                ui::SidemanButton::Kind::text,
                missing ? utf8(copy::componentDownload).replace("{size}", size) : utf8(copy::componentRepair)));
            button.setSmall(true);
            button.setTooltip(missing ? utf8(copy::componentDownload).replace("{size}", size) + "\n"
                                            + utf8(copy::downloadBody).replace("{size}", size)
                                      : withBody(copy::componentRepair, copy::repairBody));
            button.onClick = [this, id = component.id]
            {
                setup.downloadComponent(id);
            };
            button.setBounds(rowWidth - button.idealWidth(), y, button.idealWidth(), rowHeight);
            addAndMakeVisible(button);
        }
        else if (component.status == "ready" && component.onDiskBytes > 0)
        {
            const auto size = ui::sizeText(component.onDiskBytes);
            const auto name = juce::String(component.name);
            auto& button = *componentButtons.emplace_back(
                std::make_unique<ui::SidemanButton>(ui::SidemanButton::Kind::text, utf8(copy::componentDelete)));
            button.setSmall(true);
            button.setTooltip(utf8(copy::deleteTitle).replace("{component}", name) + "\n"
                              + utf8(copy::deleteBody).replace("{size}", size));
            button.onClick = [this, id = component.id, name, size]
            {
                confirmDelete(id, name, size);
            };
            button.setBounds(rowWidth - button.idealWidth(), y, button.idealWidth(), rowHeight);
            addAndMakeVisible(button);
        }
        y += rowHeight;
    }

    // Delete {component} ({size})? [Delete] [Cancel] (UX_SPEC §6.13), then the toast with the space freed.
    void confirmDelete(const std::string& id, const juce::String& name, const juce::String& size)
    {
        const auto options =
            juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle(utf8(copy::deleteTitle).replace("{component}", name))
                .withMessage(utf8(copy::deleteConfirm).replace("{component}", name).replace("{size}", size))
                .withButton(utf8(copy::componentDelete), 1)
                .withButton(utf8(strings::editor::cancel), 0)
                .withAssociatedComponent(this);
        juce::AlertWindow::showAsync(options,
                                     [this, id, name, safe = juce::Component::SafePointer<Body>(this)](int result)
                                     {
                                         if (safe.getComponent() == nullptr || result != 1)
                                             return;
                                         setup.deleteComponent(id, [this, name, safe](const Result<std::int64_t>& freed)
                                                               { deleted(safe, name, freed); });
                                     });
    }

    void deleted(const juce::Component::SafePointer<Body>& safe, const juce::String& name,
                 const Result<std::int64_t>& freed)
    {
        if (safe.getComponent() == nullptr)
            return;
        if (freed.ok())
            toast.show(utf8(copy::componentDeleted)
                           .replace("{component}", name)
                           .replace("{size}", ui::sizeText(freed.value())));
        else if (freed.error().code == "jobs_running")
            toast.show(utf8(copy::deleteWhileWriting).replace("{component}", name));
        else
            toast.show(utf8(copy::deleteFailed).replace("{component}", name));
    }

    // Device, Default quality and Memory budget from GET /v1/system and GET /v1/settings.
    void fillEngineChoices()
    {
        const auto system = json::Document::parse(systemJson);
        const auto settings = json::Document::parse(settingsJson);
        if (!system.ok() || !settings.ok())
            return;
        const auto hardware = system.value().root()["hardware"];
        const auto current = settings.value().root();
        device.clear(juce::dontSendNotification);
        deviceIds.clear();
        device.addItem(utf8(copy::deviceAuto), 1);
        deviceIds.emplace_back("auto", std::nullopt);
        device.addItem(utf8(copy::deviceCpu), 2);
        deviceIds.emplace_back("cpu", std::nullopt);
        const auto gpus = hardware["gpus"];
        for (std::size_t i = 0; i < gpus.size(); ++i)
        {
            const auto name = juce::String(gpus.at(i)["name"].asString().value_or(""));
            const bool integrated = gpus.at(i)["kind"].asString() == "integrated";
            device.addItem(integrated ? utf8(copy::deviceIntegrated).replace("{name}", name) : name,
                           static_cast<int>(deviceIds.size()) + 1);
            deviceIds.emplace_back("gpu", gpus.at(i)["id"].asString());
        }
        const auto chosenDevice = current["device"].asString().value_or("auto");
        const auto chosenGpu = current["gpu_id"].asString();
        for (std::size_t i = 0; i < deviceIds.size(); ++i)
        {
            if (deviceIds[i].first == chosenDevice && (chosenDevice != "gpu" || deviceIds[i].second == chosenGpu))
                device.setSelectedId(static_cast<int>(i) + 1, juce::dontSendNotification);
        }

        const auto tier = system.value().root()["selection"]["default_quality"].asString().value_or("good");
        quality.clear(juce::dontSendNotification);
        quality.addItem(utf8(copy::qualityRecommended).replace("{quality}", qualityName(tier)), 1);
        quality.addItem(utf8(strings::editor::draft), 2);
        quality.addItem(utf8(strings::editor::good), 3);
        quality.addItem(utf8(strings::editor::best), 4);
        const std::array<const char*, 3> qualities{"draft", "good", "best"};
        quality.setSelectedId(1, juce::dontSendNotification);
        for (std::size_t i = 0; i < qualities.size(); ++i)
        {
            if (current["default_quality"].asString() == qualities.at(i))
                quality.setSelectedId(static_cast<int>(i) + 2, juce::dontSendNotification);
        }

        const auto installed = static_cast<double>(hardware["memory_total_bytes"].asInt64().value_or(0));
        memory.clear(juce::dontSendNotification);
        memory.addItem(utf8(copy::memoryAuto), 1);
        memory.setSelectedId(1, juce::dontSendNotification);
        const auto budget = current["memory_budget_gb"].asNumber();
        for (std::size_t i = 0; i < memoryChoices.size(); ++i)
        {
            if (memoryChoices.at(i) * bytesPerGibibyte > installed)
                break;
            memory.addItem(juce::String(memoryChoices.at(i)) + " GB", static_cast<int>(i) + 2);
            if (budget && std::abs(*budget - memoryChoices.at(i)) < 0.5)
                memory.setSelectedId(static_cast<int>(i) + 2, juce::dontSendNotification);
        }
    }

    // PUT /v1/settings with the panel's choices over what the engine reported.
    void sendEngineSettings()
    {
        const auto settings = json::Document::parse(settingsJson);
        if (!settings.ok())
            return;
        const auto current = settings.value().root();
        const json::Writer writer;
        auto root = writer.root();
        root.set("version", 1);
        const auto deviceIndex = static_cast<std::size_t>(std::max(0, device.getSelectedId() - 1));
        if (deviceIndex < deviceIds.size())
        {
            const auto& [kind, gpu] = deviceIds[deviceIndex];
            root.set("device", kind);
            if (gpu.has_value())
                root.set("gpu_id", gpu.value_or(""));
            else
                root.setNull("gpu_id");
        }
        const std::array<const char*, 3> qualities{"draft", "good", "best"};
        if (const int chosen = quality.getSelectedId(); chosen >= 2)
            root.set("default_quality", qualities.at(static_cast<std::size_t>(chosen - 2)));
        else
            root.setNull("default_quality");
        if (const int chosen = memory.getSelectedId(); chosen >= 2)
            root.set("memory_budget_gb", memoryChoices.at(static_cast<std::size_t>(chosen - 2)));
        else
            root.setNull("memory_budget_gb");
        root.set("cache_limit_gb", current["cache_limit_gb"].asNumber().value_or(defaultCacheLimitGb));
        root.setObject("timeouts")
            .set("idle_shutdown_s", current["timeouts"]["idle_shutdown_s"].asInt64().value_or(defaultIdleSeconds));
        core.put("/v1/settings", writer.toString(),
                 [this, safe = juce::Component::SafePointer<Body>(this)](Result<std::string> answer)
                 {
                     if (safe.getComponent() != nullptr && answer.ok())
                         settingsJson = std::move(answer).value();
                 });
    }

    void openLicences()
    {
        const auto notices = noticesInPluginPackage(juce::File::getSpecialLocation(juce::File::currentExecutableFile));
        if (!notices.existsAsFile() || !notices.startAsProcess())
            toast.show(utf8(copy::licencesMissing).replace("{document}", utf8(copy::licences)));
    }

    // Technical details for support: versions, the computer, the engine and its files (never the user's text).
    void copyDiagnostics()
    {
        juce::StringArray details;
        details.add(juce::String(product::name) + " " + juce::String(product::version));
        details.add(juce::SystemStats::getOperatingSystemName() + " " + juce::SystemStats::getCpuModel() + ", "
                    + juce::String(juce::SystemStats::getMemorySizeInMegabytes()) + " MB");
        const auto status = core.engineStatus();
        details.add("Engine: " + juce::String(static_cast<int>(status.state)) + " " + juce::String(status.errorCode)
                    + " " + juce::String(status.activeDevice.value_or("")));
        if (const auto& report = setup.report())
        {
            details.add("Folder: " + juce::String(report->folder) + ", free " + ui::sizeText(report->freeBytes));
            for (const auto& component : report->needed)
                details.add(juce::String(component.name) + ": " + juce::String(component.status));
        }
        if (const auto locations = StorageLocations::resolve(processEnvironment()); locations.ok())
            details.add("Logs: " + locations.value().logsDirectory().getFullPathName());
        juce::SystemClipboard::copyTextToClipboard(details.joinIntoString("\n"));
        toast.show(utf8(copy::diagnosticsCopied));
    }

    static constexpr double defaultCacheLimitGb = 20.0;
    static constexpr std::int64_t defaultIdleSeconds = 600;

    ModelSetup& setup;
    SidemanCore& core;
    Session& session;
    ui::Toast& toast;
    juce::SharedResourcePointer<Preferences> preferences;
    ui::SidemanButton showFolder;
    std::vector<std::unique_ptr<ui::SidemanButton>> componentButtons;
    juce::ComboBox device;
    juce::ComboBox quality;
    juce::ComboBox memory;
    ui::Toggle notesAuto;
    ui::SegmentedControl midiTiming;
    ui::Toggle pitchBends;
    ui::Toggle autoSelect;
    ui::Toggle embed;
    ui::SegmentedControl theme;
    ui::SegmentedControl motion;
    ui::Toggle tips;
    ui::SidemanButton guide;
    ui::SidemanButton tour;
    ui::SidemanButton userGuide;
    ui::SidemanButton licences;
    ui::SidemanButton diagnostics;
    std::vector<std::pair<std::string, std::optional<std::string>>> deviceIds; // device and GPU per item
    std::string systemJson;
    std::string settingsJson;
    std::vector<Line> lines;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

SettingsPanel::SettingsPanel(ModelSetup& modelSetup, SidemanCore& sidemanCore, Session& songSession, ui::Toast& toasts)
    : setup(modelSetup)
    , body(std::make_unique<Body>(modelSetup, sidemanCore, songSession, toasts))
    , close(ui::SidemanButton::Kind::icon, utf8(strings::common::close), ui::tokens::icons::close)
{
    setTitle(utf8(copy::title));
    close.setTooltip(utf8(strings::common::close));
    viewport.setViewedComponent(body.get(), false);
    viewport.setScrollBarsShown(true, false);
    viewport.setWantsKeyboardFocus(false); // the panel's controls take the focus, not its scrolling area
    close.onClick = [this]
    {
        if (closed)
            closed();
    };
    addAndMakeVisible(viewport);
    addAndMakeVisible(close);
    setup.changes().addChangeListener(this);
}

SettingsPanel::~SettingsPanel()
{
    setup.changes().removeChangeListener(this);
}

void SettingsPanel::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    resized(); // the components' rows follow the download
}

void SettingsPanel::focusClose()
{
    if (close.isShowing())
        close.grabKeyboardFocus();
}

void SettingsPanel::refresh()
{
    body->refresh();
    resized();
}

void SettingsPanel::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    g.setColour(palette.surface1.withAlpha(1.0f));
    g.fillRect(getLocalBounds());
    g.setColour(palette.hairline);
    g.fillRect(getLocalBounds().withWidth(1));
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::heading)));
    g.drawText(utf8(copy::title), getLocalBounds().removeFromTop(headerHeight).reduced(padding, 0),
               juce::Justification::centredLeft);
}

void SettingsPanel::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(headerHeight);
    close.setBounds(header.removeFromRight(close.idealWidth() + padding)
                        .withSizeKeepingCentre(close.idealWidth(), close.idealHeight()));
    viewport.setBounds(area.reduced(padding, 0));
    const int contentWidth = viewport.getWidth() - viewport.getScrollBarThickness();
    body->setSize(contentWidth, body->layout(contentWidth));
}

void SettingsPanel::requestClose()
{
    if (closed)
        closed();
}

void SettingsPanel::openGuide()
{
    if (guideOpener)
        guideOpener();
}

bool SettingsPanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && closed)
    {
        closed();
        return true;
    }
    return false;
}
} // namespace sideman
