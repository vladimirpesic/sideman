#include "editor/Regions.h"

#include "ui/Format.h"
#include "ui/Strings.h"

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

constexpr int gap = 12;
constexpr int noteGap = 2;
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
                         juce::Justification::topLeft, 3);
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
{
    quality.onChange([this](int index) { session.setQuality(qualities.at(static_cast<std::size_t>(index))); });
    takes.onChange([this](int index) { session.setTakeCount(index + 1); });
    length.onChange([this](int index)
                    { session.setPartLength(Session::partLengths.at(static_cast<std::size_t>(index))); });
    generate.onClick = [this]
    {
        banner.reset();
        const auto& report = setup.report();
        if (session.song().state == Session::SongState::none && report && report->sketch && !report->sketch->ready())
        {
            askForSketch();
            return;
        }
        static_cast<void>(session.generate());
    };
    cancel.onClick = [this]
    {
        session.cancelGeneration();
    };
    for (auto* component :
         std::initializer_list<juce::Component*>{&quality, &takes, &length, &generate, &cancel, &ring, &phases})
        addChildComponent(component);
    session.changes().addChangeListener(this);
    core.statusBroadcaster().addChangeListener(this);
    setup.changes().addChangeListener(this);
    update();
    startTimerHz(2);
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

void GenerateRegion::updateSpan()
{
    const bool busy = !session.generation().jobId.empty();
    const bool withSong = session.song().state != Session::SongState::none;
    note = withSong ? juce::String() : utf8(strings::editor::noSong);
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
    for (auto* control : std::initializer_list<juce::Component*>{&quality, &takes, &generate})
        control->setVisible(!busy);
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

void GenerateRegion::askForSketch()
{
    const auto& report = setup.report();
    if (!report || !report->sketch)
        return;
    auto prompt = std::make_unique<SketchPrompt>(
        ui::sizeText(report->sketch->sizeBytes - report->sketch->onDiskBytes),
        [this] { setup.downloadSketch([&session = session] { static_cast<void>(session.generate()); }); });
    juce::CallOutBox::launchAsynchronously(std::move(prompt), generate.getScreenBounds(), nullptr);
}

void GenerateRegion::showProgress()
{
    const auto& running = session.generation();
    const auto order = phaseOrder(running.withSong);
    juce::StringArray copy;
    int current = 0;
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        copy.add(phaseText(order.at(i), partPhrase(session.instrument()), instrumentName(session.instrument())));
        if (running.phase == order.at(i))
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

int GenerateRegion::rowEnd() const
{
    return length.isVisible() ? length.getRight() : takes.getRight();
}

void GenerateRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    g.setColour(look.palette().textSecondary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
    if (generate.isVisible() && reason.isNotEmpty())
        g.drawText(reason, rowArea().withLeft(rowEnd() + gap).withRight(generate.getX() - gap),
                   juce::Justification::centredRight);
    if (generate.isVisible() && spanText.isNotEmpty())
        g.drawText(spanText, rowArea().withLeft(takes.getRight() + gap).withRight(generate.getX() - gap),
                   juce::Justification::centredLeft);
    if (quality.isVisible() && note.isNotEmpty())
        g.drawText(note, getLocalBounds().withTop(quality.getBottom() + noteGap), juce::Justification::topLeft);
    if (cancel.isVisible() && eta.isNotEmpty())
        g.drawText(eta, getLocalBounds().withLeft(phases.getRight() + gap).withRight(cancel.getX() - gap),
                   juce::Justification::centredRight);
}

void GenerateRegion::resized()
{
    auto area = getLocalBounds();
    if (banner != nullptr)
    {
        banner->setBounds(area.withHeight(banner->idealHeight(area.getWidth())));
        banner->toFront(false);
    }
    const auto row = rowArea();
    const auto centreY = row.getCentreY();
    quality.setBounds(quality.idealWidth() > 0 ? juce::Rectangle<int>(0, centreY - (quality.idealHeight() / 2),
                                                                      quality.idealWidth(), quality.idealHeight())
                                               : juce::Rectangle<int>());
    takes.setBounds(quality.getRight() + gap, centreY - (takes.idealHeight() / 2), takes.idealWidth(),
                    takes.idealHeight());
    length.setBounds(takes.getRight() + gap, centreY - (length.idealHeight() / 2), length.idealWidth(),
                     length.idealHeight());
    const auto generateWidth = std::max(generate.idealWidth(), 140);
    generate.setBounds(area.getRight() - generateWidth, centreY - (generate.idealHeight() / 2), generateWidth,
                       generate.idealHeight());
    ring.setTopLeftPosition(0, centreY - (ring.getHeight() / 2));
    phases.setBounds(ring.getRight() + gap, centreY - (ui::PhaseList::idealHeight() / 2), 280,
                     ui::PhaseList::idealHeight());
    cancel.setBounds(area.getRight() - cancel.idealWidth(), centreY - (cancel.idealHeight() / 2), cancel.idealWidth(),
                     cancel.idealHeight());
}
} // namespace sideman
