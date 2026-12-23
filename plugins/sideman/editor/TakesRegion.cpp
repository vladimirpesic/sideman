#include "editor/Regions.h"

#include "ui/NotesChip.h"
#include "ui/PianoRoll.h"

#include "SidemanProcessor.h"
#include "ui/Strings.h"
#include "ui/TooltipText.h"

#include <algorithm>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int gap = 8;
constexpr int cardWidth = 200;
constexpr int controlsHeight = 32;
constexpr int levelWidth = 220;
constexpr int dragThreshold = 6; // px before a card lifts (UX_SPEC §6.10)
constexpr int detailsWidth = 340;
constexpr int detailsPadding = 14;
constexpr int trashWidth = 120;

juce::String fullName(const std::string& track)
{
    for (const auto& name : strings::instruments)
    {
        if (track == name.track)
            return utf8(name.full);
    }
    return {track};
}

juce::String qualityName(const std::string& quality)
{
    if (quality == "draft")
        return utf8(strings::editor::draft);
    if (quality == "best")
        return utf8(strings::editor::best);
    return utf8(strings::editor::good);
}

// The details popover (UX_SPEC §7.8): what the take was made with, and Copy description.
class TakeDetails final : public juce::Component
{
public:
    TakeDetails(const TakeInfo& take, int number, std::function<void()> onCopy, std::function<void()> onRefine)
        : copy(ui::SidemanButton::Kind::secondary, utf8(strings::editor::menuCopy), ui::tokens::icons::copy)
        , refine(ui::SidemanButton::Kind::secondary, utf8(strings::editor::menuRefine))
    {
        refine.setTooltip(utf8(strings::editor::menuRefine) + "\n" + utf8(strings::editor::refineBody) + "\n"
                          + utf8(strings::editor::refineTip));
        refine.onClick = [this, onRefine = std::move(onRefine)]
        {
            onRefine();
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        };
        addAndMakeVisible(refine);
        namespace text = strings::editor;
        title = utf8(text::detailsTitle)
                    .replace("{n}", juce::String(number))
                    .replace("{Instrument}", fullName(take.instrument));
        lines.add(utf8(text::detailsDescription).replace("{description}", juce::String(take.captionUsed)));
        lines.add(utf8(text::detailsQuality).replace("{quality}", qualityName(take.quality)));
        lines.add(utf8(text::detailsSeed).replace("{seed}", juce::String(take.seed)));
        lines.add(utf8(text::detailsMadeAt)
                      .replace("{bpm}", juce::String(juce::roundToInt(take.bpm)))
                      .replace("{metre}", juce::String(take.timeSignature))
                      .replace("{key}", take.keyscale.empty() ? utf8(text::keyNone) : juce::String(take.keyscale)));
        if (!take.created.empty())
        {
            const auto when = juce::Time::fromISO8601(juce::String(take.created));
            lines.add(utf8(text::detailsWhen).replace("{date and time}", when.toString(true, true, false, true)));
        }
        copy.onClick = [this, onCopy = std::move(onCopy)]
        {
            onCopy();
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        };
        addAndMakeVisible(copy);
        setSize(detailsWidth, contentHeight());
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        auto area = getLocalBounds().reduced(detailsPadding);
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(title, area.removeFromTop(lineHeight + 4), juce::Justification::centredLeft);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.setColour(look.palette().textSecondary);
        for (int i = 0; i < lines.size(); ++i)
        {
            const int rows = i == 0 ? descriptionRows : 1; // the description may wrap
            g.drawFittedText(lines[i], area.removeFromTop(lineHeight * rows), juce::Justification::topLeft, rows, 1.0f);
        }
    }

    void resized() override
    {
        const auto area = getLocalBounds().reduced(detailsPadding);
        refine.setBounds(area.getX(), area.getBottom() - refine.idealHeight(), refine.idealWidth(),
                         refine.idealHeight());
        copy.setBounds(refine.getRight() + gap, area.getBottom() - copy.idealHeight(), copy.idealWidth(),
                       copy.idealHeight());
    }

private:
    static constexpr int lineHeight = 18;
    static constexpr int descriptionRows = 3;

    [[nodiscard]] int contentHeight() const
    {
        return (2 * detailsPadding) + lineHeight + 4 + (lineHeight * (lines.size() + descriptionRows - 1)) + gap
               + copy.idealHeight();
    }

