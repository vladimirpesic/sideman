#include "editor/Regions.h"

#include "Preferences.h"

#include "common/EngineLauncher.h"

#include "ui/Format.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/Strings.h"
#include "ui/TooltipText.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int gap = 8;
constexpr int stripHeight = 32;

// Keys are shown with the musical symbols ("F♯ minor", "B♭ major", UX_SPEC §1.1); the engine writes "F# minor".
juce::String keyText(const std::string& keyscale)
{
    auto text = juce::String(keyscale);
    if (text.length() > 1 && text[1] == '#')
        text = text.replaceSection(1, 1, juce::String::fromUTF8("\xe2\x99\xaf"));
    else if (text.length() > 1 && text[1] == 'b')
        text = text.replaceSection(1, 1, juce::String::fromUTF8("\xe2\x99\xad"));
    return text;
}

// The key chooser offers major and minor keys only (UX_SPEC §7.6).
constexpr std::array<const char*, 12> majorKeys{"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
constexpr std::array<const char*, 12> minorKeys{"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
constexpr int frameRate = 30;
constexpr int grabCaptionRate = 2; // the caption under Grab follows REAPER's selection and loop
constexpr int hintGap = 6;
constexpr int hintHeight = 16;
constexpr float dotSize = 8.0f;
constexpr double pulsePeriodMs = 1200.0;
constexpr float barHeight = 2.0f;

// A failed download's copy and its fix (UX_SPEC §9.4).
std::pair<juce::String, juce::String> downloadError(const std::string& code, const ModelSetup::Report* report)
{
    namespace copy = strings::errors;
    if (code == "network_unavailable")
        return {utf8(copy::downloadOffline), utf8(strings::download::resume)};
    if (code == "download_failed")
        return {utf8(copy::downloadServer), utf8(strings::download::resume)};
    if (code == "insufficient_space")
    {
        const auto free = report != nullptr ? ui::sizeText(report->freeBytes) : juce::String();
        const auto needed = report != nullptr ? ui::sizeText(report->missingBytes()) : juce::String();
        return {utf8(copy::diskFull).replace("{free}", free).replace("{needed}", needed),
                utf8(strings::common::openFolder)};
    }
    if (code == "models_folder_unwritable" || code == "write_failed")
    {
        return {utf8(copy::folderReadOnly).replace("{path}", report != nullptr ? juce::String(report->folder) : ""),
                utf8(strings::common::showInFolder)};
    }
    if (code == "corrupt_download")
        return {utf8(copy::fileDamaged), utf8(copy::downloadAgain)};
    return {utf8(copy::unknown), utf8(strings::editor::tryAgain)};
}
} // namespace

namespace
{
// The tempo Sideman generates at for a project tempo (the engine's mapping, plan §6.7): doubled below 30 BPM, halved
// above 300.
int generatedTempo(double projectBpm)
{
    auto bpm = static_cast<int>(std::lround(projectBpm));
    while (bpm > 0 && bpm < 30)
        bpm *= 2;
    while (bpm > 300)
        bpm = static_cast<int>(std::lround(bpm / 2.0));
    return bpm;
}

// The metre Sideman plays for a time signature it does not play as written (the engine's mapping, plan §6.7).
std::optional<juce::String> playedMetre(const TimeSignature& signature)
{
    const auto is = [&signature](int numerator, int denominator)
    {
        return signature.numerator == numerator && signature.denominator == denominator;
    };
    if (is(2, 4) || is(2, 2) || is(3, 4) || is(3, 8) || is(9, 8) || is(4, 4) || is(4, 2) || is(12, 8) || is(6, 8)
        || is(6, 4))
        return std::nullopt;
    return juce::String("4/4");
}

// A key in the key chooser: its keynote on a small tile, filled when it is the song's key.
class KeyCell final : public juce::Button
{
public:
    KeyCell(const juce::String& note, const std::string& value, bool selected)
        : juce::Button(note)
        , keyscale(value)
    {
        setToggleState(selected, juce::dontSendNotification);
        setTitle(keyText(value));
        setTooltip(keyText(value) + "\n"
                   + juce::String::fromUTF8(strings::editor::keyChoiceBody).replace("{key}", keyText(value)));
        setWantsKeyboardFocus(true);
    }

    [[nodiscard]] const std::string& value() const noexcept { return keyscale; }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        const auto box = getLocalBounds().toFloat().reduced(0.5f);
        const bool selected = getToggleState();
        auto fill = selected ? palette.accentFill : palette.surface2;
        if (!selected && (highlighted || down))
            fill = fill.brighter(0.08f);
        g.setColour(fill);
        g.fillRoundedRectangle(box, 6.0f);
        if (!selected)
        {
            g.setColour(hasKeyboardFocus(false) ? palette.accent : palette.hairline);
            g.drawRoundedRectangle(box, 6.0f, hasKeyboardFocus(false) ? 2.0f : 1.0f);
        }
        g.setColour(selected ? palette.onAccent : palette.textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred);
    }

private:
    std::string keyscale;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The key chooser (UX_SPEC §6.5): the 12 keynotes in a Major and a Minor row, Let Sideman decide, and the tip for modal
// songs; a choice is the user's (pinned) and closes the popover.
class KeyChooser final : public juce::Component
{
public:
    static constexpr int width = 420;
    static constexpr int padding = 12;
    static constexpr int labelWidth = 52;
    static constexpr int cellHeight = 28;
    static constexpr int cellGap = 3;
    static constexpr int tipHeight = 32;

    KeyChooser(Session& songSession, bool tipsShown)
        : session(songSession)
        , automatic(ui::SidemanButton::Kind::secondary, juce::String::fromUTF8(strings::tips::keyAuto.title))
        , showTip(tipsShown)
    {
        // The keynotes as UX_SPEC §6.5 lists them; each row plays them as its mode's key.
        constexpr std::array<const char*, 12> notes{
            "C", "C\xe2\x99\xaf", "D", "E\xe2\x99\xad", "E", "F", "F\xe2\x99\xaf",
            "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B"};
        const auto& song = session.song();
        for (const auto* mode : {"major", "minor"})
        {
            const auto& values = std::string_view(mode) == "major" ? majorKeys : minorKeys;
            for (std::size_t i = 0; i < notes.size(); ++i)
            {
                const auto value = std::string(values.at(i)) + " " + mode;
                auto& cell = *cells.emplace_back(
                    std::make_unique<KeyCell>(juce::String::fromUTF8(notes.at(i)), value, song.keyscale == value));
                cell.onClick = [this, &cell]
                {
                    choose(cell.value());
                };
                addAndMakeVisible(cell);
            }
        }
        automatic.setSmall(true);
        automatic.setTooltip(ui::tooltipText(strings::tips::keyAuto));
        automatic.onClick = [this]
        {
            choose(std::nullopt);
        };
        addAndMakeVisible(automatic);
        setTitle(juce::String::fromUTF8(strings::tips::key.title));
        setSize(width, padding + (2 * cellHeight) + cellGap + 10 + automatic.idealHeight() + (showTip ? tipHeight : 0)
                           + padding);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::captionStrong)));
        auto area = getLocalBounds().reduced(padding);
        g.drawText(juce::String::fromUTF8(strings::editor::keyMajor),
                   area.removeFromTop(cellHeight).withWidth(labelWidth), juce::Justification::centredLeft);
        area.removeFromTop(cellGap);
        g.drawText(juce::String::fromUTF8(strings::editor::keyMinor),
                   area.removeFromTop(cellHeight).withWidth(labelWidth), juce::Justification::centredLeft);
        if (showTip)
        {
            auto tip = getLocalBounds().reduced(padding).removeFromBottom(tipHeight).withTrimmedTop(8);
            if (auto bulb = ui::icon(ui::tokens::icons::tip, palette.accentText))
                bulb->drawWithin(g, tip.removeFromLeft(14).toFloat().withSizeKeepingCentre(14.0f, 14.0f),
                                 juce::RectanglePlacement::centred, 1.0f);
            tip.removeFromLeft(6);
            g.setColour(palette.accentText);
            g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
            g.drawText(juce::String::fromUTF8(strings::editor::keyModalTip), tip, juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(padding);
        const int cellWidth = (area.getWidth() - labelWidth - (11 * cellGap)) / 12;
        for (std::size_t row = 0; row < 2; ++row)
        {
            auto line = area.removeFromTop(cellHeight).withTrimmedLeft(labelWidth);
            for (std::size_t i = 0; i < 12; ++i)
            {
                cells[(row * 12) + i]->setBounds(line.removeFromLeft(cellWidth));
                line.removeFromLeft(cellGap);
            }
            area.removeFromTop(cellGap);
        }
        area.removeFromTop(10 - cellGap);
        automatic.setBounds(area.removeFromTop(automatic.idealHeight()).withWidth(automatic.idealWidth()));
    }

private:
    void choose(std::optional<std::string> value)
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
        session.setKey(std::move(value));
    }

    Session& session;
    std::vector<std::unique_ptr<KeyCell>> cells;
    ui::SidemanButton automatic;
    bool showTip = true;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// A track in the track picker: a tick box, the track's number and name, and "(muted)" for a muted track.
class TrackRow final : public juce::Button
{
public:
    static constexpr int height = 28;

    explicit TrackRow(const Session::GrabTrack& track)
        : juce::Button(juce::String(track.number) + ". " + juce::String::fromUTF8(track.name.c_str()))
        , guid(track.guid)
        , muted(track.muted)
    {
        setClickingTogglesState(true);
        setToggleState(track.chosen, juce::dontSendNotification);
        setTitle(getButtonText()
                 + (muted ? " " + juce::String::fromUTF8(strings::editor::trackMuted) : juce::String()));
        setTooltip(getTitle());
        setWantsKeyboardFocus(true);
    }

    [[nodiscard]] const std::string& trackGuid() const noexcept { return guid; }

    void paintButton(juce::Graphics& g, bool highlighted, bool /*down*/) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        auto area = getLocalBounds();
        if (highlighted || hasKeyboardFocus(false))
        {
            g.setColour(palette.surface2);
            g.fillRoundedRectangle(area.toFloat(), ui::tokens::radius::small / 2.0f);
        }
        area.removeFromLeft(4);
        const auto box = area.removeFromLeft(14).toFloat().withSizeKeepingCentre(14.0f, 14.0f);
        if (getToggleState())
        {
            g.setColour(palette.accentFill);
            g.fillRoundedRectangle(box, 3.0f);
            if (auto tick = ui::icon(ui::tokens::icons::check, palette.onAccent))
                tick->drawWithin(g, box.reduced(2.0f), juce::RectanglePlacement::centred, 1.0f);
        }
        else
        {
            g.setColour(palette.textSecondary);
            g.drawRoundedRectangle(box.reduced(0.5f), 3.0f, 1.0f);
        }
        area.removeFromLeft(8);
        const juce::Font caption(look.typography().font(ui::tokens::type::caption));
        g.setFont(caption);
        g.setColour(palette.textPrimary);
        const int nameWidth =
            std::min(area.getWidth(),
                     static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(caption, getButtonText()))) + 1);
        g.drawText(getButtonText(), area.removeFromLeft(nameWidth), juce::Justification::centredLeft, true);
        if (muted)
        {
            g.setColour(palette.textSecondary);
            g.drawText(" " + juce::String::fromUTF8(strings::editor::trackMuted), area,
                       juce::Justification::centredLeft, true);
        }
    }

