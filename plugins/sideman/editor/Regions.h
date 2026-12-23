#pragma once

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
#include "ui/ValueSlider.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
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
    explicit HeaderBar(SidemanCore& sidemanCore);
    ~HeaderBar() override;

    HeaderBar(const HeaderBar&) = delete;
    HeaderBar& operator=(const HeaderBar&) = delete;
    HeaderBar(HeaderBar&&) = delete;
    HeaderBar& operator=(HeaderBar&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    SidemanCore& core;
    ui::SidemanButton restart;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// Listen: the ways in, or the song card (UX_SPEC §3.2, §6.1–§6.5).
class ListenRegion final
    : public juce::Component
    , public juce::FileDragAndDropTarget
    , private juce::ChangeListener
{
public:
    explicit ListenRegion(Session& songSession);
    ~ListenRegion() override;

    ListenRegion(const ListenRegion&) = delete;
    ListenRegion& operator=(const ListenRegion&) = delete;
    ListenRegion(ListenRegion&&) = delete;
    ListenRegion& operator=(ListenRegion&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void update();
    void showError(const Error& error, const juce::String& fileName);

    Session& session;
    ui::SidemanButton grab;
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
{
public:
    GenerateRegion(Session& songSession, SidemanCore& sidemanCore);
    ~GenerateRegion() override;

    GenerateRegion(const GenerateRegion&) = delete;
    GenerateRegion& operator=(const GenerateRegion&) = delete;
    GenerateRegion(GenerateRegion&&) = delete;
    GenerateRegion& operator=(GenerateRegion&&) = delete;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void update();
    void showProgress();
    void showFailure();

    Session& session;
    SidemanCore& core;
    ui::SegmentedControl quality;
    ui::SegmentedControl takes;
    ui::SidemanButton generate;
    ui::SidemanButton cancel;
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
    , private juce::ChangeListener
{
public:
    TakesRegion(Session& songSession, juce::AudioProcessorValueTreeState& state);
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
    void exportTake(const std::string& id);

    Session& session;
    juce::AudioProcessorValueTreeState& parameters;
    ui::SegmentedControl monitor;
    ui::ValueSlider level;
    std::vector<std::unique_ptr<Card>> cards;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace sideman