    juce::String title;
    juce::StringArray lines;
    ui::SidemanButton copy;
    ui::SidemanButton refine;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace

// One take: its number, instrument and description; click makes it the take that plays, dragging it out gives a WAV
// at the host's rate, ▶ plays it from its start in REAPER, and its menu offers the take's other actions (UX_SPEC
// §6.9–§6.10). A take whose audio is gone says so and offers only Remove.
class TakesRegion::Card final
    : public juce::Component
    , public juce::SettableTooltipClient
    , private juce::Timer
{
public:
    Card(TakesRegion& region, const TakeInfo& take, int number)
        : owner(region)
        , id(take.id)
        , index(number)
        , title(utf8(strings::editor::take).replace("{n}", juce::String(number)))
        , instrument(fullName(take.instrument))
        , caption(juce::String(take.captionUsed))
        , play(ui::SidemanButton::Kind::icon, utf8(strings::editor::playFromStart), ui::tokens::icons::play)
    {
        setTitle(title + ", " + instrument);
        setWantsKeyboardFocus(true);
        play.setSmall(true);
        play.setTooltip(utf8(strings::editor::playFromStart) + "\n" + utf8(strings::editor::playFromStartBody));
        play.onClick = [this]
        {
            static_cast<void>(owner.session.playFromTake(id));
        };
        addChildComponent(play);
        notesChip.setOnClick([this] { owner.notesChipClicked(id); });
        notesChip.setOnDragStart([this] { owner.startNotesDrag(id, notesChip); });
        addChildComponent(notesChip);
        refresh();
    }

    [[nodiscard]] const std::string& takeId() const noexcept { return id; }

    // The notes preview in place of the description (N, or a click on the ♪ chip).
    void togglePreview()
    {
        preview = !preview && notes;
        refresh();
        if (preview)
            startTimerHz(previewRate);
        else
            stopTimer();
    }

    void refresh()
    {
        badge = {};
        missing = !owner.session.takeAudioPresent(id);
        play.setVisible(!missing && owner.session.canPlayFrom());
        refreshNotes();
        setTooltip(missing ? utf8(strings::errors::takeAudioMissing)
                           : ui::tooltipText(strings::tips::card).replace("{n}", juce::String(index)) + "\n" + caption);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &owner.fallbackLook.get());
        const auto& palette = look.palette();
        const auto box = getLocalBounds().toFloat().reduced(1.0f);
        const bool active = owner.session.activeTake() == id;
        g.setColour(palette.surface2);
        g.fillRoundedRectangle(box, ui::tokens::radius::medium);
        auto border = active ? palette.accent : palette.hairline;
        if (missing)
            border = palette.warning;
        g.setColour(border);
        g.drawRoundedRectangle(box, ui::tokens::radius::medium, active ? 2.0f : 1.0f);
        auto content = getLocalBounds().reduced(12, 10);
        if (play.isVisible())
            content.removeFromRight(play.getWidth());
        g.setColour(palette.textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(title, content.removeFromTop(20), juce::Justification::centredLeft);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        if (missing)
        {
            g.setColour(palette.warning);
            g.drawText(utf8(strings::editor::audioMissing), content.removeFromTop(18),
                       juce::Justification::centredLeft);
        }
        else if (preview && notes)
        {
            const auto* take = owner.session.takes().empty() ? nullptr : findTake();
            const double length = take != nullptr ? take->lengthSeconds : 0.0;
            std::optional<double> playhead;
            if (take != nullptr && owner.session.activeTake() == id)
                playhead = owner.session.playhead().seconds - take->startSeconds;
            auto roll = content.toFloat();
            roll.removeFromRight(static_cast<float>(ui::NotesChip::chipWidth + 4));
            ui::paintPianoRoll(g, roll, *notes, length, playhead, palette);
        }
        else
        {
            g.setColour(palette.textSecondary);
            g.drawText(instrument, content.removeFromTop(18), juce::Justification::centredLeft);
            if (owner.session.fitting(id))
            {
                // Fitting: the old version keeps playing until the fitted one is ready (UX_SPEC §6.11).
                const auto tempo = owner.session.projectTempoAt(0.0).value_or(0.0);
                g.setColour(palette.accent);
                g.drawText(utf8(strings::phase::fitting).replace("{bpm}", juce::String(juce::roundToInt(tempo))),
                           content.removeFromTop(18), juce::Justification::centredLeft);
            }
            else if (owner.session.tempoChanged(id))
            {
                badge = content.removeFromBottom(18).withWidth(badgeWidth);
                g.setColour(palette.warning.withAlpha(0.2f));
                g.fillRoundedRectangle(badge.toFloat(), ui::tokens::radius::small);
                g.setColour(palette.warning);
                g.drawText(utf8(strings::editor::badgeTempo), badge, juce::Justification::centred);
                g.setColour(palette.textSecondary);
                g.drawFittedText(caption, content, juce::Justification::topLeft, 1, 1.0f);
            }
            else
            {
                g.drawFittedText(caption, content, juce::Justification::topLeft, 2, 1.0f);
            }
        }
        if (owner.compare.isOn() && (owner.compareA == id || owner.compareB == id))
        {
            // A or B while comparing.
            const auto letter = juce::String(owner.compareA == id ? "A" : "B");
            const auto mark =
                juce::Rectangle<float>(18.0f, 18.0f).withPosition(box.getRight() - 24.0f, box.getBottom() - 24.0f);
            g.setColour(palette.accent);
            g.fillEllipse(mark);
            g.setColour(palette.onAccent);
            g.setFont(juce::Font(look.typography().font(ui::tokens::type::captionStrong)));
            g.drawText(letter, mark, juce::Justification::centred);
        }
        if (hasKeyboardFocus(false))
        {
            g.setColour(palette.accent);
            g.drawRoundedRectangle(box.expanded(1.0f), ui::tokens::radius::medium + 1.0f, 2.0f);
        }
    }

    void resized() override
    {
        play.setBounds(getWidth() - play.idealWidth() - 4, 4, play.idealWidth(), play.idealHeight());
        notesChip.setBounds(getWidth() - ui::NotesChip::chipWidth - 10, getHeight() - ui::NotesChip::chipHeight - 8,
                            ui::NotesChip::chipWidth, ui::NotesChip::chipHeight);
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            showMenu();
            return;
        }
        if (!dragged && !badge.isEmpty() && badge.contains(event.getPosition()))
            owner.fitTake(id); // the Tempo changed badge starts fitting
        else if (!dragged && !missing && getLocalBounds().contains(event.getPosition()))
            owner.cardClicked(id);
        dragged = false;
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragged || missing || event.getDistanceFromDragStart() < dragThreshold)
            return;
        dragged = true;
        // The card lifts and follows the pointer; leaving the window turns it into the system's file drag.
        owner.draggingCard = true;
        owner.startDragging(juce::String("take:") + juce::String(id), this,
                            juce::ScaledImage(createComponentSnapshot(getLocalBounds())), true);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
        {
            if (!missing)
                owner.cardClicked(id);
            return true;
        }
        if (key.isKeyCode(juce::KeyPress::leftKey) || key.isKeyCode(juce::KeyPress::rightKey))
        {
            const int delta = key.isKeyCode(juce::KeyPress::leftKey) ? -1 : 1;
            if (key.getModifiers().isAltDown())
                owner.moveCard(id, delta); // Alt+←/→ reorders
            else
                owner.stepSelection(delta);
            return true;
        }
        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        {
            owner.deleteTake(id, index);
            return true;
        }
        if (key.getTextCharacter() == 'n' || key.getTextCharacter() == 'N')
        {
            owner.notesChipClicked(id); // N: the ♪ chip's click
            return true;
        }
        return false;
    }

private:
    void showMenu()
    {
        juce::PopupMenu menu;
        if (missing)
        {
            menu.addItem(utf8(strings::editor::menuRemove), [this] { owner.deleteTake(id, index); });
        }
        else
        {
            menu.addItem(utf8(strings::editor::menuDetails), [this] { owner.showDetails(id, index, *this); });
            menu.addItem(utf8(strings::editor::menuRefine), [this] { owner.refineTake(id); });
            if (owner.session.tempoChanged(id) && !owner.session.fitting(id))
                menu.addItem(utf8(strings::editor::menuFit), [this] { owner.fitTake(id); });
            menu.addItem(utf8(strings::editor::menuCopy), [this] { owner.copyDescription(id); });
            if (owner.session.canPlace())
                menu.addItem(utf8(strings::editor::place), [this] { owner.placeTake(id, index); });
            const auto state = owner.session.notesState(id);
            const bool ready = state == Session::NotesState::ready;
            menu.addSeparator();
            menu.addItem(utf8(strings::editor::exportAudio), [this] { owner.exportTake(id); });
            menu.addItem(utf8(strings::editor::exportMidi), ready, false, [this] { owner.exportNotes(id, false); });
            menu.addItem(utf8(strings::editor::exportScore), ready, false, [this] { owner.exportNotes(id, true); });
            menu.addItem(utf8(strings::editor::menuShow), [this] { owner.showInFolder(id); });
            menu.addSeparator();
            const bool canWrite = state != Session::NotesState::unavailable && state != Session::NotesState::writing;
            menu.addItem(utf8(strings::editor::menuNotesAgain), canWrite, false,
                         [this] { owner.session.writeNotes(id); });
            if (owner.session.canPlaceNotes())
                menu.addItem(utf8(strings::editor::menuPlaceNotes), ready, false, [this] { owner.placeNotes(id); });
            // Why the notes items are off (UX_SPEC §6.9).
            if (state == Session::NotesState::unavailable)
                menu.addItem(utf8(strings::tips::notesUnavailable.body), false, false, [] {});
            else if (state == Session::NotesState::writing)
                menu.addItem(utf8(strings::phase::notes), false, false, [] {});
            else if (state == Session::NotesState::failed)
                menu.addItem(utf8(strings::editor::reasonNotesFailed), false, false, [] {});
            menu.addSeparator();
            menu.addItem(utf8(strings::editor::deleteTake), [this] { owner.deleteTake(id, index); });
        }
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this));
    }

    void timerCallback() override { repaint(); } // the preview's playhead

    [[nodiscard]] const TakeInfo* findTake() const
    {
        const auto& all = owner.session.takes();
        const auto found = std::ranges::find(all, id, &TakeInfo::id);
        return found == all.end() ? nullptr : &*found;
    }

    // The ♪ chip's state and tooltip (UX_SPEC §5.7), and the notes for the preview once they are written out.
    void refreshNotes()
    {
        const auto state = owner.session.notesState(id);
        notesChip.setVisible(!missing && state != Session::NotesState::unavailable);
        if (state == Session::NotesState::ready)
        {
            if (!notes)
            {
                if (auto read = owner.session.notes(id); read.ok())
                    notes = std::move(read).value();
            }
        }
        else
        {
            notes.reset();
        }
        if (!notes && preview)
        {
            preview = false;
            stopTimer();
        }
        switch (state)
        {
        case Session::NotesState::writing:
            notesChip.setState(ui::NotesChip::State::writing);
            notesChip.setTooltip(ui::tooltipText(strings::tips::notesWriting));
            break;
        case Session::NotesState::ready:
            notesChip.setState(preview ? ui::NotesChip::State::showing : ui::NotesChip::State::ready);
            notesChip.setTooltip(ui::tooltipText(strings::tips::notes));
            break;
        case Session::NotesState::failed:
            notesChip.setState(ui::NotesChip::State::failed);
            notesChip.setTooltip(ui::tooltipText(strings::tips::notesFailed));
            break;
        case Session::NotesState::notWritten:
        case Session::NotesState::unavailable:
            notesChip.setState(ui::NotesChip::State::notWritten);
            notesChip.setTooltip(ui::tooltipText(strings::tips::notesOff));
            break;
        }
    }

    TakesRegion& owner;
    std::string id;
    int index;
    juce::String title;
    juce::String instrument;
    juce::String caption;
    ui::SidemanButton play;
    ui::NotesChip notesChip;
    std::optional<notation::Notes> notes; // the take's notes, while written out
    bool preview = false;
    juce::Rectangle<int> badge; // Tempo changed, while shown
    bool missing = false;
    bool dragged = false;
    static constexpr int badgeWidth = 104;
    static constexpr int previewRate = 30; // playhead repaints per second
};

TakesRegion::TakesRegion(Session& songSession, juce::AudioProcessorValueTreeState& state, ui::Toast& toasts)
    : session(songSession)
    , parameters(state)
    , toast(toasts)
    , monitor(utf8(strings::editor::takes), {utf8(strings::editor::withSong), utf8(strings::editor::alone)},
              ui::SegmentedControl::Size::small)
    , level(utf8(strings::editor::takeLevel), {.minimum = -60.0, .maximum = 12.0, .step = 0.5, .fineStep = 0.1},
            [](double decibels)
            { return juce::String(decibels, 1).replace("-", juce::String::fromUTF8("\xe2\x88\x92")) + " dB"; })
    , place(ui::SidemanButton::Kind::primary, utf8(strings::editor::place))
    , fitAll(ui::SidemanButton::Kind::text, {})
    , muted(ui::SidemanButton::Kind::secondary, utf8(strings::tips::mutedBadge), ui::tokens::icons::muted)
    , compare(utf8(strings::editor::compare))
{
    compare.setTooltip(utf8(strings::editor::compare) + "\n" + utf8(strings::editor::compareBody));
    compare.onChange(
        [this](bool on)
        {
            // On: the selected take is A, the next card clicked is B; off: the take last heard stays selected.
            compareA = on ? session.activeTake() : std::string();
            compareB.clear();
            for (auto& card : cards)
                card->repaint();
        });
    // Takes muted (UX_SPEC §6.9): shown while Take playback is off; a click turns it on (automation may turn it off).
    auto* playbackParameter = parameters.getParameter(SidemanProcessor::playbackEnabledId);
    playback = std::make_unique<juce::ParameterAttachment>(
        *playbackParameter, [this](float value) { muted.setVisible(value < 0.5f); }, nullptr);
    muted.setSmall(true);
    muted.setTooltip(ui::tooltipText(strings::tips::muted));
    muted.onClick = [this]
    {
        playback->setValueAsCompleteGesture(1.0f);
    };
    addChildComponent(muted);
    fitAll.setSmall(true);
    fitAll.onClick = [this]
    {
        for (const auto& take : session.takes())
        {
            if (session.tempoChanged(take.id))
                session.fitTake(take.id);
        }
    };
    // With song plays the song beside the take; Alone mutes the song (the song-monitor parameter).
    auto* monitorParameter = parameters.getParameter(SidemanProcessor::songMonitorId);
    monitor.setSelected(monitorParameter->getValue() >= 0.5f ? 0 : 1, juce::dontSendNotification);
    monitor.onChange([monitorParameter](int index)
                     { monitorParameter->setValueNotifyingHost(index == 0 ? 1.0f : 0.0f); });
    auto* gainParameter = parameters.getParameter(SidemanProcessor::takeGainId);
    level.setValue(static_cast<double>(gainParameter->convertFrom0to1(gainParameter->getValue())),
                   juce::dontSendNotification);
    level.onChange(
        [gainParameter](double decibels)
        { gainParameter->setValueNotifyingHost(gainParameter->convertTo0to1(static_cast<float>(decibels))); });
    monitor.setTooltip(ui::tooltipText(strings::tips::monitor));
    level.setTooltip(ui::tooltipText(strings::tips::level));
    // Place on track acts on the selected take (REAPER); other hosts show the drag hint instead.
    place.setTooltip(utf8(strings::editor::place) + "\n" + utf8(strings::editor::placeBody) + "\n"
                     + utf8(strings::editor::placeTip));
    place.onClick = [this]
    {
        const auto& all = session.takes();
        const auto found = std::ranges::find(all, session.activeTake(), &TakeInfo::id);
        if (found != all.end())
            placeTake(found->id, static_cast<int>(found - all.begin()) + 1);
    };
    addAndMakeVisible(monitor);
    addAndMakeVisible(level);
    addChildComponent(place);
    addChildComponent(fitAll);
    addChildComponent(compare);
    session.changes().addChangeListener(this);
    playback->sendInitialUpdate();
    rebuild();
}

TakesRegion::~TakesRegion()
{
    session.changes().removeChangeListener(this);
}

void TakesRegion::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    rebuild();
    if (const auto failed = session.takeNotesFailure())
    {
        const auto& all = session.takes();
        const auto found = std::ranges::find(all, *failed, &TakeInfo::id);
        if (found != all.end())
        {
            const auto number = static_cast<int>(found - all.begin()) + 1;
            showBanner(utf8(strings::errors::notesFailed).replace("{n}", juce::String(number)));
        }
    }
}

void TakesRegion::rebuild()
{
    const auto& all = session.takes();
    const bool same = all.size() == cards.size()
                      && std::ranges::equal(all, cards, [](const TakeInfo& take, const std::unique_ptr<Card>& card)
                                            { return take.id == card->takeId(); });
    if (!same)
    {
        cards.clear();
        int number = 1;
        for (const auto& take : all)
        {
            auto& card = *cards.emplace_back(std::make_unique<Card>(*this, take, number++));
            addAndMakeVisible(card);
        }
    }
    for (auto& card : cards)
        card->refresh();
    place.setVisible(session.canPlace() && session.takeAudioPresent(session.activeTake()));
    compare.setVisible(all.size() >= 2);
    if (std::ranges::find(all, compareA, &TakeInfo::id) == all.end())
        compareA.clear();
    if (std::ranges::find(all, compareB, &TakeInfo::id) == all.end())
        compareB.clear();
    updateFitting();
    resized();
    repaint();
}

void TakesRegion::deleteTake(const std::string& id, int number)
{
    const auto removed = session.deleteTake(id);
    if (!removed)
        return;
    // Undo for 10 s (UX_SPEC §6.9).
    toast.show(
        utf8(strings::editor::takeDeleted).replace("{n}", juce::String(number)), utf8(strings::editor::undo),
        [this, taken = *removed] { session.restoreTake(taken); }, ui::Toast::longMs);
}

void TakesRegion::copyDescription(const std::string& id)
{
    const auto& all = session.takes();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    if (found == all.end())
        return;
    juce::SystemClipboard::copyTextToClipboard(juce::String(found->captionUsed));
    toast.show(utf8(strings::editor::descriptionCopied));
}

// Fit all, when two or more takes need it, and a fit that failed (UX_SPEC §6.11).
void TakesRegion::updateFitting()
{
    const auto& all = session.takes();
    const auto changed = std::ranges::count_if(all, [this](const TakeInfo& take)
                                               { return session.tempoChanged(take.id) && !session.fitting(take.id); });
    fitAll.setVisible(changed >= 2);
    const auto tempo = juce::String(juce::roundToInt(session.projectTempoAt(0.0).value_or(0.0)));
    const auto label = utf8(strings::editor::fitAll).replace("{bpm}", tempo);
    fitAll.setButtonText(label);
    fitAll.setTooltip(label + "\n" + utf8(strings::editor::fitAllBody));
    if (const auto failed = session.takeFitFailure())
    {
        const auto found = std::ranges::find(all, *failed, &TakeInfo::id);
        const auto number = found == all.end() ? 0 : static_cast<int>(found - all.begin()) + 1;
        showBanner(utf8(strings::errors::fitFailed).replace("{n}", juce::String(number)).replace("{bpm}", tempo));
    }
}

void TakesRegion::cardClicked(const std::string& id)
{
    if (compare.isOn())
    {
        if (compareA.empty())
            compareA = id;
        else if (id != compareA)
            compareB = id; // the next card clicked is B
    }
    session.setActiveTake(id); // A and B switch at the same song position (the player crossfades)
    for (auto& card : cards)
        card->repaint();
}

void TakesRegion::stepSelection(int delta)
{
    if (compare.isOn() && !compareA.empty() && !compareB.empty())
    {
        session.setActiveTake(delta < 0 ? compareA : compareB);
        return;
    }
    const auto& all = session.takes();
    const auto found = std::ranges::find(all, session.activeTake(), &TakeInfo::id);
    const auto index = found == all.end() ? 0 : static_cast<int>(found - all.begin());
    const auto next = std::clamp(index + delta, 0, static_cast<int>(all.size()) - 1);
    if (next >= 0 && std::cmp_less(next, cards.size()))
    {
        cardClicked(all[static_cast<std::size_t>(next)].id);
        cards[static_cast<std::size_t>(next)]->grabKeyboardFocus();
    }
}

void TakesRegion::moveCard(const std::string& id, int delta)
{
    const auto& all = session.takes();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    if (found == all.end())
        return;
    const auto index = static_cast<int>(found - all.begin()) + delta;
    if (index < 0 || std::cmp_greater_equal(index, all.size()))
        return;
    session.moveTake(id, static_cast<std::size_t>(index)); // the cards are rebuilt later, on the announcement
    if (std::cmp_less(index, cards.size()))
        cards[static_cast<std::size_t>(index)]->grabKeyboardFocus();
}

bool TakesRegion::isInterestedInDragSource(const SourceDetails& details)
{
    return details.description.toString().startsWith("take:");
}

std::size_t TakesRegion::insertionIndex(int x) const
{
    std::size_t index = 0;
    for (const auto& card : cards)
    {
        if (x > card->getBounds().getCentreX())
            ++index;
    }
    return index;
}

void TakesRegion::itemDragMove(const SourceDetails& details)
{
    overTrash = trashArea.contains(details.localPosition);
    dropIndex = overTrash ? std::nullopt : std::optional(insertionIndex(details.localPosition.x));
    repaint();
}

void TakesRegion::itemDragExit(const SourceDetails& /*details*/)
{
    dropIndex.reset();
    overTrash = false;
    repaint();
}

void TakesRegion::itemDropped(const SourceDetails& details)
{
    const auto id = details.description.toString().fromFirstOccurrenceOf("take:", false, false).toStdString();
    const auto& all = session.takes();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    draggingCard = false;
    if (found != all.end())
    {
        const auto from = static_cast<std::size_t>(found - all.begin());
        if (overTrash)
        {
            deleteTake(id, static_cast<int>(from) + 1);
        }
        else if (dropIndex)
        {
            // Dropping after its own place moves it one less, as it leaves its slot first.
            const auto to = *dropIndex > from ? *dropIndex - 1 : *dropIndex;
            if (to != from)
                session.moveTake(id, to);
        }
    }
    dropIndex.reset();
    overTrash = false;
    resized();
    repaint();
}