private:
    std::string guid;
    bool muted = false;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The track picker (UX_SPEC §6.2): the project's tracks but Sideman's own, ticked when Grab reads them, and All and
// None; each change is kept with the project at once.
class TrackPicker final : public juce::Component
{
public:
    static constexpr int width = 280;
    static constexpr int padding = 12;
    static constexpr int titleHeight = 24;
    static constexpr int listMaxHeight = 200;

    TrackPicker(Session& songSession, const std::vector<Session::GrabTrack>& tracks)
        : session(songSession)
        , all(ui::SidemanButton::Kind::text, juce::String::fromUTF8(strings::editor::allTracks))
        , none(ui::SidemanButton::Kind::text, juce::String::fromUTF8(strings::editor::noTracks))
    {
        for (const auto& track : tracks)
        {
            auto& row = *rows.emplace_back(std::make_unique<TrackRow>(track));
            row.onClick = [this]
            {
                commit();
            };
            list.addAndMakeVisible(row);
        }
        all.setTooltip(all.getButtonText());
        none.setTooltip(none.getButtonText());
        all.onClick = [this]
        {
            tickAll(true);
        };
        none.onClick = [this]
        {
            tickAll(false);
        };
        viewport.setViewedComponent(&list, false);
        viewport.setScrollBarsShown(true, false);
        viewport.setWantsKeyboardFocus(false);
        addAndMakeVisible(viewport);
        addAndMakeVisible(all);
        addAndMakeVisible(none);
        setTitle(juce::String::fromUTF8(strings::editor::pickerTitle));
        const int listHeight = std::min(listMaxHeight, std::max(1, static_cast<int>(rows.size())) * TrackRow::height);
        setSize(width, padding + titleHeight + listHeight + 8 + all.idealHeight() + padding);
    }

