#include "editor/Regions.h"

#include "ui/Format.h"
#include "ui/NotesChip.h"
#include "ui/PianoRoll.h"

#include "SidemanProcessor.h"
#include "ui/Strings.h"
#include "ui/Theme.h"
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
constexpr int cardWidth = 232;
constexpr int cardHeight = 48; // design/reference/59
constexpr int headHeight = 28; // the tray's header and footer rows (the prototype's tray-head and tray-foot)
constexpr int levelWidth = 180;
constexpr int levelIcon = 14;
constexpr int rowGap = 12;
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
        , more(ui::SidemanButton::Kind::icon, utf8(strings::editor::moreActions), ui::tokens::icons::more)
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
        more.setSmall(true);
        more.setTooltip(utf8(strings::editor::moreActions));
        more.onClick = [this]
        {
            showMenu();
        };
        addAndMakeVisible(more);
        notesChip.setOnClick([this] { owner.notesChipClicked(id); });
        notesChip.setOnDragStart([this] { owner.startNotesDrag(id, notesChip); });
        addChildComponent(notesChip);
        refresh();
    }

    [[nodiscard]] const std::string& takeId() const noexcept { return id; }

    // A list item for screen readers: pressing it chooses the take (UX_SPEC §11).
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler>(
            *this, juce::AccessibilityRole::listItem,
            juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press,
                                                   [this]
                                                   {
                                                       if (!missing)
                                                           owner.cardClicked(id);
                                                   }));
    }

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
        // What a screen reader reads for the card (UX_SPEC §11).
        const auto& all = owner.session.takes();
        if (const auto take = std::ranges::find(all, id, &TakeInfo::id); take != all.end())
        {
            const char* notesWords = strings::a11y::noNotesState;
            switch (owner.session.notesState(id))
            {
            case Session::NotesState::ready:
                notesWords = strings::a11y::notesReadyState;
                break;
            case Session::NotesState::writing:
                notesWords = strings::a11y::notesWritingState;
                break;
            case Session::NotesState::failed:
                notesWords = strings::a11y::notesFailedState;
                break;
            case Session::NotesState::notWritten:
            case Session::NotesState::unavailable:
                break;
            }
            setDescription(
                utf8(strings::a11y::card)
                    .replace("{instrument}", instrument)
                    .replace("{quality}", qualityName(take->quality))
                    .replace("{length}", ui::minutesAndSeconds(take->lengthSeconds))
                    .replace("{notes}", utf8(notesWords))
                    .replace("{selected}", utf8(owner.session.activeTake() == id ? strings::a11y::selected
                                                                                 : strings::a11y::notSelected)));
        }
        repaint();
    }

    // The card of design/reference/59: ▶ (REAPER) on the left; the number, instrument, quality and length over the
    // waveform; ⋯ at the top right and the ♪ chip at the bottom right. Badges and progress sit on the waveform.
    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &owner.fallbackLook.get());
        const auto& palette = look.palette();
        const auto box = getLocalBounds().toFloat().reduced(1.0f);
        const bool active = owner.session.activeTake() == id;
        g.setColour(palette.surface2);
        g.fillRoundedRectangle(box, ui::tokens::radius::medium);
        g.setColour(active ? palette.accent : palette.hairline);
        g.drawRoundedRectangle(box, ui::tokens::radius::medium, active ? 2.0f : 1.0f);
        paintHeader(g, look);
        const auto wave = waveArea();
        if (missing)
        {
            g.setColour(palette.hairline);
            g.drawHorizontalLine(wave.getCentreY(), static_cast<float>(wave.getX()),
                                 static_cast<float>(wave.getRight()));
            paintPill(g, look, wave, {}, utf8(strings::editor::audioMissing), palette.warning);
        }
        else if (preview && notes)
        {
            const auto* take = findTake();
            const double length = take != nullptr ? take->lengthSeconds : 0.0;
            std::optional<double> playhead;
            if (take != nullptr && active)
                playhead = owner.session.playhead().seconds - take->startSeconds;
            ui::paintPianoRoll(g, wave.toFloat(), *notes, length, playhead, palette);
        }
        else
        {
            paintWaveform(g, wave, active ? palette.accent : palette.textSecondary);
            paintWaveOverlay(g, look, wave);
        }
        if (hasKeyboardFocus(false))
        {
            g.setColour(palette.accent);
            g.drawRoundedRectangle(box.expanded(1.0f), ui::tokens::radius::medium + 1.0f, 2.0f);
        }
    }

    void resized() override
    {
        play.setBounds(6, (getHeight() - playSize) / 2, playSize, playSize);
        more.setBounds(getWidth() - moreWidth - 4, 3, moreWidth, headerHeight);
        notesChip.setBounds(getWidth() - ui::NotesChip::chipWidth - 6, getHeight() - ui::NotesChip::chipHeight - 4,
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
        if (key == juce::KeyPress::homeKey || key == juce::KeyPress::endKey)
        {
            // Home and End: the first or last take (UX_SPEC §10).
            owner.stepSelection(key == juce::KeyPress::homeKey ? -static_cast<int>(owner.cards.size())
                                                               : static_cast<int>(owner.cards.size()));
            return true;
        }
        if (key == juce::KeyPress('c', juce::ModifierKeys::commandModifier, 0))
        {
            owner.copyDescription(id); // Ctrl/Cmd+C copies the take's description (UX_SPEC §10)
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

    [[nodiscard]] int contentLeft() const { return play.isVisible() ? play.getRight() + 6 : 10; }

    [[nodiscard]] juce::Rectangle<int> waveArea() const
    {
        const int left = contentLeft();
        return {left, headerHeight + 6, getWidth() - left - ui::NotesChip::chipWidth - 12, waveHeight};
    }

    // "1  [instrument]  Good  0:14  [A]"
    void paintHeader(juce::Graphics& g, const ui::SidemanLookAndFeel& look) const
    {
        const auto& palette = look.palette();
        const auto* take = findTake();
        auto row = juce::Rectangle<int>(contentLeft(), 3, getWidth() - contentLeft() - moreWidth - 8, headerHeight);
        const juce::Font strong(look.typography().font(ui::tokens::type::captionStrong));
        const juce::Font small(look.typography().font(ui::tokens::type::caption));
        const auto number = juce::String(index);
        g.setColour(palette.textPrimary);
        g.setFont(strong);
        const auto numberWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(strong, number)) + 6;
        g.drawText(number, row.removeFromLeft(numberWidth), juce::Justification::centredLeft);
        if (take != nullptr)
        {
            if (const auto drawable = ui::icon(iconFor(take->instrument), palette.textSecondary))
                drawable->drawWithin(g, row.removeFromLeft(iconSize).toFloat().withSizeKeepingCentre(13.0f, 13.0f),
                                     juce::RectanglePlacement::centred, 1.0f);
            row.removeFromLeft(5);
            const auto label = qualityLabel(take->quality) + "  " + ui::minutesAndSeconds(take->lengthSeconds);
            g.setColour(palette.textSecondary);
            g.setFont(small);
            const auto labelWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(small, label)) + 6;
            g.drawText(label, row.removeFromLeft(labelWidth), juce::Justification::centredLeft);
        }
        if (owner.compare.getToggleState() && (owner.compareA == id || owner.compareB == id))
        {
            // A or B while comparing.
            const auto mark = row.removeFromLeft(18).toFloat().withSizeKeepingCentre(18.0f, 16.0f);
            g.setColour(palette.accentFill);
            g.fillRoundedRectangle(mark, ui::tokens::radius::small);
            g.setColour(palette.onAccent);
            g.setFont(strong);
            g.drawText(juce::String(owner.compareA == id ? "A" : "B"), mark, juce::Justification::centred);
        }
    }

    void paintWaveform(juce::Graphics& g, juce::Rectangle<int> wave, juce::Colour colour) const
    {
        const auto& peaks = owner.session.takeOverview(id);
        if (peaks.empty() || wave.getWidth() <= 0)
            return;
        g.setColour(colour);
        const auto centre = static_cast<float>(wave.getCentreY());
        const float half = static_cast<float>(wave.getHeight()) / 2.0f;
        for (int x = 0; x < wave.getWidth(); x += 2)
        {
            const auto at = static_cast<std::size_t>(x) * peaks.size() / static_cast<std::size_t>(wave.getWidth());
            const float height = std::max(1.0f, peaks[std::min(at, peaks.size() - 1)] * half);
            g.fillRect(static_cast<float>(wave.getX() + x), centre - height, 1.0f, height * 2.0f);
        }
    }

    // Fitting, or the Tempo changed badge (a click starts fitting), on the waveform.
    void paintWaveOverlay(juce::Graphics& g, const ui::SidemanLookAndFeel& look, juce::Rectangle<int> wave)
    {
        const auto& palette = look.palette();
        if (owner.session.fitting(id))
        {
            // The old version keeps playing until the fitted one is ready (UX_SPEC §6.11).
            const auto tempo = owner.session.projectTempoAt(0.0).value_or(0.0);
            paintPill(g, look, wave, {},
                      utf8(strings::phase::fitting).replace("{bpm}", juce::String(juce::roundToInt(tempo))),
                      palette.textPrimary);
        }
        else if (owner.session.tempoChanged(id))
        {
            badge = paintPill(g, look, wave, ui::tokens::icons::tempoChanged, utf8(strings::editor::badgeTempo),
                              palette.textPrimary);
        }
    }

    // A dark pill with an optional icon and a text at the left of `area`; returns its bounds.
    static juce::Rectangle<int> paintPill(juce::Graphics& g, const ui::SidemanLookAndFeel& look,
                                          juce::Rectangle<int> area, std::string_view iconName,
                                          const juce::String& text, juce::Colour ink)
    {
        const auto& palette = look.palette();
        const juce::Font font(look.typography().font(ui::tokens::type::caption));
        const int iconWidth = iconName.empty() ? 0 : iconSize + 2;
        const int width = std::min(area.getWidth(), juce::roundToInt(juce::GlyphArrangement::getStringWidth(font, text))
                                                        + iconWidth + 12);
        auto pill = area.withWidth(width).withSizeKeepingCentre(width, pillHeight).withX(area.getX());
        g.setColour(palette.background.withAlpha(0.9f));
        g.fillRoundedRectangle(pill.toFloat(), static_cast<float>(pillHeight) / 2.0f);
        auto inner = pill.reduced(6, 0);
        if (!iconName.empty())
        {
            if (const auto drawable = ui::icon(iconName, ink))
                drawable->drawWithin(g, inner.removeFromLeft(iconSize).toFloat().withSizeKeepingCentre(12.0f, 12.0f),
                                     juce::RectanglePlacement::centred, 1.0f);
            inner.removeFromLeft(2);
        }
        g.setColour(ink);
        g.setFont(font);
        g.drawText(text, inner, juce::Justification::centredLeft);
        return pill;
    }

    [[nodiscard]] static juce::String qualityLabel(const std::string& quality)
    {
        if (quality == "draft")
            return utf8(strings::editor::draft);
        if (quality == "best")
            return utf8(strings::editor::best);
        return utf8(strings::editor::good);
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
    ui::SidemanButton more; // ⋯: the take menu
    ui::NotesChip notesChip;
    std::optional<notation::Notes> notes; // the take's notes, while written out
    bool preview = false;
    juce::Rectangle<int> badge; // Tempo changed, while shown
    bool missing = false;
    bool dragged = false;
    static constexpr int previewRate = 30; // playhead repaints per second
    static constexpr int playSize = 24;
    static constexpr int moreWidth = 22;
    static constexpr int headerHeight = 18;
    static constexpr int waveHeight = 18;
    static constexpr int iconSize = 14;
    static constexpr int pillHeight = 18;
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
    , compare(ui::SidemanButton::Kind::toggle, utf8(strings::editor::compare), ui::tokens::icons::compare)
    , knownTakes(songSession.takes().size())
{
    compare.setTooltip(utf8(strings::editor::compare) + "\n" + utf8(strings::editor::compareBody));
    compare.onClick = [this]
    {
        // On: the selected take is A, the next card clicked is B; off: the take last heard stays selected.
        compareA = compare.getToggleState() ? session.activeTake() : std::string();
        compareB.clear();
        for (auto& card : cards)
            card->repaint();
    };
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
    // The cards scroll sideways when there are more than fit; only the horizontal bar shows.
    tray.setViewedComponent(&cardRow, false);
    tray.setScrollBarsShown(false, true);
    tray.setScrollBarThickness(6);
    tray.setWantsKeyboardFocus(false);
    addAndMakeVisible(tray);
    place.setSmall(true);
    for (const auto& take : session.takes())
    {
        if (session.notesState(take.id) == Session::NotesState::ready)
            notesAnnounced.insert(take.id);
    }
    session.changes().addChangeListener(this);
    playback->sendInitialUpdate();
    rebuild();
    startTimerHz(2);
}

TakesRegion::~TakesRegion()
{
    stopTimer();
    session.changes().removeChangeListener(this);
}

void TakesRegion::timerCallback()
{
    if (const bool hint = session.pressPlayHint(); hint != pressPlayShown)
    {
        pressPlayShown = hint;
        repaint(footArea);
    }
}

void TakesRegion::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    announceChanges();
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

void TakesRegion::announceChanges()
{
    // Takes that arrived, and notes that are ready (UX_SPEC §9.5).
    const auto& all = session.takes();
    if (all.size() > knownTakes)
    {
        const auto added = all.size() - knownTakes;
        announcer->say(added == 1 ? utf8(strings::a11y::takeReady)
                                  : utf8(strings::a11y::takesReady).replace("{count}", juce::String(added)));
    }
    knownTakes = all.size();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const bool ready = session.notesState(all[i].id) == Session::NotesState::ready;
        if (ready && notesAnnounced.insert(all[i].id).second)
            announcer->say(utf8(strings::a11y::notesReady).replace("{n}", juce::String(i + 1)));
        if (!ready)
            notesAnnounced.erase(all[i].id);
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
            cardRow.addAndMakeVisible(card);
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
    announcer->say(utf8(strings::a11y::deleted).replace("{n}", juce::String(number)));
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
    if (compare.getToggleState())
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
    if (compare.getToggleState() && !compareA.empty() && !compareB.empty())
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
        reveal(static_cast<std::size_t>(next));
        if (auto& card = *cards[static_cast<std::size_t>(next)]; card.isShowing())
            card.grabKeyboardFocus();
    }
}

bool TakesRegion::selectNeighbour(int delta)
{
    if (cards.empty())
        return false;
    stepSelection(delta);
    return true;
}

bool TakesRegion::toggleSelectedNotes()
{
    const auto& all = session.takes();
    if (std::ranges::find(all, session.activeTake(), &TakeInfo::id) == all.end())
        return false;
    notesChipClicked(session.activeTake());
    return true;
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
        if (x > boundsHere(*card).getCentreX())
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
    announcer->say(utf8(strings::a11y::placed).replace("{n}", juce::String(number)));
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
    const auto& palette = look.palette();
    // "Takes" with the count (UX_SPEC §3.2).
    const juce::Font heading(look.typography().font(ui::tokens::type::sectionHeading));
    const auto title = utf8(strings::editor::takes).toUpperCase();
    g.setColour(palette.textSecondary);
    g.setFont(heading);
    g.drawText(title, headArea, juce::Justification::centredLeft);
    if (!cards.empty())
    {
        const int x = headArea.getX() + juce::roundToInt(juce::GlyphArrangement::getStringWidth(heading, title)) + 6;
        g.setColour(palette.textPrimary);
        g.drawText(juce::String(cards.size()), headArea.withLeft(x), juce::Justification::centredLeft);
    }
    if (auto icon = ui::icon(ui::tokens::icons::level, palette.textSecondary))
        icon->drawWithin(g,
                         juce::Rectangle<int>(level.getX() - levelIcon - 6, level.getY(), levelIcon, level.getHeight())
                             .toFloat()
                             .withSizeKeepingCentre(static_cast<float>(levelIcon), static_cast<float>(levelIcon)),
                         juce::RectanglePlacement::centred, 1.0f);
    if (cards.empty())
    {
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
        g.drawText(utf8(strings::editor::takesEmpty), tray.getBounds(), juce::Justification::centred);
        return;
    }
    // The footer: the Press Play hint at the left; in other hosts the drag hint takes Place on track's place.
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
    g.setColour(palette.textSecondary);
    if (pressPlayShown)
    {
        const auto& all = session.takes();
        const auto active = std::ranges::find(all, session.activeTake(), &TakeInfo::id);
        const int number = active != all.end() ? static_cast<int>(active - all.begin()) + 1 : 1;
        g.drawText(utf8(strings::editor::pressPlay).replace("{n}", juce::String(number)), footArea,
                   juce::Justification::centredLeft);
    }
    if (!session.canPlace())
        g.drawText(utf8(strings::editor::dragHint), footArea, juce::Justification::centredRight);
    if (draggingCard)
    {
        // While a card is dragged: where it would go, and the trash zone over the tray's right end.
        if (dropIndex)
        {
            const int x = *dropIndex < cards.size() ? boundsHere(*cards[*dropIndex]).getX() - (gap / 2)
                                                    : boundsHere(*cards.back()).getRight() + (gap / 2);
            g.setColour(palette.accent);
            g.fillRect(x - 1, boundsHere(*cards.front()).getY(), 2, cardHeight);
        }
    }
}

void TakesRegion::paintOverChildren(juce::Graphics& g)
{
    if (!draggingCard)
        return;
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    g.setColour(palette.background.interpolatedWith(palette.danger, overTrash ? 0.25f : 0.1f));
    g.fillRoundedRectangle(trashArea.toFloat(), ui::tokens::radius::medium);
    g.setColour(palette.danger);
    g.drawRoundedRectangle(trashArea.toFloat().reduced(1.0f), ui::tokens::radius::medium, 1.5f);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::captionStrong)));
    g.drawFittedText(utf8(strings::editor::trashZone), trashArea.reduced(gap), juce::Justification::centred, 2, 1.0f);
}

