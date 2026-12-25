#include "SidemanEditor.h"

#include "SidemanProcessor.h"
#include "ui/Format.h"
#include "ui/Popovers.h"
#include "ui/Strings.h"

#include <algorithm>
#include <utility>

namespace sideman
{
namespace
{
namespace layout = ui::tokens::layout;

constexpr int gutter = 88; // the step headings' column (the prototype's --gutter)
constexpr int padding = 16;
constexpr int regionPadding = 10;
constexpr int listenShort = 100; // the Listen region of a short window (UX_SPEC §3.4)

juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}
} // namespace

SidemanEditor::SidemanEditor(SidemanProcessor& owner)
    : juce::AudioProcessorEditor(owner)
    , look(ui::tokens::dark)
    , core(owner.core())
    , setup(owner.setup())
    , session(owner.model())
    , header(owner.core(), owner.setup())
    , listen(owner.model(), owner.setup(), toast)
    , describe(owner.model(), owner.core())
    , generate(owner.model(), owner.core(), owner.setup(), toast)
    , takes(owner.model(), owner.parameters(), toast)
    , welcome(owner.setup())
    , settings(owner.setup(), owner.core(), owner.model(), toast)
    , guide(owner.model(), owner.core())
    , guideButton(ui::SidemanButton::Kind::icon, utf8(strings::guide::title), ui::tokens::icons::info)
{
    header.onSettings([this] { showSettings(!settingsOpen); });
    settings.onClose([this] { showSettings(false); });
    settings.onGuide([this] { showGuide(true); });
    guide.onClose([this] { showGuide(false); });
    guide.onUseExample([this](const juce::String& example) { describe.loadText(example); });
    guideButton.setSmall(true);
    guideButton.onClick = [this]
    {
        showGuide(!guideOpen);
    };
    updateGuideButton();
    addChildComponent(settings);
    addChildComponent(guide);
    addChildComponent(tour); // above everything but the toasts' layer, while it runs
    core.statusBroadcaster().addChangeListener(this);
    preferences->changes().addChangeListener(this);
    applyPreferences();
    setLookAndFeel(&look);
    for (auto* region :
         std::initializer_list<juce::Component*>{&header, &listen, &guideButton, &describe, &generate, &takes})
        addAndMakeVisible(region);
    addChildComponent(welcome); // over Listen and Describe while the engine's files are missing
    addChildComponent(toast);   // above the regions and the welcome card
    setup.changes().addChangeListener(this);
    session.changes().addChangeListener(this);
    setResizable(true, true);
    setResizeLimits(layout::windowMinimumWidth, layout::windowMinimumHeight, layout::windowMaximumWidth,
                    layout::windowMaximumHeight);
    setSize(defaultWidth, defaultHeight);
    core.setEngineWatched(true);
    ui::Popovers::addOwner(*this); // popovers opened in this window close with it (ADR-069)
}

SidemanEditor::~SidemanEditor()
{
    ui::Popovers::closeAll(*this);
    preferences->changes().removeChangeListener(this);
    core.statusBroadcaster().removeChangeListener(this);
    setup.changes().removeChangeListener(this);
    session.changes().removeChangeListener(this);
    core.setEngineWatched(false);
    setLookAndFeel(nullptr);
}

SidemanEditor::Areas SidemanEditor::areas() const
{
    auto area = getLocalBounds();
    Areas result;
    result.header = area.removeFromTop(layout::regionHeader);
    // Short windows (UX_SPEC §3.4): the song card's waveform drops to 28 px, so Listen is 100 px; the tray 112 px.
    const bool isShort = getHeight() < layout::shortHeight;
    result.listen = area.removeFromTop(isShort ? listenShort : layout::regionListen);
    result.takes = area.removeFromBottom(isShort ? layout::regionTakesShort : layout::regionTakes);
    result.generate = area.removeFromBottom(layout::regionGenerate);
    result.describe = area; // the Describe region takes the extra height (UX_SPEC §3.1)
    return result;
}