    TrackPicker(const TrackPicker&) = delete;
    TrackPicker& operator=(const TrackPicker&) = delete;
    TrackPicker(TrackPicker&&) = delete;
    TrackPicker& operator=(TrackPicker&&) = delete;

    ~TrackPicker() override { viewport.setViewedComponent(nullptr, false); }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(getTitle(), getLocalBounds().reduced(padding).withHeight(titleHeight),
                   juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(padding);
        area.removeFromTop(titleHeight);
        auto buttons = area.removeFromBottom(all.idealHeight());
        area.removeFromBottom(8);
        viewport.setBounds(area);
        const int listWidth =
            viewport.getWidth()
            - (static_cast<int>(rows.size()) * TrackRow::height > area.getHeight() ? viewport.getScrollBarThickness()
                                                                                   : 0);
        int y = 0;
        for (auto& row : rows)
        {
            row->setBounds(0, y, listWidth, TrackRow::height);
            y += TrackRow::height;
        }
        list.setSize(listWidth, y);
        all.setBounds(buttons.removeFromLeft(all.idealWidth()));
        buttons.removeFromLeft(16);
        none.setBounds(buttons.removeFromLeft(none.idealWidth()));
    }

private:
    void tickAll(bool ticked)
    {
        for (auto& row : rows)
            row->setToggleState(ticked, juce::dontSendNotification);
        commit();
    }

    void commit()
    {
        std::vector<std::string> chosen;
        for (const auto& row : rows)
        {
            if (row->getToggleState())
                chosen.push_back(row->trackGuid());
        }
        session.setGrabChoice(std::move(chosen));
    }

    Session& session;
    std::vector<std::unique_ptr<TrackRow>> rows;
    juce::Component list;
    juce::Viewport viewport;
    ui::SidemanButton all;
    ui::SidemanButton none;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The song's waveform as a control (UX_SPEC §6.5): it takes the focus and says what the song is; ListenRegion draws it.
class SongWave final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    SongWave()
    {
        setWantsKeyboardFocus(true);
        setTitle(juce::String::fromUTF8(strings::tips::songWaveform.title));
        setTooltip(getTitle()); // the song's length and source join it once there is a song
    }
};
} // namespace

ListenRegion::ListenRegion(Session& songSession, ModelSetup& modelSetup, ui::Toast& toasts)
    : session(songSession)
    , setup(modelSetup)
    , toast(toasts)
    , stripAction(ui::SidemanButton::Kind::secondary, {})
    , grab(ui::SidemanButton::Kind::primary, utf8(strings::editor::grab), ui::tokens::icons::grab)
    , pickTracks(ui::SidemanButton::Kind::icon, utf8(strings::editor::pickerTitle), ui::tokens::icons::chevronDown)
    // In REAPER Grab is the primary way in; elsewhere Listen while playing is (UX_SPEC §5.3).
    , listen(songSession.canGrab() ? ui::SidemanButton::Kind::secondary : ui::SidemanButton::Kind::primary,
             utf8(strings::editor::listen), ui::tokens::icons::listen)
    , stopListening(ui::SidemanButton::Kind::secondary, utf8(strings::editor::stop), ui::tokens::icons::stop)
    , cancelListening(ui::SidemanButton::Kind::text, utf8(strings::editor::cancel))
    , setupGuide(ui::SidemanButton::Kind::text, utf8(strings::editor::howToSetUp))
    , replace(ui::SidemanButton::Kind::text, utf8(strings::editor::replace))
    , cancelReplace(ui::SidemanButton::Kind::text, utf8(strings::editor::cancelReplace))
{
    pickTracks.setFilled(true);
    pickTracks.setTooltip(ui::tooltipText(strings::tips::trackPicker));
    pickTracks.onClick = [this]
    {
        showTrackPicker();
    };
    addChildComponent(pickTracks);
    setupGuide.setTooltip(utf8(strings::editor::howToSetUp) + "\n" + utf8(strings::editor::howToSetUpBody));
    setupGuide.onClick = [this]
    {
        openSetupGuide();
    };
    addChildComponent(setupGuide);
    listen.setTooltip(utf8(strings::editor::listen) + "\n" + utf8(strings::editor::listenBody) + "\n"
                      + utf8(strings::editor::listenTip));
    stopListening.setTooltip(utf8(strings::editor::stopTitle) + "\n" + utf8(strings::editor::stopBody));
    cancelListening.setTooltip(utf8(strings::editor::cancel) + "\n" + utf8(strings::editor::cancelBody));
    grab.setTooltip(ui::tooltipText(strings::tips::grab));
    replace.setTooltip(ui::tooltipText(strings::tips::replace));
    tempo.setTooltip(ui::tooltipText(strings::tips::tempo));
    metre.setTooltip(ui::tooltipText(strings::tips::metre));
    key.setTooltip(ui::tooltipText(strings::tips::key));
    style.setTooltip(ui::tooltipText(strings::tips::style));
    key.onOpen([this] { chooseKey(); });
    listen.onClick = [this]
    {
        banner.reset();
        session.startListening();
    };
    stopListening.onClick = [this]
    {
        session.stopListening();
    };
    cancelListening.onClick = [this]
    {
        session.cancelListening();
    };
    grab.onClick = [this]
    {
        if (auto grabbed = session.grabFromProject(); !grabbed.ok())
            showError(grabbed.error(), {});
    };
    // Replace shows the ways in again; the song stays until a new one is captured, or Cancel brings it back.
    replace.onClick = [this]
    {
        banner.reset();
        replacing = true;
        replacedFile = session.song().file.getFullPathName();
        update();
        resized();
        repaint();
    };
    cancelReplace.setTooltip(utf8(strings::editor::cancelReplace) + "\n" + utf8(strings::editor::cancelReplaceBody));
    cancelReplace.onClick = [this]
    {
        replacing = false;
        update();
        resized();
        repaint();
    };
    addChildComponent(cancelReplace);
    style.onOpen([this] { showHeard(); });
    stripAction.setSmall(true);
    stripAction.onClick = [this]
    {
        using State = ModelSetup::State;
        switch (setup.state())
        {
        case State::downloading:
            setup.pause();
            break;
        case State::paused:
            setup.resume();
            break;
        case State::postponed:
        case State::missing:
            setup.download();
            break;
        case State::unknown:
        case State::checking:
        case State::ready:
        case State::failed:
            break;
        }
    };
    for (auto* component : std::initializer_list<juce::Component*>{
             &stripAction, &grab, &listen, &stopListening, &cancelListening, &replace, &tempo, &metre, &key, &style})
        addChildComponent(component);
    wave = std::make_unique<SongWave>();
    addChildComponent(*wave);
    session.changes().addChangeListener(this);
    setup.changes().addChangeListener(this);
    update();
    updateDownload();
}