void TakesRegion::resized()
{
    auto area = getLocalBounds();
    headArea = area.removeFromTop(headHeight);
    footArea = area.removeFromBottom(headHeight);
    area.reduce(0, 2);

    // The header: from the right, Compare, the take level, With song / Alone, Takes muted and Fit all.
    auto controls = headArea;
    const auto centred = [&controls](juce::Component& component, int width, int height)
    {
        component.setBounds(controls.removeFromRight(width).withSizeKeepingCentre(width, height));
        if (component.isVisible())
            controls.removeFromRight(rowGap);
    };
    centred(compare, compare.idealWidth(), compare.idealHeight());
    level.setBounds(controls.removeFromRight(levelWidth));
    controls.removeFromRight(levelIcon + 6 + rowGap);
    centred(monitor, monitor.idealWidth(), monitor.idealHeight());
    centred(muted, muted.idealWidth(), muted.idealHeight());
    centred(fitAll, fitAll.idealWidth(), fitAll.idealHeight());
    place.setBounds(footArea.withLeft(footArea.getRight() - place.idealWidth())
                        .withSizeKeepingCentre(place.idealWidth(), place.idealHeight())
                        .withRightX(footArea.getRight()));

    if (banner != nullptr)
    {
        banner->setBounds(area.withHeight(banner->idealHeight(area.getWidth())));
        banner->toFront(false);
    }
    // The cards use the whole width; while one is dragged, the trash zone covers the tray's right end.
    trashArea = area.withLeft(area.getRight() - trashWidth);
    tray.setBounds(area);
    int x = 0;
    for (auto& card : cards)
    {
        card->setBounds(x, 0, cardWidth, cardHeight);
        x += cardWidth + gap;
    }
    cardRow.setSize(std::max(x - gap, 0), cardHeight);
}

juce::Rectangle<int> TakesRegion::boundsHere(const Card& card) const
{
    return getLocalArea(&card, card.getLocalBounds());
}

void TakesRegion::reveal(std::size_t index)
{
    if (index >= cards.size())
        return;
    const auto bounds = cards[index]->getBounds(); // in the row
    const auto view = tray.getViewPosition();
    const int width = tray.getViewWidth();
    if (bounds.getX() < view.x)
        tray.setViewPosition(bounds.getX(), view.y);
    else if (bounds.getRight() > view.x + width)
        tray.setViewPosition(bounds.getRight() - width, view.y);
}
} // namespace sideman
