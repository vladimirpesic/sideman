#include "editor/Regions.h"

#include "ui/Strings.h"

#include <cmath>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int gap = 12;
const std::array<const char*, 3> qualities{"draft", "good", "best"};

// The phases a part over a song goes through (UX_SPEC §9.2).
juce::StringArray phaseCopy(const std::string& part)
{
    namespace phase = strings::phase;
    return {utf8(phase::preparing), utf8(phase::reading), utf8(phase::writing).replace("{part}", juce::String(part)),
            utf8(phase::rendering), utf8(phase::locking)};
}

int phaseIndex(const std::string& phase)
{
    const std::array<const char*, 5> order{"preparing", "reading", "writing", "rendering", "locking"};
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        if (phase == order.at(i))
            return static_cast<int>(i);
    }
    return 0;
}

// "About {n} min" and the like (UX_SPEC §1.1, estimated times).
juce::String etaText(double seconds)
{
    if (seconds < 60.0)
        return juce::String::fromUTF8("Less than a minute");
    const auto minutes = static_cast<int>(std::lround(seconds / 60.0));
    return "About " + juce::String(minutes) + " min";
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

GenerateRegion::GenerateRegion(Session& songSession, SidemanCore& sidemanCore)
    : session(songSession)
    , core(sidemanCore)
    , quality(utf8(strings::editor::quality),
              {utf8(strings::editor::draft), utf8(strings::editor::good), utf8(strings::editor::best)})
    , takes(utf8(strings::editor::takes), {"1", "2", "3"})
    , generate(ui::SidemanButton::Kind::primary, utf8(strings::editor::generate))
    , cancel(ui::SidemanButton::Kind::secondary, utf8(strings::editor::cancel))
{
    quality.onChange([this](int index) { session.setQuality(qualities.at(static_cast<std::size_t>(index))); });
    takes.onChange([this](int index) { session.setTakeCount(index + 1); });
    generate.onClick = [this]
    {
        banner.reset();
        static_cast<void>(session.generate());
    };
    cancel.onClick = [this]
    {
        session.cancelGeneration();
    };
    for (auto* component :
         std::initializer_list<juce::Component*>{&quality, &takes, &generate, &cancel, &ring, &phases})
        addChildComponent(component);
    session.changes().addChangeListener(this);
    core.statusBroadcaster().addChangeListener(this);
    update();
}

GenerateRegion::~GenerateRegion()
{
    session.changes().removeChangeListener(this);
    core.statusBroadcaster().removeChangeListener(this);
}

void GenerateRegion::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    update();
}

void GenerateRegion::update()
{
    const bool busy = !session.generation().jobId.empty();
    for (auto* control : std::initializer_list<juce::Component*>{&quality, &takes, &generate})
        control->setVisible(!busy);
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
    generate.setEnabled(blocker.empty() && engineReady);
    reason = {};
    if (!engineReady)
        reason = utf8(strings::editor::reasonEngineNotReady);
    else if (blocker == "no_description")
        reason = utf8(strings::editor::reasonEmpty);
    if (busy)
        showProgress();
    if (!session.generation().error.empty() && banner == nullptr)
        showFailure();
    resized();
    repaint();
}

void GenerateRegion::showProgress()
{
    const auto& running = session.generation();
    phases.setPhases(phaseCopy(partPhrase(session.instrument())), phaseIndex(running.phase));
    if (running.total > 0)
        ring.setProgress(static_cast<double>(running.step) / static_cast<double>(running.total));
    else
        ring.setIndeterminate();
    eta = running.etaSeconds ? utf8(strings::editor::etaLeft).replace("{eta}", etaText(*running.etaSeconds))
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

void GenerateRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    g.setColour(look.palette().textSecondary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
    if (generate.isVisible() && reason.isNotEmpty())
        g.drawText(reason, getLocalBounds().withLeft(takes.getRight() + gap).withRight(generate.getX() - gap),
                   juce::Justification::centredRight);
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
    const auto centreY = area.getCentreY();
    quality.setBounds(quality.idealWidth() > 0 ? juce::Rectangle<int>(0, centreY - (quality.idealHeight() / 2),
                                                                      quality.idealWidth(), quality.idealHeight())
                                               : juce::Rectangle<int>());
    takes.setBounds(quality.getRight() + gap, centreY - (takes.idealHeight() / 2), takes.idealWidth(),
                    takes.idealHeight());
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