ListenRegion::~ListenRegion()
{
    stopTimer();
    session.changes().removeChangeListener(this);
    setup.changes().removeChangeListener(this);
}

void ListenRegion::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &setup.changes())
        updateDownload();
    else
        update();
}

bool ListenRegion::stripShown() const
{
    using State = ModelSetup::State;
    const auto state = setup.state();
    return state == State::postponed || state == State::downloading || state == State::paused
           || state == State::checking;
}

void ListenRegion::updateDownload()
{
    using State = ModelSetup::State;
    const auto state = setup.state();
    stripAction.setVisible(state == State::postponed || state == State::downloading || state == State::paused);
    if (state == State::downloading)
    {
        stripAction.setButtonText(utf8(strings::download::pause));
        stripAction.setTooltip(ui::tooltipText(strings::tips::downloadPause));
    }
    else if (state == State::paused)
    {
        stripAction.setButtonText(utf8(strings::download::resume));
        stripAction.setTooltip(ui::tooltipText(strings::tips::downloadResume));
    }
    else
    {
        stripAction.setButtonText(utf8(strings::download::start));
        stripAction.setTooltip(ui::tooltipText(strings::tips::welcomeDownload));
    }
    if (state == State::failed && bannerFor != setup.error())
        showDownloadError();
    else if (state != State::failed && downloadBanner != nullptr)
    {
        downloadBanner.reset();
        bannerFor.clear();
    }
    resized();
    repaint();
}

void ListenRegion::showDownloadError()
{
    bannerFor = setup.error();
    const auto [message, fix] = downloadError(bannerFor, setup.report() ? &*setup.report() : nullptr);
    downloadBanner = std::make_unique<ui::Banner>(ui::Banner::Level::error, message, juce::StringArray{fix});
    downloadBanner->onFix(
        [this](int /*fix*/)
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<ListenRegion>(this)]
                {
                    auto* self = safe.getComponent();
                    if (self == nullptr)
                        return;
                    const auto code = self->bannerFor;
                    const auto folder =
                        self->setup.report() ? juce::File(juce::String(self->setup.report()->folder)) : juce::File();
                    if (code == "insufficient_space")
                        folder.startAsProcess();
                    else if (code == "models_folder_unwritable" || code == "write_failed")
                        folder.revealToUser();
                    else
                        self->setup.resume();
                });
        });
    downloadBanner->onDismiss(
        [this]
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<ListenRegion>(this)]
                {
                    if (auto* self = safe.getComponent())
                    {
                        self->downloadBanner.reset();
                        self->resized();
                    }
                });
        });
    addAndMakeVisible(*downloadBanner);
}

void ListenRegion::paintStrip(juce::Graphics& g) const
{
    using State = ModelSetup::State;
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto& progress = setup.progress();
    juce::String text;
    switch (setup.state())
    {
    case State::postponed:
        text = utf8(strings::download::postponed)
                   .replace("{size}", setup.report() ? ui::sizeText(setup.report()->missingBytes()) : juce::String());
        break;
    case State::downloading:
        if (progress.total > 0 && progress.bytesPerSecond > 0.0 && progress.etaSeconds)
        {
            text = utf8(strings::download::progress)
                       .replace("{percent}", ui::percentText(progress.fraction()))
                       .replace("{speed}", ui::speedText(progress.bytesPerSecond))
                       .replace("{eta}", ui::etaText(*progress.etaSeconds));
        }
        else
        {
            text = utf8(strings::download::starting);
            if (progress.total > 0)
                text << juce::String::fromUTF8(" · ") << ui::percentText(progress.fraction());
        }
        break;
    case State::paused:
        text = utf8(strings::download::paused).replace("{percent}", ui::percentText(progress.fraction()));
        break;
    case State::checking:
        text = utf8(strings::download::checking);
        break;
    case State::unknown:
    case State::missing:
    case State::ready:
    case State::failed:
        return;
    }
    auto area = stripArea.toFloat();
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(area, ui::tokens::radius::small);
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
    auto textArea = area.reduced(12.0f, 0.0f);
    if (stripAction.isVisible())
        textArea.setRight(static_cast<float>(stripAction.getX()) - 8.0f);
    g.drawText(text, textArea, juce::Justification::centredLeft, true);
    if (setup.state() != State::postponed)
    {
        auto bar = area.reduced(ui::tokens::radius::small, 0.0f).removeFromBottom(barHeight);
        g.setColour(palette.hairline);
        g.fillRect(bar);
        g.setColour(palette.accent);
        g.fillRect(bar.withWidth(bar.getWidth() * static_cast<float>(progress.fraction())));
    }
}

void ListenRegion::chooseKey()
{
    const juce::SharedResourcePointer<Preferences> preferences;
    juce::CallOutBox::launchAsynchronously(std::make_unique<KeyChooser>(session, preferences->values().tips),
                                           key.getScreenBounds(), nullptr);
}

void ListenRegion::showTrackPicker()
{
    const auto tracks = session.grabTracks();
    if (!tracks.ok())
    {
        showError(tracks.error(), {}, false);
        return;
    }
    juce::CallOutBox::launchAsynchronously(std::make_unique<TrackPicker>(session, tracks.value()),
                                           pickTracks.getScreenBounds(), nullptr);
}

bool ListenRegion::updateGrabCaption()
{
    juce::String caption;
    if (grab.isVisible())
    {
        if (const auto section = session.grabSection())
        {
            const auto start = ui::minutesAndSeconds(section->startSeconds);
            const auto end = ui::minutesAndSeconds(section->endSeconds);
            switch (section->source)
            {
            case ReaperSection::Source::timeSelection:
                caption = utf8(strings::editor::usesSelection).replace("{start}", start).replace("{end}", end);
                break;
            case ReaperSection::Source::loop:
                caption = utf8(strings::editor::usesLoop).replace("{start}", start).replace("{end}", end);
                break;
            case ReaperSection::Source::projectStart:
                caption = section->endSeconds >= Session::grabLongestSeconds - 0.5
                              ? utf8(strings::editor::usesFirstMinutes)
                              : utf8(strings::editor::usesProject).replace("{length}", end);
                break;
            }
        }
    }
    if (caption == grabCaption)
        return false;
    grabCaption = caption;
    return true;
}