void SidemanEditor::paint(juce::Graphics& g)
{
    const auto& palette = look.palette();
    g.fillAll(palette.background);
    const auto regions = areas();
    g.setColour(palette.hairline);
    for (const auto& region : {regions.listen, regions.describe, regions.generate, regions.takes})
        g.fillRect(region.withHeight(1));
    // Step headings: capitals at caption size with wide letter spacing (UX_SPEC §1.1).
    g.setColour(palette.textSecondary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::sectionHeading)));
    const auto heading = [&](const juce::Rectangle<int>& region, const char* text)
    {
        g.drawText(utf8(text).toUpperCase(), region.withWidth(gutter).withTrimmedLeft(padding).withHeight(40),
                   juce::Justification::centredLeft);
    };
    heading(regions.listen, strings::editor::stepListen);
    heading(regions.describe, strings::editor::stepDescribe);
    heading(regions.generate, strings::editor::stepGenerate);
}

void SidemanEditor::setScaleFactor(float newScale)
{
    juce::AudioProcessorEditor::setScaleFactor(std::clamp(newScale, smallestScale, largestScale));
}

void SidemanEditor::resized()
{
    const auto regions = areas();
    header.setBounds(regions.header);
    const auto body = [](juce::Rectangle<int> region)
    {
        return region.withTrimmedLeft(gutter).withTrimmedRight(padding).reduced(0, regionPadding);
    };
    listen.setBounds(body(regions.listen));
    describe.setBounds(body(regions.describe));
    generate.setBounds(body(regions.generate));
    // The tray uses the window's whole width, with its own heading (the prototype's takes region).
    takes.setBounds(regions.takes.reduced(padding, 0).withTrimmedTop(6).withTrimmedBottom(4));
    welcome.setBounds(regions.listen.getUnion(regions.describe));
    tour.setBounds(getLocalBounds());
    // ⓘ under the Describe heading, in the gutter.
    guideButton.setBounds(padding - 4, regions.describe.getY() + 34, guideButton.idealWidth(),
                          guideButton.idealWidth());
    // Settings and the guide slide over from the right edge, under the header (UX_SPEC §3.3).
    settings.setBounds(getLocalBounds()
                           .withTrimmedTop(regions.header.getBottom())
                           .removeFromRight(std::min(SettingsPanel::width, getWidth())));
    guide.setBounds(settings.getBounds().withWidth(std::min(GuidePanel::width, getWidth())).withRightX(getWidth()));
    // Toasts: bottom centre, above the tray.
    const int toastWidth = std::min(toast.idealWidth(), getWidth() - (2 * padding));
    toast.setBounds(juce::Rectangle<int>(toastWidth, ui::Toast::height)
                        .withCentre({getWidth() / 2, regions.takes.getY() - (ui::Toast::height / 2) - padding}));
}

bool SidemanEditor::keyPressed(const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress(juce::KeyPress::returnKey, command, 0))
    {
        generate.trigger();
        return true;
    }
    if (key == juce::KeyPress('d', command, 0))
    {
        describe.showVariations();
        return true;
    }
    // Esc closes the topmost of the tour and the slide-overs (popovers and menus close themselves).
    if (key == juce::KeyPress::escapeKey)
    {
        if (tour.running())
            tour.stop();
        else if (guideOpen)
            showGuide(false);
        else if (settingsOpen)
            showSettings(false);
        else
            return false;
        return true;
    }
    // Keys that reach the window come from controls that do not use them: ←/→ choose a take, N shows its notes.
    if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
        return takes.selectNeighbour(key == juce::KeyPress::leftKey ? -1 : 1);
    if (key.getModifiers().isAnyModifierKeyDown())
        return false;
    if (key.getTextCharacter() == 'n' || key.getTextCharacter() == 'N')
        return takes.toggleSelectedNotes();
    return false;
}

