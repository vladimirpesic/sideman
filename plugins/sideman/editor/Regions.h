#pragma once

#include "ModelSetup.h"
#include "Session.h"
#include "SidemanCore.h"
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

#include <memory>
#include <optional>
#include <string>
#include <string_view>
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
    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    ui::SidemanButton close;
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
    ListenRegion(Session& songSession, ModelSetup& modelSetup);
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

    Session& session;
    ModelSetup& setup;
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
    ui::SidemanButton listen;
    ui::SidemanButton stopListening;
    ui::SidemanButton cancelListening;
    ui::SidemanButton setupGuide; // How to set it up, beside the hint that nothing reaches the Song input
    ui::SidemanButton replace;
    ui::SongChip tempo;
    ui::SongChip metre;
    ui::SongChip key;
    ui::SongChip style;
    std::unique_ptr<ui::Banner> banner;
    juce::Rectangle<int> waveformArea;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Describe: instrument tiles, suggestions, the description and its check (UX_SPEC §3.2, §6.6–§6.9).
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

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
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
            int spanStart = 0;
            int spanEnd = 0;
        };

        std::vector<Fix> fixes;
    };

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void timerCallback() override;
    void requestSuggestions();
    void requestGuide();
    void requestCheck();
    void showCheck(const std::string& json);
    void applyFix(int hint, int fix);
    void dismiss(int hint);
    void layoutCards();

    Session& session;
    SidemanCore& core;
    std::unique_ptr<ui::InstrumentTiles> tiles;
    std::vector<std::unique_ptr<ui::SuggestionCard>> cards;
    std::vector<std::string> cardCaptions;
    juce::TextEditor editor;
    ui::BalanceDots dots;
    ui::CheckLine checkLine;
    std::vector<Hint> hints;
    std::vector<std::string> dismissed; // hint ids dismissed for this description
    std::string suggestedFor;           // instrument and song the suggestions were made for
    std::string checkedText;
    bool editing = false;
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
    [[nodiscard]] int rowEnd() const;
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
    std::unique_ptr<ui::Banner> banner;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Takes: the tray of take cards, with/alone and the take level (UX_SPEC §3.2, §6.11).
class TakesRegion final
    : public juce::Component
    , public juce::DragAndDropContainer
    , public juce::DragAndDropTarget
    , private juce::ChangeListener
{
public:
    TakesRegion(Session& songSession, juce::AudioProcessorValueTreeState& state, ui::Toast& toasts);
    ~TakesRegion() override;

    TakesRegion(const TakesRegion&) = delete;
    TakesRegion& operator=(const TakesRegion&) = delete;
    TakesRegion(TakesRegion&&) = delete;
    TakesRegion& operator=(TakesRegion&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class Card;

    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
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
    ui::SidemanButton muted; // Takes muted: the Take playback parameter is off
    ui::Toggle compare;      // A/B (UX_SPEC §6.9)
    std::string compareA;
    std::string compareB;
    std::optional<std::size_t> dropIndex; // where a dragged card would go
    bool overTrash = false;
    bool draggingCard = false;
    juce::Rectangle<int> trashArea;
    std::unique_ptr<juce::ParameterAttachment> playback;
    std::unique_ptr<ui::Banner> banner;
    std::vector<std::unique_ptr<Card>> cards;
    juce::Viewport tray;     // the horizontally scrolling row of take cards (UX_SPEC §3)
    juce::Component cardRow; // the cards, inside the tray
    std::unique_ptr<juce::FileChooser> chooser;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman
