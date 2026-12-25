#pragma once

#include "ModelSetup.h"
#include "Session.h"
#include "SidemanCore.h"
#include "common/Json.h"
#include "ui/Accessible.h"
#include "ui/BalanceDots.h"
#include "ui/Banner.h"
#include "ui/Buttons.h"
#include "ui/CheckLine.h"
#include "ui/InstrumentTiles.h"
#include "ui/PhaseList.h"
#include "ui/ProgressRing.h"
#include "ui/SegmentedControl.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/SongChip.h"
#include "ui/SuggestionCard.h"
#include "ui/Toast.h"
#include "ui/Toggle.h"
#include "ui/ValueSlider.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sideman
{
// The icon of an instrument's tile (its request track name).
std::string_view iconFor(std::string_view track);

// The editor's regions (UX_SPEC §3), each following the session (plan §5; tasks P7.2–P7.6). Message thread only.

// Header: the name and the engine status chip (UX_SPEC §3.2, §5.1).
class HeaderBar final
    : public juce::Component
    , private juce::ChangeListener
{
public:
    HeaderBar(SidemanCore& sidemanCore, ModelSetup& modelSetup);

    // The Settings button was pressed.
    void onSettings(std::function<void()> handler) { settingsPressed = std::move(handler); }

    // Focus back on the Settings button when Settings closes (UX_SPEC §3.3, §11).
    void focusSettings();

    ~HeaderBar() override;

    HeaderBar(const HeaderBar&) = delete;
    HeaderBar& operator=(const HeaderBar&) = delete;
    HeaderBar(HeaderBar&&) = delete;
    HeaderBar& operator=(HeaderBar&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    // The status chip: a button that opens the engine popover (UX_SPEC §6.1.5).
    class Chip final : public juce::Button
    {
    public:
        explicit Chip(HeaderBar& header);
        void paintButton(juce::Graphics& g, bool highlighted, bool down) override;
        [[nodiscard]] int idealWidth() const;

    private:
        HeaderBar& owner;
    };

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void showEnginePopover();

    SidemanCore& core;
    ModelSetup& setup;
    Chip chip;
    ui::SidemanButton restart;
    ui::SidemanButton settings;
    std::function<void()> settingsPressed;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The welcome card (UX_SPEC §6.1.1): over the Listen and Describe regions while the sound engine's files for this
// computer are missing and the user has not chosen "Not now".
class WelcomeCard final
    : public juce::Component
    , private juce::ChangeListener
{
public:
    explicit WelcomeCard(ModelSetup& modelSetup);
    ~WelcomeCard() override;

    WelcomeCard(const WelcomeCard&) = delete;
    WelcomeCard& operator=(const WelcomeCard&) = delete;
    WelcomeCard(WelcomeCard&&) = delete;
    WelcomeCard& operator=(WelcomeCard&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct Line
    {
        juce::String text;
        juce::Font font;
        juce::Colour colour;
        int gapBefore = 0;
    };

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void update();
    [[nodiscard]] std::vector<Line> lines() const;
    // What's included: the components and the sketch performer's note.
    [[nodiscard]] static std::vector<Line> detailLines(const ModelSetup::Report& report,
                                                       const ui::SidemanLookAndFeel& look);
    [[nodiscard]] juce::Rectangle<int> cardBounds() const;
    [[nodiscard]] int contentHeight(int width) const;

    ModelSetup& setup;
    ui::SidemanButton download;
    ui::SidemanButton notNow;
    ui::SidemanButton included;
    ui::SidemanButton openFolder;
    bool showDetails = false;
    bool enoughSpace = true;
    juce::Rectangle<int> textArea;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Settings (UX_SPEC §6.13; task P7.7): a slide-over from the right edge under the header with the sound engine's
// components, Performance (the engine's settings), Takes, Appearance and About. Esc or × closes it.
class SettingsPanel final
    : public juce::Component
    , private juce::ChangeListener
{
public:
    SettingsPanel(ModelSetup& modelSetup, SidemanCore& sidemanCore, Session& songSession, ui::Toast& toasts);
    ~SettingsPanel() override;

    SettingsPanel(const SettingsPanel&) = delete;
    SettingsPanel& operator=(const SettingsPanel&) = delete;
    SettingsPanel(SettingsPanel&&) = delete;
    SettingsPanel& operator=(SettingsPanel&&) = delete;

    static constexpr int width = 360;

    // Called when × or Esc closes it.
    void onClose(std::function<void()> handler) { closed = std::move(handler); }

    // Called when Help → How to describe a part asks for the guide.
    void onGuide(std::function<void()> handler) { guideOpener = std::move(handler); }

    void openGuide();

    // Reads the engine's settings again (when the panel opens).
    void refresh();
    // Puts keyboard focus on the close button, so that Esc closes the panel.
    void focusClose();
    void requestClose();

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    class Body;

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    ModelSetup& setup;
    std::function<void()> closed;
    std::function<void()> guideOpener;
    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    ui::SidemanButton close;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The "How to describe a part" guide (UX_SPEC §7.5; task P7.4): a slide-over for the selected instrument with the
// instruments as a compact switcher, the four dimensions with examples, what works well and what to avoid, and two
// vague → specific examples that load into the description. Esc or × closes it.
class GuidePanel final
    : public juce::Component
    , private juce::ChangeListener
{
public:
    GuidePanel(Session& songSession, SidemanCore& sidemanCore);
    ~GuidePanel() override;

    GuidePanel(const GuidePanel&) = delete;
    GuidePanel& operator=(const GuidePanel&) = delete;
    GuidePanel(GuidePanel&&) = delete;
    GuidePanel& operator=(GuidePanel&&) = delete;

    static constexpr int width = 360;

    // Called when × or Esc closes it.
    void onClose(std::function<void()> handler) { closed = std::move(handler); }

    // Called with the specific example the user clicked.
    void onUseExample(std::function<void(const juce::String&)> handler);
    // Asks the engine for the selected instrument's guide (when the panel opens or the instrument changes).
    void refresh();
    // Puts keyboard focus on the close button, so that Esc closes the panel.
    void focusClose();
    void requestClose();

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    class Body;

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    Session& session;
    SidemanCore& core;
    std::function<void()> closed;
    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    ui::SidemanButton close;
    std::string shownFor; // the instrument whose guide is shown
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Listen: the ways in, or the song card (UX_SPEC §3.2, §6.1–§6.5).
class ListenRegion final
    : public juce::Component
    , public juce::SettableTooltipClient
    , public juce::FileDragAndDropTarget
    , private juce::ChangeListener
    , private juce::Timer
{
public:
    ListenRegion(Session& songSession, ModelSetup& modelSetup, ui::Toast& toasts);
    ~ListenRegion() override;

    ListenRegion(const ListenRegion&) = delete;
    ListenRegion& operator=(const ListenRegion&) = delete;
    ListenRegion(ListenRegion&&) = delete;
    ListenRegion& operator=(ListenRegion&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void update();
    // Opens DAW_SETUP.md from the plugin's package (UX_SPEC §6.3); a banner when the installation lacks it.
    void openSetupGuide();
    void showError(const Error& error, const juce::String& fileName, bool fromListening = false);
    // After a drop: where does the audio start (UX_SPEC §6.4)?
    void askStart(const juce::File& file);
    // The key chip's chooser: Let Sideman decide, or one of the 24 major and minor keys (UX_SPEC §7.6).
    void chooseKey();
    void useFile(const juce::File& file, double startSeconds);
    // Listen while playing: the pulsing dot and the live waveform move while it waits or listens.
    void timerCallback() override;
    void paintListening(juce::Graphics& g, juce::Rectangle<int> area) const;
    // The download strip (UX_SPEC §5.2) and a failed download's banner (§6.1.4).
    void updateDownload();
    void showDownloadError();
    [[nodiscard]] bool stripShown() const;
    void paintStrip(juce::Graphics& g) const;
    void describeSong(const Session::Song& song, Session::SongState before);
    void showChipWarnings(const Session::Song& song);
    void showKey(const Session::Song& song);
    void showKeyChanges(const Session::Song& song);
    void showTrackPicker();
    // "What Sideman heard" (UX_SPEC §6.5): the full description from listening, from the style chip.
    void showHeard();
    void finishReplacing(const Session::Song& song);
    // The song card, or the ways in while there is no song or the user is replacing it (UX_SPEC §6.5).
    [[nodiscard]] bool songShown() const;
    // What Grab from project would read, under its button (UX_SPEC §6.2); true when it changed.
    bool updateGrabCaption();

    Session& session;
    ModelSetup& setup;
    ui::Toast& toast;
    ui::SidemanButton stripAction;
    std::unique_ptr<ui::Banner> downloadBanner;
    enum class Drag
    {
        none,
        valid,
        invalid,
    };
    Drag drag = Drag::none;
    juce::String dragType; // the file type that cannot be used
    std::string bannerFor; // the error the download banner shows
    juce::Rectangle<int> stripArea;
    ui::SidemanButton grab;
    ui::SidemanButton pickTracks; // ▾ beside Grab: the tracks Sideman hears (REAPER)
    ui::SidemanButton listen;
    ui::SidemanButton stopListening;
    ui::SidemanButton cancelListening;
    ui::SidemanButton setupGuide; // How to set it up, beside the hint that nothing reaches the Song input
    ui::SidemanButton replace;
    ui::SidemanButton cancelReplace; // back to the song card while replacing it
    bool replacing = false;          // Replace pressed: the ways in show, the song stays until a new one comes
    juce::String replacedFile;       // the song being replaced
    ui::SongChip tempo;
    ui::SongChip metre;
    ui::SongChip key;
    ui::SongChip style;
    std::unique_ptr<ui::Banner> banner;
    juce::Rectangle<int> waveformArea;
    std::unique_ptr<juce::Component> wave; // the song's waveform as a control: its tooltip says what it is
    Session::SongState heardState = Session::SongState::none; // to announce the end of the analysis
    juce::String grabCaption;
    juce::SharedResourcePointer<ui::Announcer> announcer;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Describe: the instrument tiles, the suggestion carousel, the description editor with its chips, and the guidance
// strip (balance dots, dimension menus, check line) (UX_SPEC §3.2, §6.6, §6.7, §7).
class DescribeRegion final
    : public juce::Component
    , private juce::ChangeListener
    , private juce::Timer
{
public:
    DescribeRegion(Session& songSession, SidemanCore& sidemanCore);
    ~DescribeRegion() override;

    DescribeRegion(const DescribeRegion&) = delete;
    DescribeRegion& operator=(const DescribeRegion&) = delete;
    DescribeRegion(DescribeRegion&&) = delete;
    DescribeRegion& operator=(DescribeRegion&&) = delete;

    // Ctrl/Cmd+D (UX_SPEC §6.7, §10): three variations of the description in a popover.
    void showVariations();
    // The carousel's keys (UX_SPEC §10): ←/→ move between the cards and turn the page at either end, Home and End
    // go to the first and last card of the page.
    bool keyPressed(const juce::KeyPress& key) override;
    // The tile row's fade edges while it scrolls.
    void paintOverChildren(juce::Graphics& g) override;
    // A description from elsewhere (the guide's examples), as one undoable step; its chips come from its check.
    void loadText(const juce::String& text);
    // Ctrl/Cmd+Z and Shift+Ctrl/Cmd+Z in the editor: typing, chip changes, loaded suggestions, fixes and variations.
    bool undo();
    bool redo();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Field;
    class ChipRow;
    class ChangesView;

    struct Hint
    {
        std::string id;
        bool warning = false;
        std::string message;
        int spanStart = 0;
        int spanEnd = 0;

        struct Fix
        {
            std::string kind;
            std::string label;
            std::string replacement;
            std::string instrument;
            std::string dimension;
            int spanStart = 0;
            int spanEnd = 0;
        };

        std::vector<Fix> fixes;
    };

    struct Suggestion
    {
        std::string title;
        std::string caption;
        std::vector<Session::Chip> chips;
    };

    struct MenuPhrase
    {
        std::string phrase;
        std::string tooltip;
    };

    // The description and its chips, as undo and redo restore them.
    struct Snapshot
    {
        std::string text;
        std::vector<Session::Chip> chips;
    };

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void timerCallback() override;
    void requestSuggestions();
    // The engine's suggestions (fromEngine: the top one may load into the editor), or the last ones it gave.
    void showSuggestions(const std::string& json, bool fromEngine = true);
    void showWithoutEngine();
    void requestGuide();
    void showGuide(const std::string& json);
    void requestCheck();
    void showCheck(const std::string& json);
    void applyFix(int hint, int fix);
    void dismiss(int hint);
    void chooseInstrument(const std::string& track);
    // Scrolls the tile row so that the selected tile is in view.
    void revealTile();

    // The suggestion carousel (UX_SPEC §6.6): a page of cards, ‹ › page through the set, ↻ shows a new set.
    [[nodiscard]] int cardsPerPage() const;
    [[nodiscard]] std::vector<int> pageOrder() const;
    void showPage();
    void turnPage(int step);
    void loadSuggestion(std::size_t index);

    // Description changes: every one is a step that undo restores.
    void changeDescription(const juce::String& text, std::vector<Session::Chip> chips);
    void typed();
    void toggleChip(std::size_t index);
    void removeChip(std::size_t index);
    void showAlternatives(std::size_t index);
    void replaceChip(std::size_t index, const std::string& phrase, const std::string& replacement);
    void openMenu(int dimension);
    void togglePhrase(const std::string& phrase, int dimension);
    // A chip's own alternatives, or else the other phrases of its dimension's menu.
    [[nodiscard]] std::vector<std::string> alternativesFor(const Session::Chip& chip) const;
    void adoptChips(const json::Value& list);
    void remember();
    void restore(const Snapshot& snapshot);
    void updateChips();
    void updateMarks();
    void updatePolish();
    void usePolish();
    // A new Sideman without an instrument (UX_SPEC §5.4): the sentence in the carousel's place and the editor disabled
    // with its ghost text, until an instrument is chosen.
    void updateInstrumentChoice();

    Session& session;
    SidemanCore& core;
    std::unique_ptr<ui::InstrumentTiles> tiles;
    juce::Viewport tilesView; // the tiles, scrolling sideways in narrow windows (UX_SPEC §3.4)
    ui::SidemanButton previous;
    ui::SidemanButton next;
    ui::SidemanButton more;
    ui::ListContainer carouselList; // the cards on the page: a list for screen readers (UX_SPEC §11)
    juce::Label chooseFirst;        // "Choose the instrument Sideman should play." while there is none
    std::vector<std::unique_ptr<ui::SuggestionCard>> cards;
    std::vector<Suggestion> suggestions;
    int page = 0;
    int set = 0;
    std::unique_ptr<Field> editor;
    std::unique_ptr<ChipRow> chipRow;
    juce::Rectangle<int> box; // the editor's box: the text, the chips and Variations
    ui::SidemanButton variations;
    // Polish (UX_SPEC §6.7, ADR-052): the button, or Keep mine and Use this over the changes it offers.
    ui::SidemanButton polishButton;
    ui::SidemanButton keepButton;
    ui::SidemanButton useButton;
    std::unique_ptr<ChangesView> changesView;
    std::string shownPolish;                           // the polished text on screen, once its check is shown
    std::optional<std::pair<bool, bool>> polishLayout; // the changes showing and Polish running, as laid out
    ui::BalanceDots dots;
    std::array<std::unique_ptr<ui::SidemanButton>, 4> menuButtons;
    ui::CheckLine checkLine;
    std::array<std::vector<MenuPhrase>, 4> menus; // the instrument's phrases by dimension, from the guide
    std::vector<Hint> hints;
    std::vector<std::string> dismissed; // hint ids dismissed for this description
    std::string suggestedFor;           // instrument and song the suggestions were made for
    std::string suggestionsFor;         // the instrument of the suggestions on show
    std::string guideFor;               // the instrument the menus are for
    std::string loadedCaption;          // the suggestion last loaded, as loaded
    std::string adoptFor;               // the text whose check gives the chips (a description loaded without them)
    std::string written;                // the description this region last wrote to the session, or took from it
    bool loadTop = false;               // load the top suggestion once the instrument's suggestions arrive
    bool choosing = false;              // no instrument yet: the carousel and the editor wait for one
    std::vector<Snapshot> undoSteps;
    std::vector<Snapshot> redoSteps;
    double typingSince = -1.0; // when the current run of typing began (one undo step per run)
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Generate: quality, takes and Generate, or the progress (UX_SPEC §3.2, §6.10).
class GenerateRegion final
    : public juce::Component
    , private juce::ChangeListener
    , private juce::Timer
{
public:
    GenerateRegion(Session& songSession, SidemanCore& sidemanCore, ModelSetup& modelSetup, ui::Toast& toasts);
    ~GenerateRegion() override;

    GenerateRegion(const GenerateRegion&) = delete;
    GenerateRegion& operator=(const GenerateRegion&) = delete;
    GenerateRegion(GenerateRegion&&) = delete;
    GenerateRegion& operator=(GenerateRegion&&) = delete;

    // Ctrl/Cmd+Enter (UX_SPEC §10): Generate, when it can.
    void trigger();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    // Without a song, the time selection or loop can change in the host at any time.
    void timerCallback() override;
    void update();
    void updateSpan();
    // Asks the engine how long a take of the song at this quality is expected to take (msg.generate.etaPerTake).
    void requestEstimate();
    // The row of controls: all of the region, less the note line under it.
    [[nodiscard]] juce::Rectangle<int> rowArea() const;
    void showProgress();
    void showFailure();
    // Without a song and without the sketch performer: the popover that offers its download (UX_SPEC §6.8).
    void askForSketch();
    // More options (UX_SPEC §7.7): Performance and Reset to defaults.
    void showOptions();

    Session& session;
    SidemanCore& core;
    ModelSetup& setup;
    ui::Toast& toast;
    bool cancelShown = false;
    ui::SegmentedControl quality;
    ui::SegmentedControl takes;
    ui::SegmentedControl length; // without a song, when the host has no usable selection or loop
    juce::String note;           // under Quality
    juce::String etaLine;        // "{eta} per take" from the engine's measurements on this computer
    std::string estimatedFor;    // the quality and length it was asked for
    juce::String spanText;       // the selection or loop the part covers, in place of Length
    ui::SidemanButton generate;
    ui::SidemanButton cancel;
    ui::SidemanButton options;
    ui::ProgressRing ring;
    ui::PhaseList phases;
    juce::String reason;
    juce::String eta;
    bool labelled = true;        // Quality, Takes and Length show their labels when the row has room (UX_SPEC §3.4)
    bool showingWaiting = false; // the phases begin with waiting for another Sideman (UX_SPEC §6.15)
    std::unique_ptr<ui::Banner> banner;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Takes: the tray of take cards, with/alone and the take level (UX_SPEC §3.2, §6.11).
class TakesRegion final
    : public juce::Component
    , public juce::DragAndDropContainer
    , public juce::DragAndDropTarget
    , private juce::ChangeListener
    , private juce::Timer
{
public:
    TakesRegion(Session& songSession, juce::AudioProcessorValueTreeState& state, ui::Toast& toasts);
    ~TakesRegion() override;

    TakesRegion(const TakesRegion&) = delete;
    TakesRegion& operator=(const TakesRegion&) = delete;
    TakesRegion(TakesRegion&&) = delete;
    TakesRegion& operator=(TakesRegion&&) = delete;

    // The window's shortcuts (UX_SPEC §10): ←/→ select the previous or next take (A and B while comparing); N shows
    // or hides the selected take's notes. False when there is no take.
    bool selectNeighbour(int delta);
    bool toggleSelectedNotes();

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;

private:
    class Card;

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    // The Press Play hint follows the host's transport.
    void timerCallback() override;
    void announceChanges();
    void rebuild();
    // Reorder (UX_SPEC §6.9): cards dragged along the tray, onto the trash zone, or out of the window as a WAV.
    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDragMove(const SourceDetails& details) override;
    void itemDragExit(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;
    bool shouldDropFilesWhenDraggedExternally(const SourceDetails& details, juce::StringArray& files,
                                              bool& canMoveFiles) override;
    void dragOperationEnded(const SourceDetails& details) override;
    [[nodiscard]] std::size_t insertionIndex(int x) const;
    // A card's bounds in this region's coordinates (the cards sit in the scrolling tray).
    [[nodiscard]] juce::Rectangle<int> boundsHere(const Card& card) const;
    // Scrolls the tray so that the card at `index` is in view.
    void reveal(std::size_t index);
    // A card clicked, or moved by Alt+←/→; ←/→ switch A and B while comparing, else choose the neighbour.
    void cardClicked(const std::string& id);
    void moveCard(const std::string& id, int delta);
    void stepSelection(int delta);
    // A card's actions (`number` is the take's number in the tray).
    void deleteTake(const std::string& id, int number);
    void copyDescription(const std::string& id);
    void refineTake(const std::string& id);
    void fitTake(const std::string& id);
    void updateFitting();
    void placeTake(const std::string& id, int number);
    void showDetails(const std::string& id, int number, juce::Component& card);
    void showInFolder(const std::string& id);
    void exportTake(const std::string& id);
    void saveTake(const std::string& id, const juce::File& target);
    // Notes (UX_SPEC §6.12): the ♪ chip's click and MIDI drag, the menu's exports, Write out notes again and Place
    // notes.
    void notesChipClicked(const std::string& id);
    void startNotesDrag(const std::string& id, juce::Component& chip);
    void exportNotes(const std::string& id, bool score);
    void placeNotes(const std::string& id);
    void showBanner(const juce::String& message);

    Session& session;
    juce::AudioProcessorValueTreeState& parameters;
    ui::Toast& toast;
    ui::SegmentedControl monitor;
    ui::ValueSlider level;
    ui::SidemanButton place;
    ui::SidemanButton fitAll;
    ui::SidemanButton muted;   // Takes muted: the Take playback parameter is off
    ui::SidemanButton compare; // A/B (UX_SPEC §6.9): the toggle button of design/reference/59
    std::string compareA;
    std::string compareB;
    std::optional<std::size_t> dropIndex; // where a dragged card would go
    bool overTrash = false;
    bool draggingCard = false;
    juce::Rectangle<int> trashArea;
    std::size_t knownTakes = 0;           // the takes there were, to announce those that arrive
    std::set<std::string> notesAnnounced; // takes whose notes are ready and were announced
    juce::SharedResourcePointer<ui::Announcer> announcer;
    juce::Rectangle<int> headArea; // "Takes" with the count, and the playback controls
    juce::Rectangle<int> footArea; // the Press Play hint, and Place on track or the drag hint
    bool pressPlayShown = false;
    std::unique_ptr<juce::ParameterAttachment> playback;
    std::unique_ptr<ui::Banner> banner;
    std::vector<std::unique_ptr<Card>> cards;
    juce::Viewport tray; // the horizontally scrolling row of take cards (UX_SPEC §3)

    ui::ListContainer cardRow; // the cards, inside the tray: a list for screen readers (UX_SPEC §11)
    std::unique_ptr<juce::FileChooser> chooser;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman
