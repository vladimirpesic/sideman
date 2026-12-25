#include "editor/Regions.h"

#include "common/Json.h"
#include "ui/Format.h"
#include "ui/Popovers.h"
#include "ui/Strings.h"
#include "ui/TooltipText.h"

#include <cmath>
#include <vector>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int gap = 16;     // between the row's controls (the prototype's spacing-l)
constexpr int labelGap = 8; // between a control's label and its segments (spacing-s)
constexpr int noteGap = 2;
constexpr int generateHeight = 36;
constexpr double lowMemoryLongestSeconds = 60.0;
constexpr int noteHeight = 16; // a caption line
const std::array<const char*, 3> qualities{"draft", "good", "best"};

// The phases a generation goes through, in order (UX_SPEC §9.2): over a song Sideman reads it first; without one
// it picks the part out of what it rendered.
std::vector<const char*> phaseOrder(bool withSong)
{
    if (withSong)
        return {"preparing", "reading", "writing", "rendering", "locking"};
    return {"preparing", "writing", "rendering", "pickingOut", "locking"};
}

juce::String phaseText(const std::string& phase, const std::string& part, const std::string& instrument)
{
    namespace copy = strings::phase;
    if (phase == "reading")
        return utf8(copy::reading);
    if (phase == "writing")
        return utf8(copy::writing).replace("{part}", juce::String(part));
    if (phase == "rendering")
        return utf8(copy::rendering);
    if (phase == "pickingOut")
        return utf8(copy::pickingOut).replace("{instrument}", juce::String(instrument));
    if (phase == "locking")
        return utf8(copy::locking);
    return utf8(copy::preparing);
}

// The full name ("electric bass") for {instrument}.
std::string instrumentName(const std::string& track)
{
    for (const auto& name : strings::instruments)
    {
        if (track == name.track)
            return name.full;
    }
    return track;
}

// The part's phrase ("bass part") for the copy.
std::string partPhrase(const std::string& track)
{
    for (const auto& name : strings::instruments)
    {
        if (track == name.track)
            return name.part;
    }
    return "part";
}

} // namespace

// The popover that offers the sketch performer's download before generating without a song (UX_SPEC §6.8).
class SketchPrompt final : public juce::Component
{
public:
    SketchPrompt(const juce::String& size, std::function<void()> onDownload)
        : message(utf8(strings::download::sketchNeeded).replace("{size}", size))
        , download(ui::SidemanButton::Kind::primary, utf8(strings::download::downloadAndGenerate),
                   ui::tokens::icons::download)
        , cancel(ui::SidemanButton::Kind::secondary, utf8(strings::editor::cancel))
    {
        download.setTooltip(utf8(strings::download::downloadAndGenerate) + "\n"
                            + utf8(strings::download::downloadAndGenerateBody).replace("{size}", size));
        download.onClick = [this, onDownload = std::move(onDownload)]
        {
            onDownload();
            close();
        };
        cancel.onClick = [this]
        {
            close();
        };
        addAndMakeVisible(download);
        addAndMakeVisible(cancel);
        setSize(promptWidth, promptHeight);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
        g.drawFittedText(message, getLocalBounds().reduced(promptPadding).withTrimmedBottom(download.idealHeight()),
                         juce::Justification::topLeft, 3, 1.0f);
    }

    void resized() override
    {
        auto row = getLocalBounds().reduced(promptPadding).removeFromBottom(download.idealHeight());
        download.setBounds(row.removeFromRight(download.idealWidth()));
        row.removeFromRight(gap);
        cancel.setBounds(row.removeFromRight(cancel.idealWidth()));
    }

private:
    static constexpr int promptWidth = 360;
    static constexpr int promptHeight = 112;
    static constexpr int promptPadding = 12;

    void close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }

    juce::String message;
    ui::SidemanButton download;
    ui::SidemanButton cancel;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// The More options popover (UX_SPEC §7.7): Performance (New each time or Keep #seed) and Reset to defaults; the options
// that depend on the generation settings study come with it (P5.6).
class OptionsPopover final
    : public juce::Component
    , private juce::ChangeListener
{
public:
    OptionsPopover(Session& songSession, std::function<void()> whenClosed)
        : session(songSession)
        , closed(std::move(whenClosed))
        , performance(utf8(strings::editor::performance),
                      {utf8(strings::editor::newEachTime), utf8(strings::editor::keep)},
                      ui::SegmentedControl::Size::small)
        , reset(ui::SidemanButton::Kind::text, utf8(strings::editor::resetOptions))
    {
        performance.setTooltip(utf8(strings::editor::performance) + "\n" + utf8(strings::editor::performanceBody));
        performance.onChange(
            [this](int index)
            {
                if (index == 1)
                    session.keepPerformance();
                else
                    session.newPerformanceEachTime();
            });
        reset.setTooltip(utf8(strings::editor::resetOptions) + "\n" + utf8(strings::editor::resetOptionsBody));
        reset.onClick = [this]
        {
            session.newPerformanceEachTime();
        };
        addAndMakeVisible(performance);
        addAndMakeVisible(reset);
        session.changes().addChangeListener(this);
        update();
        setSize(optionsWidth, optionsHeight);
    }

    ~OptionsPopover() override
    {
        session.changes().removeChangeListener(this);
        if (closed)
            closed();
    }

    OptionsPopover(const OptionsPopover&) = delete;
    OptionsPopover& operator=(const OptionsPopover&) = delete;
    OptionsPopover(OptionsPopover&&) = delete;
    OptionsPopover& operator=(OptionsPopover&&) = delete;

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        auto area = getLocalBounds().reduced(optionsPadding);
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(utf8(strings::editor::moreOptions), area.removeFromTop(rowHeight), juce::Justification::centredLeft);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(utf8(strings::editor::performance), area.removeFromTop(rowHeight), juce::Justification::centredLeft);
        if (const auto seed = session.keptPerformance())
        {
            g.setColour(look.palette().textSecondary);
            g.drawText(utf8(strings::editor::keepSeed).replace("{seed}", juce::String(*seed)),
                       performance.getBounds().translated(0, rowHeight), juce::Justification::centredRight);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(optionsPadding);
        area.removeFromTop(rowHeight);
        auto row = area.removeFromTop(rowHeight);
        performance.setBounds(row.removeFromRight(performance.idealWidth())
                                  .withSizeKeepingCentre(performance.idealWidth(), performance.idealHeight()));
        area.removeFromTop(rowHeight);
        reset.setBounds(area.removeFromBottom(reset.idealHeight()).withWidth(reset.idealWidth()));
    }

private:
    static constexpr int optionsWidth = 320;
    static constexpr int optionsHeight = 150;
    static constexpr int optionsPadding = 14;
    static constexpr int rowHeight = 26;

    void changeListenerCallback(juce::ChangeBroadcaster* /*source*/) override { update(); }

    void update()
    {
        performance.setSelected(session.keptPerformance() ? 1 : 0, juce::dontSendNotification);
        repaint();
    }

    Session& session;
    std::function<void()> closed; // More options' chevron turns back
    ui::SegmentedControl performance;
    ui::SidemanButton reset;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

GenerateRegion::GenerateRegion(Session& songSession, SidemanCore& sidemanCore, ModelSetup& modelSetup,
                               ui::Toast& toasts)
    : session(songSession)
    , core(sidemanCore)
    , setup(modelSetup)
    , toast(toasts)
    , quality(utf8(strings::editor::quality),
              {utf8(strings::editor::draft), utf8(strings::editor::good), utf8(strings::editor::best)})
    , takes(utf8(strings::editor::takes), {"1", "2", "3"})
    , length(utf8(strings::editor::length),
             {utf8(strings::editor::lengthChoices.at(0)), utf8(strings::editor::lengthChoices.at(1)),
              utf8(strings::editor::lengthChoices.at(2)), utf8(strings::editor::lengthChoices.at(3))})
    , generate(ui::SidemanButton::Kind::primary, utf8(strings::editor::generate))
    , cancel(ui::SidemanButton::Kind::secondary, utf8(strings::editor::cancel))
    , options(ui::SidemanButton::Kind::text, utf8(strings::editor::moreOptions), ui::tokens::icons::moreOptions)
{
    options.setTooltip(utf8(strings::editor::moreOptions) + "\n" + utf8(strings::editor::moreOptionsBody));
    options.setQuiet(true);
    options.setTrailingIcon(ui::tokens::icons::chevronDown);
    generate.setShortcut(utf8(strings::editor::generateShortcut));
    quality.setTooltip(ui::tooltipText(strings::tips::quality));
    takes.setTooltip(ui::tooltipText(strings::tips::takes));
    length.setTooltip(ui::tooltipText(strings::tips::length));
    generate.setTooltip(ui::tooltipText(strings::tips::generate));
    cancel.setTooltip(ui::tooltipText(strings::tips::cancelGenerate));
    options.onClick = [this]
    {
        showOptions();
    };
    quality.onChange([this](int index) { session.setQuality(qualities.at(static_cast<std::size_t>(index))); });
    takes.onChange([this](int index) { session.setTakeCount(index + 1); });
    length.onChange([this](int index)
                    { session.setPartLength(Session::partLengths.at(static_cast<std::size_t>(index))); });
    generate.onClick = [this]
    {
        trigger();
    };
    cancel.onClick = [this]
    {
        session.cancelGeneration();
    };
    for (auto* component : std::initializer_list<juce::Component*>{&quality, &takes, &length, &options, &generate,
                                                                   &cancel, &ring, &phases})
        addChildComponent(component);
    session.changes().addChangeListener(this);
    core.statusBroadcaster().addChangeListener(this);
    setup.changes().addChangeListener(this);
    update();
    startTimerHz(2);
}

void GenerateRegion::trigger()
{
    if (!generate.isShowing() || !generate.isEnabled())
        return;
    banner.reset();
    const auto& report = setup.report();
    if (session.song().state == Session::SongState::none && report && report->sketch && !report->sketch->ready())
    {
        askForSketch();
        return;
    }
    static_cast<void>(session.generate());
}

GenerateRegion::~GenerateRegion()
{
    stopTimer();
    setup.changes().removeChangeListener(this);
    session.changes().removeChangeListener(this);
    core.statusBroadcaster().removeChangeListener(this);
}

void GenerateRegion::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    update();
}