void ListenRegion::timerCallback()
{
    if (session.listenState() == Session::ListenState::idle)
    {
        // Only Grab's caption to follow: the time selection or loop can change in REAPER at any time.
        if (updateGrabCaption())
            repaint();
        return;
    }
    // The setup guide's link follows the hint that nothing reaches the Song input.
    const auto listening = session.listenState();
    const bool quiet = listening != Session::ListenState::idle && session.songInputQuiet();
    if (quiet)
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const juce::Font caption(look.typography().font(ui::tokens::type::caption));
        const auto& anchor = listening == Session::ListenState::waiting ? cancelListening : stopListening;
        const int textWidth =
            juce::roundToInt(juce::GlyphArrangement::getStringWidth(caption, utf8(strings::editor::silentHint)));
        const int height = setupGuide.idealHeight();
        setupGuide.setBounds(textWidth + 8, anchor.getBottom() + hintGap + ((hintHeight - height) / 2),
                             setupGuide.idealWidth(), height);
    }
    setupGuide.setVisible(quiet);
    repaint();
}

void ListenRegion::openSetupGuide()
{
    const auto guide =
        documentInPluginPackage(juce::File::getSpecialLocation(juce::File::currentExecutableFile), "DAW_SETUP.md");
    if (guide.existsAsFile() && guide.startAsProcess())
        return;
    banner = std::make_unique<ui::Banner>(
        ui::Banner::Level::error,
        utf8(strings::settings::licencesMissing).replace("{document}", utf8(strings::editor::setupGuideName)),
        juce::StringArray{});
    banner->onDismiss(
        [this]
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<ListenRegion>(this)]
                {
                    if (auto* self = safe.getComponent())
                    {
                        self->banner.reset();
                        self->resized();
                    }
                });
        });
    addAndMakeVisible(*banner);
    resized();
}

// The song card's tooltip and the song as screen readers hear it, and the end of the analysis (UX_SPEC §6.5, §9.5,
// §11).
// The key chip: the key (with the pin when the user chose it, and the mark when the song changes key), the
// skeleton while it is not known yet, or "Key ?" (UX_SPEC §6.5).
void ListenRegion::showKey(const Session::Song& song)
{
    const auto pin = song.keyPinned ? ui::tokens::icons::pinned : std::string_view{};
    showKeyChanges(song);
    if (song.keyscale && song.changesKey)
        key.setValue(utf8(strings::editor::keyChanges).replace("{key}", keyText(*song.keyscale)), pin);
    else if (song.keyscale)
        key.setValue(keyText(*song.keyscale), pin);
    else if (song.state == Session::SongState::analysing)
        key.setLoading(ui::SongChip::Skeleton::regular);
    else
        key.setValue(utf8(strings::editor::keyUnknown), pin);
}

// The key chip's warning and tooltip when the song changes key: the keys with their times in the project.
void ListenRegion::showKeyChanges(const Session::Song& song)
{
    const bool changes = song.changesKey && song.keyscale.has_value() && !song.keySegments.empty();
    key.setWarning(changes);
    if (!changes)
    {
        key.setTooltip(ui::tooltipText(strings::tips::key));
        return;
    }
    juce::StringArray keys;
    for (const auto& segment : song.keySegments)
        keys.add(keyText(segment.keyscale) + " " + ui::minutesAndSeconds(song.startSeconds + segment.startSeconds)
                 + juce::String::fromUTF8("\xe2\x80\x93")
                 + ui::minutesAndSeconds(song.startSeconds + segment.endSeconds));
    key.setTooltip(ui::tooltipText(strings::tips::key) + "\n"
                   + utf8(strings::editor::keyChangesTip)
                         .replace("{keys}", keys.joinIntoString(", "))
                         .replace("{key}", keyText(song.keyscale.value_or(""))));
}

// A tempo outside 30–300 BPM and a time signature Sideman plays as another are flagged on their chips (UX_SPEC §6.5).
void ListenRegion::showChipWarnings(const Session::Song& song)
{
    const auto bpm = juce::roundToInt(song.bpm);
    const auto generated = generatedTempo(song.bpm);
    tempo.setWarning(generated != bpm);
    tempo.setTooltip(ui::tooltipText(strings::tips::tempo)
                     + (generated != bpm ? "\n"
                                               + utf8(strings::tips::tempoMapped)
                                                     .replace("{bpm}", juce::String(bpm))
                                                     .replace("{generated}", juce::String(generated))
                                         : juce::String()));
    const auto metreText = juce::String(song.signature.numerator) + "/" + juce::String(song.signature.denominator);
    const auto played = playedMetre(song.signature);
    metre.setWarning(played.has_value());
    metre.setTooltip(
        ui::tooltipText(strings::tips::metre)
        + (played ? "\n" + utf8(strings::tips::metreMapped).replace("{metre}", metreText).replace("{played}", *played)
                  : juce::String()));
}

void ListenRegion::describeSong(const Session::Song& song, Session::SongState before)
{
    juce::String source = utf8(strings::tips::sourceDrop).replace("{name}", juce::String(song.name));
    if (song.source == "grab")
        source = utf8(strings::tips::sourceGrab).replace("{tracks}", juce::String(song.name));
    else if (song.source == "listen")
        source = utf8(strings::tips::sourceListen);
    const auto metreText = juce::String(song.signature.numerator) + "/" + juce::String(song.signature.denominator);
    const auto keyWords = song.keyscale ? keyText(*song.keyscale) : utf8(strings::editor::keyUnknown);
    wave->setDescription(utf8(strings::a11y::song)
                             .replace("{start}", ui::minutesAndSeconds(song.startSeconds))
                             .replace("{end}", ui::minutesAndSeconds(song.startSeconds + song.durationSeconds))
                             .replace("{bpm}", juce::String(juce::roundToInt(song.bpm)))
                             .replace("{metre}", metreText)
                             .replace("{key}", keyWords));
    if (before == Session::SongState::analysing && song.state == Session::SongState::ready)
        announcer->say(utf8(strings::a11y::analysisDone)
                           .replace("{bpm}", juce::String(juce::roundToInt(song.bpm)))
                           .replace("{metre}", metreText)
                           .replace("{key}", keyWords));
    if (auto* tip = dynamic_cast<juce::SettableTooltipClient*>(wave.get()))
        tip->setTooltip(utf8(strings::tips::songWaveform.title) + "\n"
                        + utf8(strings::tips::songWaveform.body)
                              .replace("{length}", ui::minutesAndSeconds(song.durationSeconds))
                              .replace("{source}", source));
}