bool TakesRegion::shouldDropFilesWhenDraggedExternally(const SourceDetails& details, juce::StringArray& files,
                                                       bool& canMoveFiles)
{
    draggingCard = false;
    dropIndex.reset();
    repaint();
    const auto description = details.description.toString();
    if (description.startsWith("notes:"))
    {
        // The take's notes as a MIDI file in the exports folder, timed per the settings (UX_SPEC §6.12).
        const auto midi = session.exportMidi(description.fromFirstOccurrenceOf("notes:", false, false).toStdString());
        if (!midi.ok())
            return false;
        files.add(midi.value().getFullPathName());
        canMoveFiles = false;
        return true;
    }
    const auto id = description.fromFirstOccurrenceOf("take:", false, false).toStdString();
    // The take as a WAV at the host's rate, named after it, in the exports folder (UX_SPEC §6.10).
    auto file = session.exportTake(id);
    if (!file.ok())
        return false;
    files.add(file.value().getFullPathName());
    canMoveFiles = false;
    return true;
}

void TakesRegion::dragOperationEnded(const SourceDetails& /*details*/)
{
    draggingCard = false;
    dropIndex.reset();
    overTrash = false;
    repaint();
}

void TakesRegion::fitTake(const std::string& id)
{
    session.fitTake(id);
}

void TakesRegion::refineTake(const std::string& id)
{
    session.refineTake(id); // Describe and Generate follow the session
}

void TakesRegion::placeTake(const std::string& id, int number)
{
    if (const auto placed = session.placeTake(id); !placed.ok())
    {
        showBanner(utf8(strings::errors::placeFailed));
        return;
    }
    toast.show(utf8(strings::editor::takePlaced).replace("{n}", juce::String(number)));
}

void TakesRegion::showDetails(const std::string& id, int number, juce::Component& card)
{
    const auto& all = session.takes();
    const auto found = std::ranges::find(all, id, &TakeInfo::id);
    if (found == all.end())
        return;
    auto details = std::make_unique<TakeDetails>(
        *found, number, [this, id] { copyDescription(id); }, [this, id] { refineTake(id); });
    juce::CallOutBox::launchAsynchronously(std::move(details), card.getScreenBounds(), nullptr);
}

void TakesRegion::showInFolder(const std::string& id)
{
    if (auto file = session.exportTake(id); file.ok())
        file.value().revealToUser();
}

void TakesRegion::exportTake(const std::string& id)
{
    const auto name = juce::File::createLegalFileName(juce::String(session.exportName(id))) + ".wav";
    chooser = std::make_unique<juce::FileChooser>(utf8(strings::editor::exportAudio),
                                                  session.exportsFolder().getChildFile(name), "*.wav");
    chooser->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, id, safe = juce::Component::SafePointer<TakesRegion>(this)](const juce::FileChooser& chosen)
        {
            const auto target = chosen.getResult();
            if (safe.getComponent() == nullptr || target == juce::File())
                return;
            saveTake(id, target);
        });
}

void TakesRegion::saveTake(const std::string& id, const juce::File& target)
{
    if (const auto saved = session.exportTake(id, target); saved.ok())
    {
        toast.show(utf8(strings::editor::exportSaved).replace("{file name}", target.getFileName()),
                   utf8(strings::common::showInFolder), [target] { target.revealToUser(); });
        return;
    }
    showBanner(utf8(strings::errors::exportFailed)
                   .replace("{file name}", target.getFileName())
                   .replace("{reason}", utf8(strings::errors::exportReason)));
}

void TakesRegion::notesChipClicked(const std::string& id)
{
    const auto state = session.notesState(id);
    if (state == Session::NotesState::ready)
    {
        const auto card = std::ranges::find(cards, id, &Card::takeId);
        if (card != cards.end())
            (*card)->togglePreview();
    }
    else if (state == Session::NotesState::notWritten || state == Session::NotesState::failed)
    {
        session.writeNotes(id);
    }
}

void TakesRegion::startNotesDrag(const std::string& id, juce::Component& chip)
{
    if (session.notesState(id) != Session::NotesState::ready)
        return;
    startDragging(juce::String("notes:") + juce::String(id), &chip,
                  juce::ScaledImage(chip.createComponentSnapshot(chip.getLocalBounds())), true);
}