void GenerateRegion::timerCallback()
{
    // While generating: whether the take waits behind another Sideman's (UX_SPEC §6.15).
    if (!session.generation().jobId.empty() && session.generationWaiting() != showingWaiting)
    {
        showProgress();
        repaint();
    }
    if (session.song().state == Session::SongState::none && session.generation().jobId.empty())
    {
        const auto before = spanText;
        const bool lengthShown = length.isVisible();
        updateSpan();
        if (spanText != before || length.isVisible() != lengthShown)
        {
            resized();
            repaint();
        }
    }
}

void GenerateRegion::requestEstimate()
{
    const auto& song = session.song();
    if (song.state == Session::SongState::none || core.engineStatus().state != SidemanCore::EngineState::ready)
        return;
    const auto seconds = std::clamp(static_cast<int>(std::lround(song.durationSeconds)), 1, 240);
    const auto key = session.quality() + ":" + std::to_string(seconds);
    if (key == estimatedFor)
        return;
    estimatedFor = key;
    core.get("/v1/estimate?quality=" + session.quality() + "&duration_s=" + std::to_string(seconds),
             [safe = juce::Component::SafePointer<GenerateRegion>(this)](Result<std::string> answer)
             {
                 auto* self = safe.getComponent();
                 if (self == nullptr || !answer.ok())
                     return;
                 const auto document = json::Document::parse(answer.value());
                 if (!document.ok())
                     return;
                 const auto perTake = document.value().root()["seconds_per_take"].asNumber();
                 self->etaLine = perTake ? utf8(strings::editor::etaPerTake).replace("{eta}", ui::etaText(*perTake))
                                         : utf8(strings::editor::etaUnknown);
                 self->update();
             });
}