bool ListenRegion::songShown() const
{
    return session.song().state != Session::SongState::none && !replacing;
}

namespace
{
// A read-only popover (UX_SPEC §6.5): the title, the description from listening and the note.
class HeardPopover final : public juce::Component
{
public:
    explicit HeardPopover(juce::String heard)
        : words(std::move(heard))
    {
        setTitle(juce::String::fromUTF8(strings::editor::heardTitle));
        textHeight = static_cast<int>(std::ceil(layoutOf(width - (2 * padding)).getHeight()));
        setSize(width, padding + titleHeight + textHeight + gapAbove + noteHeight + padding);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        auto area = getLocalBounds().reduced(padding);
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(getTitle(), area.removeFromTop(titleHeight), juce::Justification::centredLeft);
        layoutOf(area.getWidth()).draw(g, area.removeFromTop(textHeight).toFloat());
        area.removeFromTop(gapAbove);
        g.setColour(look.palette().textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(juce::String::fromUTF8(strings::editor::heardNote), area, juce::Justification::centredLeft);
    }

private:
    [[nodiscard]] juce::TextLayout layoutOf(int available) const
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        juce::AttributedString text(words);
        text.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
        text.setColour(look.palette().textPrimary);
        text.setWordWrap(juce::AttributedString::byWord);
        juce::TextLayout layout;
        layout.createLayout(text, static_cast<float>(available));
        return layout;
    }

    static constexpr int width = 320;
    static constexpr int padding = 12;
    static constexpr int titleHeight = 22;
    static constexpr int gapAbove = 8;
    static constexpr int noteHeight = 16;
    juce::String words;
    int textHeight = 0;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace

void ListenRegion::finishReplacing(const Session::Song& song)
{
    // A new song in place of the one being replaced: the card is back, with the takes kept (UX_SPEC §6.5).
    if (!replacing || (song.state != Session::SongState::none && song.file.getFullPathName() == replacedFile))
        return;
    if (song.state != Session::SongState::none && !session.takes().empty())
        toast.show(utf8(strings::editor::songReplaced));
    replacing = false;
}

void ListenRegion::showHeard()
{
    const auto& song = session.song();
    if (song.caption.empty())
        return;
    juce::CallOutBox::launchAsynchronously(std::make_unique<HeardPopover>(juce::String::fromUTF8(song.caption.c_str())),
                                           style.getScreenBounds(), nullptr);
}

void ListenRegion::update()
{
    const auto& song = session.song();
    finishReplacing(song);
    const bool hasSong = songShown();

    const auto listening = session.listenState();
    const bool idle = listening == Session::ListenState::idle;
    grab.setVisible(!hasSong && idle && session.canGrab());
    pickTracks.setVisible(grab.isVisible());
    listen.setVisible(!hasSong && idle);
    setTooltip(hasSong ? juce::String() : ui::tooltipText(strings::tips::drop)); // the drop area
    stopListening.setVisible(listening == Session::ListenState::listening);
    cancelListening.setVisible(listening == Session::ListenState::waiting);
    updateGrabCaption();
    if (idle && grab.isVisible())
        startTimerHz(grabCaptionRate);
    else if (idle)
        stopTimer();
    else if (getTimerInterval() != 1000 / frameRate)
        startTimerHz(frameRate);
    if (auto problem = session.takeListenError())
        showError(*problem, {}, true); // a listen that brought no song offers to listen again
    replace.setVisible(hasSong);
    cancelReplace.setVisible(replacing && idle);
    style.setInteractive(hasSong && !song.caption.empty());
    wave->setVisible(hasSong);
    const auto heardBefore = std::exchange(heardState, song.state);
    for (auto* chip : {&tempo, &metre, &key, &style})
        chip->setVisible(hasSong);
    if (hasSong)
    {
        describeSong(song, heardBefore);
        tempo.setValue(juce::String::fromUTF8("\xe2\x99\xa9 ") + juce::String(juce::roundToInt(song.bpm)));
        metre.setValue(juce::String(song.signature.numerator) + "/" + juce::String(song.signature.denominator));
        showChipWarnings(song);
        showKey(song);
        if (song.state == Session::SongState::analysing)
        {
            style.setLoading(ui::SongChip::Skeleton::wide);
        }
        else
        {
            juce::StringArray genres;
            for (const auto& genre : song.genres)
                genres.add(juce::String(genre));
            style.setValue(genres.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x93") : genres.joinIntoString(", "));
        }
        if (song.state == Session::SongState::failed && banner == nullptr)
            showError(makeError("analysis_failed", ""), {});
    }
    resized();
    repaint();
}

void ListenRegion::showError(const Error& error, const juce::String& fileName, bool fromListening)
{
    juce::String message;
    if (error.code == "song_too_short")
        message = utf8(strings::errors::songTooShort).replace("{seconds}", juce::String(error.message));
    else if (error.code == "nothing_to_grab")
        message = utf8(strings::errors::grabNothing);
    else if (error.code == "unreadable_audio")
        message = utf8(strings::errors::dropUnreadable).replace("{file name}", fileName);
    else if (error.code == "analysis_failed")
        message = utf8(strings::errors::analysisFailed);
    else if (error.code == "listen_silent")
        message = utf8(strings::errors::listenSilent);
    else
        message = utf8(strings::errors::grabFailed);
    // A silent listen offers the setup guide before Listen again (err.listenSilent).
    const bool silent = error.code == "listen_silent";
    juce::StringArray fixes;
    if (fromListening && silent)
        fixes.add(utf8(strings::editor::howToSetUp));
    if (fromListening)
        fixes.add(utf8(strings::editor::listenAgain));
    banner = std::make_unique<ui::Banner>(
        error.code == "analysis_failed" ? ui::Banner::Level::warning : ui::Banner::Level::error, message, fixes);
    banner->onFix(
        [this, silent, fromListening](int fix)
        {
            if (fromListening && silent && fix == 0)
            {
                openSetupGuide();
                return;
            }
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<ListenRegion>(this)]
                {
                    if (auto* self = safe.getComponent())
                    {
                        self->banner.reset();
                        self->session.startListening();
                    }
                });
        });
    banner->onDismiss(
        [this]
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<ListenRegion>(this)]
                {
                    if (auto* self = safe.getComponent())
                    {
                        self->banner.reset();
                        self->resized();
                    }
                });
        });
    addAndMakeVisible(*banner);
    resized();
}

bool ListenRegion::isInterestedInFileDrag(const juce::StringArray& files)
{
    return files.size() == 1;
}

