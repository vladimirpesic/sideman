#include "SidemanEditor.h"

#include "SidemanProcessor.h"
#include "ui/Format.h"
#include "ui/Strings.h"

namespace sideman
{
namespace
{
namespace layout = ui::tokens::layout;

constexpr int gutter = 88; // the step headings' column (the prototype's --gutter)
constexpr int padding = 16;
constexpr int regionPadding = 10;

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
    , listen(owner.model(), owner.setup())
    , describe(owner.model(), owner.core())
    , generate(owner.model(), owner.core(), owner.setup(), toast)
    , takes(owner.model(), owner.parameters(), toast)
    , welcome(owner.setup())
    , settings(owner.setup(), owner.core(), owner.model(), toast)
    , shownTakes(owner.model().takes().size())
{
    header.onSettings([this] { showSettings(!settingsOpen); });
    settings.onClose([this] { showSettings(false); });
    addChildComponent(settings);
    addChildComponent(tour); // above everything but the toasts' layer, while it runs
    core.statusBroadcaster().addChangeListener(this);
    preferences->changes().addChangeListener(this);
    applyPreferences();
    setLookAndFeel(&look);
    for (auto* region : std::initializer_list<juce::Component*>{&header, &listen, &describe, &generate, &takes})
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
}

SidemanEditor::~SidemanEditor()
{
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
    result.listen = area.removeFromTop(layout::regionListen);
    result.takes = area.removeFromBottom(layout::regionTakes);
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
    heading(regions.takes, strings::editor::takes);
    // "Takes" with a count (UX_SPEC §3).
    if (shownTakes > 0)
    {
        const juce::Font font(look.typography().font(ui::tokens::type::sectionHeading));
        const auto title = utf8(strings::editor::takes).toUpperCase();
        const int x = padding + juce::roundToInt(juce::GlyphArrangement::getStringWidth(font, title)) + 8;
        g.setColour(palette.textPrimary);
        g.drawText(juce::String(shownTakes), regions.takes.withX(x).withWidth(gutter - x).withHeight(40),
                   juce::Justification::centredLeft);
    }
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
    takes.setBounds(body(regions.takes));
    welcome.setBounds(regions.listen.getUnion(regions.describe));
    tour.setBounds(getLocalBounds());
    // Settings slides over from the right edge, under the header (UX_SPEC §3.3).
    settings.setBounds(getLocalBounds()
                           .withTrimmedTop(regions.header.getBottom())
                           .removeFromRight(std::min(SettingsPanel::width, getWidth())));
    // Toasts: bottom centre, above the tray.
    const int toastWidth = std::min(toast.idealWidth(), getWidth() - (2 * padding));
    toast.setBounds(juce::Rectangle<int>(toastWidth, ui::Toast::height)
                        .withCentre({getWidth() / 2, regions.takes.getY() - (ui::Toast::height / 2) - padding}));
}

void SidemanEditor::maybeStartTour()
{
    const auto& values = preferences->values();
    const bool ready =
        core.engineStatus().state == SidemanCore::EngineState::ready && setup.state() == ModelSetup::State::ready;
    if (!values.tips || values.tourSeen || !ready || settingsOpen || welcome.isVisible() || tour.running()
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

void SidemanEditor::showSettings(bool show)
{
    settingsOpen = show;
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
        if (session.takes().size() != shownTakes)
        {
            shownTakes = session.takes().size();
            repaint(areas().takes.withWidth(gutter));
        }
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
        toast.show(utf8(strings::download::done)
                       .replace("{size}", ui::sizeText(done->bytes))
                       .replace("{path}", folder.getFullPathName()),
                   utf8(strings::common::showInFolder), [folder] { folder.revealToUser(); });
        resized();
    }
}
} // namespace sideman