void GenerateRegion::updateSpan()
{
    const bool busy = !session.generation().jobId.empty();
    const bool withSong = session.song().state != Session::SongState::none;
    note = withSong ? etaLine : utf8(strings::editor::noSong);
    spanText = {};
    if (withSong || busy)
    {
        length.setVisible(false);
        return;
    }
    const auto span = session.songlessSpan();
    length.setVisible(span.source == Session::Span::Source::length);
    for (std::size_t i = 0; i < Session::partLengths.size(); ++i)
    {
        if (std::abs(session.partLength() - Session::partLengths.at(i)) < 0.5)
            length.setSelected(static_cast<int>(i), juce::dontSendNotification);
    }
    if (span.source != Session::Span::Source::length)
    {
        spanText = utf8(span.source == Session::Span::Source::timeSelection ? strings::editor::lengthFromSelection
                                                                            : strings::editor::lengthFromLoop)
                       .replace("{length}", ui::minutesAndSeconds(span.lengthSeconds))
                       .replace("{first}", juce::String(span.firstBar))
                       .replace("{last}", juce::String(span.lastBar));
    }
}

void GenerateRegion::update()
{
    const bool busy = !session.generation().jobId.empty();
    for (auto* control : std::initializer_list<juce::Component*>{&quality, &takes, &options, &generate})
        control->setVisible(!busy);
    requestEstimate();
    updateSpan();
    for (auto* progress : std::initializer_list<juce::Component*>{&cancel, &ring, &phases})
        progress->setVisible(busy);
    for (std::size_t i = 0; i < qualities.size(); ++i)
    {
        if (session.quality() == qualities.at(i))
            quality.setSelected(static_cast<int>(i), juce::dontSendNotification);
    }
    takes.setSelected(session.takeCount() - 1, juce::dontSendNotification);

    const auto blocker = session.generateBlocker();
    const bool engineReady = core.engineStatus().state == SidemanCore::EngineState::ready;
    // Until the engine's files are on disk there is nothing to generate with (UX_SPEC §5.2).
    const bool filesReady = setup.state() == ModelSetup::State::ready || setup.state() == ModelSetup::State::unknown;
    const auto& report = setup.report();
    if (report)
        session.applyDefaults(report->defaultQuality, report->onGraphicsCard ? 2 : 1);
    // Computers with little memory generate up to 60 s (plan §8.7).
    const double partSeconds = session.song().state != Session::SongState::none ? session.song().durationSeconds
                                                                                : session.songlessSpan().lengthSeconds;
    const bool tooLong = report && report->lowMemory && partSeconds > lowMemoryLongestSeconds;
    generate.setEnabled(blocker.empty() && engineReady && filesReady && !tooLong);
    reason = {};
    if (!engineReady)
        reason = utf8(strings::editor::reasonEngineNotReady);
    else if (!filesReady)
        reason = utf8(strings::editor::reasonNoEngineFiles);
    else if (blocker == "no_instrument")
        reason = utf8(strings::editor::reasonNoInstrument);
    else if (tooLong)
        reason = utf8(strings::editor::reasonLowMemory);
    else if (blocker == "no_description")
        reason = utf8(strings::editor::reasonEmpty);
    if (busy)
        showProgress();
    // Cancelled: a toast, once (UX_SPEC §6.8).
    if (session.generation().cancelled && !cancelShown)
        toast.show(utf8(strings::editor::generationCancelled));
    cancelShown = session.generation().cancelled;
    if (!session.generation().error.empty() && banner == nullptr)
        showFailure();
    resized();
    repaint();
}