void ListenRegion::fileDragEnter(const juce::StringArray& files, int /*x*/, int /*y*/)
{
    const juce::File file(files[0]);
    drag = session.canRead(file) ? Drag::valid : Drag::invalid;
    dragType = file.getFileExtension().trimCharactersAtStart(".").toUpperCase();
    repaint();
}

void ListenRegion::fileDragExit(const juce::StringArray& /*files*/)
{
    drag = Drag::none;
    repaint();
}

namespace
{
// The position popover after a drop: at the playhead, or at bar 1.
class DropStart final : public juce::Component
{
public:
    DropStart(const juce::String& playhead, std::function<void(bool atPlayhead)> choose)
        : chosen(std::move(choose))
        , here(ui::SidemanButton::Kind::secondary, utf8(strings::editor::atPlayhead).replace("{position}", playhead))
        , barOne(ui::SidemanButton::Kind::secondary, utf8(strings::editor::atBarOne))
    {
        here.setTooltip(utf8(strings::editor::atPlayhead).replace("{position}", playhead) + "\n"
                        + utf8(strings::editor::atPlayheadBody));
        barOne.setTooltip(utf8(strings::editor::atBarOne) + "\n" + utf8(strings::editor::atBarOneBody));
        here.onClick = [this]
        {
            done(true);
        };
        barOne.onClick = [this]
        {
            done(false);
        };
        addAndMakeVisible(here);
        addAndMakeVisible(barOne);
        setSize(std::max(promptWidth, here.idealWidth() + barOne.idealWidth() + (3 * promptPadding)), promptHeight);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(utf8(strings::editor::positionTitle),
                   getLocalBounds().reduced(promptPadding).removeFromTop(titleHeight),
                   juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced(promptPadding).removeFromBottom(here.idealHeight());
        here.setBounds(row.removeFromLeft(here.idealWidth()));
        row.removeFromLeft(promptPadding);
        barOne.setBounds(row.removeFromLeft(barOne.idealWidth()));
    }

private:
    static constexpr int promptWidth = 340;
    static constexpr int promptHeight = 96;
    static constexpr int promptPadding = 12;
    static constexpr int titleHeight = 22;

    void done(bool atPlayhead)
    {
        chosen(atPlayhead);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    std::function<void(bool)> chosen;
    ui::SidemanButton here;
    ui::SidemanButton barOne;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace

void ListenRegion::askStart(const juce::File& file)
{
    const auto playhead = session.playhead();
    const auto position = playhead.bar ? utf8(strings::editor::positionBar).replace("{n}", juce::String(*playhead.bar))
                                       : ui::minutesAndSeconds(playhead.seconds);
    auto prompt = std::make_unique<DropStart>(
        position,
        [safe = juce::Component::SafePointer<ListenRegion>(this), file, start = playhead.seconds](bool atPlayhead)
        {
            if (auto* self = safe.getComponent())
                self->useFile(file, atPlayhead ? start : 0.0);
        });
    juce::CallOutBox::launchAsynchronously(std::move(prompt), getScreenBounds().withHeight(getHeight() / 2), nullptr);
}

void ListenRegion::useFile(const juce::File& file, double startSeconds)
{
    if (auto used = session.useFile(file, startSeconds); !used.ok())
        showError(used.error(), file.getFileName());
    resized();
}

void ListenRegion::filesDropped(const juce::StringArray& files, int /*x*/, int /*y*/)
{
    const bool usable = drag == Drag::valid;
    drag = Drag::none;
    repaint();
    if (!usable)
        return;
    banner.reset();
    askStart(juce::File(files[0]));
}

void ListenRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto& song = session.song();
    if (drag != Drag::none)
    {
        // A file over the window: the region says what a drop does (UX_SPEC §6.4).
        const bool valid = drag == Drag::valid;
        g.setColour(valid ? palette.accent : palette.danger);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), ui::tokens::radius::medium, 2.0f);
        g.setColour(valid ? palette.textPrimary : palette.danger);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(valid ? utf8(strings::editor::dropValid)
                         : utf8(strings::editor::dropInvalid).replace("{type}", dragType),
                   getLocalBounds(), juce::Justification::centred);
        return;
    }
    if (stripShown())
        paintStrip(g);
    if (!songShown())
    {
        if (session.listenState() != Session::ListenState::idle)
        {
            paintListening(g, getLocalBounds());
            return;
        }
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
        auto area = listen.getBounds().withLeft(listen.getRight() + gap).withRight(getWidth());
        g.drawText(utf8(strings::editor::drop), area, juce::Justification::centredLeft);
        if (grab.isVisible() && grabCaption.isNotEmpty())
        {
            g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
            g.drawText(grabCaption,
                       grab.getBounds().withY(grab.getBottom() + 2).withHeight(hintHeight).withWidth(getWidth()),
                       juce::Justification::centredLeft);
        }
        return;
    }
    // The song card (UX_SPEC §6.5): the captured section's waveform, its time in the project at the top left, and
    // under it the section's place in the project.
    auto box = waveformArea.toFloat();
    auto bar = box.removeFromBottom(2.0f);
    box.removeFromBottom(2.0f);
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(bar, 1.0f);
    const double end = song.startSeconds + song.durationSeconds;
    const double project = std::max(session.projectLength().value_or(0.0), end);
    if (project > 0.0)
    {
        g.setColour(palette.accent);
        g.fillRoundedRectangle(
            bar.withX(bar.getX() + (static_cast<float>(song.startSeconds / project) * bar.getWidth()))
                .withWidth(std::max(2.0f, static_cast<float>(song.durationSeconds / project) * bar.getWidth())),
            1.0f);
    }
    if (!song.overview.empty())
    {
        g.setColour(palette.accentText);
        const auto columns = static_cast<int>(box.getWidth());
        for (int x = 0; x < columns; ++x)
        {
            const auto index =
                static_cast<std::size_t>(static_cast<double>(x) / columns * static_cast<double>(song.overview.size()));
            const float peak = std::min(1.0f, song.overview[std::min(index, song.overview.size() - 1)]);
            const float half = peak * (box.getHeight() / 2.0f - 2.0f);
            g.fillRect(box.getX() + static_cast<float>(x), box.getCentreY() - half, 1.0f, std::max(1.0f, half * 2.0f));
        }
    }
    const juce::Font small(look.typography().font(ui::tokens::type::caption).withHeight(11.0f));
    const auto range = utf8(strings::editor::songRange)
                           .replace("{start}", ui::minutesAndSeconds(song.startSeconds))
                           .replace("{end}", ui::minutesAndSeconds(end));
    const auto label = juce::Rectangle<float>(box.getX() + 6.0f, box.getY() + 2.0f,
                                              juce::GlyphArrangement::getStringWidth(small, range) + 8.0f, 15.0f);
    g.setColour(palette.background.withAlpha(0.7f));
    g.fillRoundedRectangle(label, 4.0f);
    g.setColour(palette.textSecondary);
    g.setFont(small);
    g.drawText(range, label, juce::Justification::centred);
    if (song.state == Session::SongState::analysing || song.cutAtLimit)
    {
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        const auto* limit = song.source == "listen" ? strings::editor::listenLimit : strings::editor::dropLimit;
        g.drawText(utf8(song.state == Session::SongState::analysing ? strings::phase::listening : limit),
                   tempo.getBounds().withX(style.getRight() + gap).withRight(getWidth()),
                   juce::Justification::centredLeft);
    }
}

void ListenRegion::paintListening(juce::Graphics& g, juce::Rectangle<int> area) const
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font body(look.typography().font(ui::tokens::type::body));
    const juce::Font caption(look.typography().font(ui::tokens::type::caption));
    const bool waiting = session.listenState() == Session::ListenState::waiting;
    const auto& button = waiting ? cancelListening : stopListening;
    const auto row = area.withY(button.getY()).withHeight(button.getHeight()).withRight(button.getX() - gap);
    if (waiting)
    {
        // A pulsing dot and "Waiting for Play…" (UX_SPEC §5.3).
        const double phase = std::fmod(juce::Time::getMillisecondCounterHiRes(), pulsePeriodMs) / pulsePeriodMs;
        const float alpha =
            look.reduceMotion()
                ? 1.0f
                : 0.35f
                      + (0.65f
                         * static_cast<float>(0.5 + (0.5 * std::cos(phase * 2.0 * juce::MathConstants<double>::pi))));
        auto text = row.toFloat();
        g.setColour(palette.accent.withMultipliedAlpha(alpha));
        g.fillEllipse(text.removeFromLeft(dotSize).withSizeKeepingCentre(dotSize, dotSize));
        text.removeFromLeft(static_cast<float>(gap));
        g.setColour(palette.textPrimary);
        g.setFont(body);
        g.drawText(utf8(strings::editor::waiting), text, juce::Justification::centredLeft);
    }
    else
    {
        // The live waveform grows from the left; the elapsed time sits before Stop.
        const auto elapsed = ui::minutesAndSeconds(session.listenedSeconds());
        g.setFont(body);
        const int elapsedWidth = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(body, "00:00")));
        auto live = row.withTrimmedRight(elapsedWidth + gap).toFloat();
        g.setColour(palette.textPrimary);
        g.drawText(elapsed, row.withLeft(row.getRight() - elapsedWidth), juce::Justification::centredRight);
        g.setColour(palette.surface2);
        g.fillRoundedRectangle(live, ui::tokens::radius::small);
        const auto peaks = session.livePeaks();
        const double full = SongRecorder::longestSeconds * SongRecorder::peaksPerSecond;
        const auto columns = static_cast<int>(live.getWidth());
        g.setColour(palette.accent.withAlpha(0.8f));
        for (int x = 0; x < columns; ++x)
        {
            const auto index = static_cast<std::size_t>(static_cast<double>(x) / columns * full);
            if (index >= peaks.size())
                break;
            const float half = std::min(1.0f, peaks[index]) * (live.getHeight() / 2.0f - 2.0f);
            g.fillRect(live.getX() + static_cast<float>(x), live.getCentreY() - half, 1.0f,
                       std::max(1.0f, half * 2.0f));
        }
    }
    // The hint under the row: how listening works, or that nothing arrives at the Song input.
    g.setColour(session.songInputQuiet() ? palette.warning : palette.textSecondary);
    g.setFont(caption);
    const bool quiet = session.songInputQuiet();
    if (waiting || quiet)
    {
        g.drawText(utf8(quiet ? strings::editor::silentHint : strings::editor::waitingHint),
                   area.withY(button.getBottom() + hintGap).withHeight(hintHeight), juce::Justification::centredLeft);
    }
}

void ListenRegion::resized()
{
    auto area = getLocalBounds();
    if (downloadBanner != nullptr)
        downloadBanner->setBounds(area.removeFromTop(downloadBanner->idealHeight(area.getWidth())));
    else if (stripShown())
    {
        stripArea = area.removeFromTop(stripHeight);
        area.removeFromTop(gap);
        const int width = stripAction.idealWidth();
        stripAction.setBounds(stripArea.getRight() - width - 4,
                              stripArea.getCentreY() - (stripAction.idealHeight() / 2), width,
                              stripAction.idealHeight());
    }
    if (banner != nullptr)
        banner->setBounds(area.removeFromTop(banner->idealHeight(area.getWidth())));
    if (!songShown())
    {
        // The ways in, or the row of Listen while playing with the hint under it.
        // A line goes under the buttons: the listening hint, or what Grab reads.
        const bool hinted = session.listenState() != Session::ListenState::idle || grab.isVisible();
        const int centreY = area.getCentreY() - (hinted ? (hintGap + hintHeight) / 2 : 0);
        int x = 0;
        for (auto* button : {&grab, &listen})
        {
            button->setBounds(x, centreY - (button->idealHeight() / 2), button->idealWidth(), button->idealHeight());
            if (button->isVisible())
                x = button->getRight() + gap;
            if (button == &grab)
            {
                // The track picker's ▾ right beside Grab, as one split button.
                const int size = grab.getHeight() - 4;
                pickTracks.setBounds(grab.getRight() + 1, grab.getY() + 2, size, size);
                if (grab.isVisible())
                    x = pickTracks.getRight() + gap;
            }
        }
        for (auto* button : {&stopListening, &cancelListening, &cancelReplace})
        {
            button->setBounds(area.getRight() - button->idealWidth(), centreY - (button->idealHeight() / 2),
                              button->idealWidth(), button->idealHeight());
        }
        return;
    }
    replace.setBounds(area.getRight() - replace.idealWidth(), area.getY() + 4, replace.idealWidth(),
                      replace.idealHeight());
    auto card = area.withTrimmedRight(replace.idealWidth() + gap);
    auto chips = card.removeFromBottom(ui::SongChip::idealHeight());
    waveformArea = card.reduced(0, 4);
    wave->setBounds(waveformArea);
    for (auto* chip : {&tempo, &metre, &key, &style})
    {
        chip->setBounds(chips.removeFromLeft(chip->getWidth()));
        chips.removeFromLeft(gap);
    }
}
} // namespace sideman