void SidemanEditor::maybeStartTour()
{
    const auto& values = preferences->values();
    const bool ready =
        core.engineStatus().state == SidemanCore::EngineState::ready && setup.state() == ModelSetup::State::ready;
    if (!values.tips || values.tourSeen || !ready || settingsOpen || guideOpen || welcome.isVisible() || tour.running()
        || getWidth() <= 0)
        return;
    const auto regions = areas();
    const bool reaper = session.canGrab();
    std::vector<Tour::Step> steps{
        {.highlight = regions.listen, .text = utf8(reaper ? strings::tour::listenReaper : strings::tour::listen)},
        {.highlight = regions.describe, .text = utf8(strings::tour::describe)},
        {.highlight = regions.generate.getUnion(regions.takes),
         .text = utf8(reaper ? strings::tour::generateReaper : strings::tour::generate)},
    };
    tour.setBounds(getLocalBounds());
    tour.start(std::move(steps),
               [this]
               {
                   auto seen = preferences->values();
                   seen.tourSeen = true;
                   preferences->set(seen);
               });
}

void SidemanEditor::updateGuideButton()
{
    juce::String instrument;
    for (const auto& name : strings::instruments)
    {
        if (session.instrument() == name.track)
            instrument = utf8(name.full);
    }
    // Without an instrument, the guide's own switcher chooses one.
    guideButton.setTooltip(utf8(strings::guide::title) + "\n"
                           + (instrument.isEmpty()
                                  ? utf8(strings::guide::settingsBody)
                                  : utf8(strings::guide::openBody).replace("{instrument}", instrument)));
}

void SidemanEditor::showGuide(bool show)
{
    if (show && settingsOpen)
    {
        settingsOpen = false; // one slide-over at a time (UX_SPEC §3.3)
        settings.setVisible(false);
    }
    guideOpen = show;
    if (!show)
        maybeStartTour();
    if (show)
        guide.refresh();
    guide.setVisible(show);
    if (show)
    {
        guide.toFront(false);
        toast.toFront(false);
        guide.focusClose();
    }
    else if (guideButton.isShowing())
    {
        guideButton.grabKeyboardFocus(); // focus returns to the opening control (UX_SPEC §3.3)
    }
}

void SidemanEditor::showSettings(bool show)
{
    if (show && guideOpen)
    {
        guideOpen = false;
        guide.setVisible(false);
    }
    const bool wasOpen = std::exchange(settingsOpen, show);
    if (!show && wasOpen)
        header.focusSettings(); // focus returns to the opening control (UX_SPEC §3.3)
    if (!show)
        maybeStartTour(); // Show the tour again starts it after the panel closes
    if (show)
        settings.refresh();
    settings.setVisible(show);
    if (show)
    {
        settings.toFront(false);
        toast.toFront(false);
        settings.focusClose(); // focus moves into the panel (UX_SPEC §3.3)
    }
}

void SidemanEditor::applyPreferences()
{
    const auto& values = preferences->values();
    const bool dark =
        values.theme == Preferences::Theme::dark
        || (values.theme == Preferences::Theme::matchSystem && juce::Desktop::getInstance().isDarkModeActive());
    look.setTheme(dark ? ui::tokens::dark : ui::tokens::light);
    look.setReduceMotion(ui::reduceMotion(values.reduceMotion, ui::systemPrefersReducedMotion()));
    look.setShowTips(values.tips);
    sendLookAndFeelChange();
    repaint();
}

void SidemanEditor::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &session.changes())
    {
        updateGuideButton();
        return;
    }
    if (source == &preferences->changes())
    {
        applyPreferences();
        maybeStartTour();
        return;
    }
    maybeStartTour();
    if (const auto done = setup.takeCompletion())
    {
        const juce::File folder(juce::String(done->folder));
        announcer->say(utf8(strings::a11y::downloadDone));
        toast.show(utf8(strings::download::done)
                       .replace("{size}", ui::sizeText(done->bytes))
                       .replace("{path}", folder.getFullPathName()),
                   utf8(strings::common::showInFolder), [folder] { folder.revealToUser(); });
        resized();
    }
}
} // namespace sideman