void TakesRegion::exportNotes(const std::string& id, bool score)
{
    const auto extension = juce::String(score ? ".musicxml" : ".mid");
    const auto name = juce::File::createLegalFileName(juce::String(session.exportName(id))) + extension;
    chooser =
        std::make_unique<juce::FileChooser>(utf8(score ? strings::editor::exportScore : strings::editor::exportMidi),
                                            session.exportsFolder().getChildFile(name), "*" + extension);
    chooser->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, id, score, safe = juce::Component::SafePointer<TakesRegion>(this)](const juce::FileChooser& chosen)
        {
            const auto target = chosen.getResult();
            if (safe.getComponent() == nullptr || target == juce::File())
                return;
            const auto saved = score ? session.exportScore(id, target) : session.exportMidi(id, target);
            if (saved.ok())
            {
                toast.show(utf8(strings::editor::exportSaved).replace("{file name}", target.getFileName()),
                           utf8(strings::common::showInFolder), [target] { target.revealToUser(); });
                return;
            }
            showBanner(utf8(strings::errors::exportFailed)
                           .replace("{file name}", target.getFileName())
                           .replace("{reason}", utf8(strings::errors::exportReason)));
        });
}

void TakesRegion::placeNotes(const std::string& id)
{
    if (const auto placed = session.placeNotes(id); !placed.ok())
    {
        showBanner(utf8(strings::errors::placeNotesFailed));
        return;
    }
    toast.show(utf8(strings::editor::notesPlaced));
}

void TakesRegion::showBanner(const juce::String& message)
{
    banner = std::make_unique<ui::Banner>(ui::Banner::Level::error, message, juce::StringArray{});
    banner->onDismiss(
        [this]
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<TakesRegion>(this)]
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

void TakesRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    g.setColour(look.palette().textSecondary);
    if (cards.empty())
    {
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
        g.drawText(utf8(strings::editor::takesEmpty), getLocalBounds().withTrimmedTop(36),
                   juce::Justification::centred);
        return;
    }
    // In other hosts the drag hint takes Place on track's place.
    if (!session.canPlace())
    {
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        const int left = (compare.isVisible() ? compare.getRight() : level.getRight()) + (2 * gap);
        g.drawText(utf8(strings::editor::dragHint), getLocalBounds().removeFromTop(controlsHeight).withLeft(left),
                   juce::Justification::centredRight);
    }
    if (draggingCard)
    {
        // While a card is dragged: where it would go, and the trash zone at the tray's right end.
        const auto& palette = look.palette();
        if (dropIndex)
        {
            const int x = *dropIndex < cards.size() ? cards[*dropIndex]->getX() - (gap / 2)
                                                    : cards.back()->getRight() + (gap / 2);
            g.setColour(palette.accent);
            g.fillRect(x - 1, cards.front()->getY(), 2, cards.front()->getHeight());
        }
        g.setColour(overTrash ? palette.danger.withAlpha(0.3f) : palette.surface2);
        g.fillRoundedRectangle(trashArea.toFloat(), ui::tokens::radius::medium);
        g.setColour(palette.danger);
        g.drawRoundedRectangle(trashArea.toFloat().reduced(1.0f), ui::tokens::radius::medium, 1.0f);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawFittedText(utf8(strings::editor::trashZone), trashArea.reduced(gap), juce::Justification::centred, 2,
                         1.0f);
    }
}

void TakesRegion::resized()
{
    auto area = getLocalBounds();
    auto controls = area.removeFromTop(controlsHeight);
    monitor.setBounds(controls.removeFromLeft(monitor.idealWidth())
                          .withSizeKeepingCentre(monitor.idealWidth(), monitor.idealHeight()));
    controls.removeFromLeft(gap * 2);
    level.setBounds(controls.removeFromLeft(levelWidth));
    controls.removeFromLeft(gap * 2);
    compare.setBounds(controls.removeFromLeft(compare.idealWidth()));
    place.setBounds(
        controls.removeFromRight(place.idealWidth()).withSizeKeepingCentre(place.idealWidth(), place.idealHeight()));
    if (place.isVisible())
        controls.removeFromRight(gap);
    fitAll.setBounds(
        controls.removeFromRight(fitAll.idealWidth()).withSizeKeepingCentre(fitAll.idealWidth(), fitAll.idealHeight()));
    controls.removeFromRight(gap);
    muted.setBounds(
        controls.removeFromRight(muted.idealWidth()).withSizeKeepingCentre(muted.idealWidth(), muted.idealHeight()));
    area.removeFromTop(4);
    if (banner != nullptr)
    {
        banner->setBounds(area.withHeight(banner->idealHeight(area.getWidth())));
        banner->toFront(false);
    }
    trashArea = area.removeFromRight(trashWidth);
    area.removeFromRight(gap);
    for (auto& card : cards)
    {
        card->setBounds(area.removeFromLeft(cardWidth));
        area.removeFromLeft(gap);
    }
}
} // namespace sideman