void GenerateRegion::showOptions()
{
    // The chevron points up while the popover is open.
    options.setTrailingFlipped(true);
    ui::Popovers::open(std::make_unique<OptionsPopover>(session,
                                                        [safe = juce::Component::SafePointer<GenerateRegion>(this)]
                                                        {
                                                            if (auto* self = safe.getComponent())
                                                                self->options.setTrailingFlipped(false);
                                                        }),
                       options);
}

void GenerateRegion::askForSketch()
{
    const auto& report = setup.report();
    if (!report || !report->sketch)
        return;
    auto prompt = std::make_unique<SketchPrompt>(
        ui::sizeText(report->sketch->sizeBytes - report->sketch->onDiskBytes),
        [this] { setup.downloadSketch([&session = session] { static_cast<void>(session.generate()); }); });
    ui::Popovers::open(std::move(prompt), generate);
}

void GenerateRegion::showProgress()
{
    const auto& running = session.generation();
    const auto order = phaseOrder(running.withSong);
    juce::StringArray copy;
    int current = 0;
    // Waiting behind another Sideman's generation comes first (UX_SPEC §6.15).
    showingWaiting = session.generationWaiting();
    if (showingWaiting)
        copy.add(utf8(strings::phase::queued));
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        copy.add(phaseText(order.at(i), partPhrase(session.instrument()), instrumentName(session.instrument())));
        if (!showingWaiting && running.phase == order.at(i))
            current = static_cast<int>(i);
    }
    phases.setPhases(copy, current);
    if (running.total > 0)
        ring.setProgress(static_cast<double>(running.step) / static_cast<double>(running.total));
    else
        ring.setIndeterminate();
    eta = running.etaSeconds ? utf8(strings::editor::etaLeft).replace("{eta}", ui::etaText(*running.etaSeconds))
                             : juce::String();
}

void GenerateRegion::showFailure()
{
    const auto& running = session.generation();
    const auto message =
        running.error == "engine_stopped"
            ? utf8(strings::errors::engineStoppedDuringJob)
            : utf8(strings::errors::generateFailed).replace("{part}", juce::String(partPhrase(session.instrument())));
    banner = std::make_unique<ui::Banner>(ui::Banner::Level::error, message,
                                          juce::StringArray{utf8(strings::editor::tryAgain)});
    banner->onFix(
        [this](int /*fix*/)
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<GenerateRegion>(this)]
                {
                    if (auto* self = safe.getComponent())
                    {
                        self->banner.reset();
                        static_cast<void>(self->session.generate());
                    }
                });
        });
    banner->onDismiss(
        [this]
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<GenerateRegion>(this)]
                {
                    if (auto* self = safe.getComponent())
                    {
                        self->banner.reset();
                        self->resized();
                    }
                });
        });
    addAndMakeVisible(*banner);
}

juce::Rectangle<int> GenerateRegion::rowArea() const
{
    auto area = getLocalBounds();
    if (note.isNotEmpty() && quality.isVisible())
        area.removeFromBottom(noteHeight);
    return area;
}

void GenerateRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const juce::Font caption(look.typography().font(ui::tokens::type::caption));
    if (quality.isVisible() && labelled)
    {
        // The controls' labels, left of their segments.
        const juce::Font labels(look.typography().font(ui::tokens::type::captionStrong));
        g.setColour(look.palette().textSecondary);
        g.setFont(labels);
        for (const auto& [control, label] :
             {std::pair<const ui::SegmentedControl*, const char*>{&quality, strings::editor::quality},
              std::pair<const ui::SegmentedControl*, const char*>{&takes, strings::editor::takes},
              std::pair<const ui::SegmentedControl*, const char*>{&length, strings::editor::length}})
        {
            if (!control->isVisible())
                continue;
            const auto width = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(labels, utf8(label))));
            g.drawText(utf8(label), control->getBounds().withX(control->getX() - labelGap - width).withWidth(width),
                       juce::Justification::centredRight);
        }
    }
    g.setFont(caption);
    if (generate.isVisible() && spanText.isNotEmpty())
    {
        g.setColour(look.palette().textSecondary);
        g.drawText(spanText, rowArea().withLeft(takes.getRight() + gap).withRight(generate.getX() - gap),
                   juce::Justification::centredLeft);
    }
    // Under Quality: why Generate cannot run yet, else the time per take or the line without a song (UX_SPEC §5.5).
    if (quality.isVisible())
    {
        const auto line = reason.isNotEmpty() ? reason : note;
        g.setColour(reason.isNotEmpty() ? look.palette().textPrimary : look.palette().textSecondary);
        g.drawText(line, getLocalBounds().withTop(quality.getBottom() + noteGap).withRight(generate.getX() - gap),
                   juce::Justification::topLeft, true);
    }
    if (cancel.isVisible() && eta.isNotEmpty())
    {
        g.setColour(look.palette().textSecondary);
        g.drawText(eta, getLocalBounds().withLeft(phases.getRight() + gap).withRight(cancel.getX() - gap),
                   juce::Justification::centredRight);
    }
}

void GenerateRegion::resized()
{
    auto area = getLocalBounds();
    if (banner != nullptr)
    {
        banner->setBounds(area.withHeight(banner->idealHeight(area.getWidth())));
        banner->toFront(false);
    }
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const juce::Font labels(look.typography().font(ui::tokens::type::captionStrong));
    const auto labelWidth = [&labels](const char* label)
    {
        return static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(labels, utf8(label)))) + labelGap;
    };
    const juce::Font caption(look.typography().font(ui::tokens::type::caption));
    const int spanWidth =
        spanText.isNotEmpty()
            ? static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(caption, spanText))) + gap
            : 0;
    const auto generateWidth = std::max(generate.idealWidth(), 140);
    // The labels show when the window is not narrow and the row has room for them (UX_SPEC §3.4).
    const int controls = quality.idealWidth() + gap + takes.idealWidth() + gap
                         + (length.isVisible() ? length.idealWidth() + gap : 0) + spanWidth + options.idealWidth();
    const int withLabels = controls + labelWidth(strings::editor::quality) + labelWidth(strings::editor::takes)
                           + (length.isVisible() ? labelWidth(strings::editor::length) : 0);
    const auto* parent = getParentComponent();
    const int window = parent != nullptr ? parent->getWidth() : getWidth();
    labelled = window >= ui::tokens::layout::narrowWidth && withLabels + gap + generateWidth <= area.getWidth();

    const auto row = rowArea();
    const auto centreY = row.getCentreY();
    int x = 0;
    const auto place = [&](ui::SegmentedControl& control, const char* label)
    {
        if (labelled)
            x += labelWidth(label);
        control.setBounds(x, centreY - (control.idealHeight() / 2), control.idealWidth(), control.idealHeight());
        if (control.isVisible())
            x = control.getRight() + gap;
    };
    place(quality, strings::editor::quality);
    place(takes, strings::editor::takes);
    if (length.isVisible())
        place(length, strings::editor::length);
    // After Length, or after the selection's or loop's length when the part covers one.
    x += spanWidth;
    options.setBounds(x, centreY - (options.idealHeight() / 2), options.idealWidth(), options.idealHeight());
    // Generate spans the row and the line under it (the prototype's two grid rows).
    generate.setBounds(area.getRight() - generateWidth, area.getCentreY() - (generateHeight / 2), generateWidth,
                       generateHeight);
    ring.setTopLeftPosition(0, area.getCentreY() - (ring.getHeight() / 2));
    phases.setBounds(ring.getRight() + gap, area.getCentreY() - (ui::PhaseList::idealHeight() / 2), 280,
                     ui::PhaseList::idealHeight());
    cancel.setBounds(area.getRight() - cancel.idealWidth(), area.getCentreY() - (cancel.idealHeight() / 2),
                     cancel.idealWidth(), cancel.idealHeight());
}
} // namespace sideman
