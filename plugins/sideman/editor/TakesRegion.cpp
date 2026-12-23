#include "editor/Regions.h"

#include "SidemanProcessor.h"
#include "ui/Strings.h"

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

juce::String fullName(const std::string& track)
{
    for (const auto& name : strings::instruments)
    {
        if (track == name.track)
            return utf8(name.full);
    }
    return {track};
}
} // namespace

// One take: its number, instrument and description; click makes it the take that plays, dragging it out gives a WAV
// copy, right-click offers Export audio… and Delete (UX_SPEC §6.11).
class TakesRegion::Card final
    : public juce::Component
    , public juce::SettableTooltipClient
{
public:
    Card(TakesRegion& region, const TakeInfo& take, int number)
        : owner(region)
        , id(take.id)
        , title(utf8(strings::editor::take).replace("{n}", juce::String(number)))
        , instrument(fullName(take.instrument))
        , caption(juce::String(take.captionUsed))
    {
        setTitle(title + ", " + instrument);
        setTooltip(caption);
        setWantsKeyboardFocus(true);
    }

    [[nodiscard]] const std::string& takeId() const noexcept { return id; }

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
        auto content = getLocalBounds().reduced(12, 10);
        g.setColour(palette.textPrimary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::bodyStrong)));
        g.drawText(title, content.removeFromTop(20), juce::Justification::centredLeft);
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(instrument, content.removeFromTop(18), juce::Justification::centredLeft);
        g.drawFittedText(caption, content, juce::Justification::topLeft, 2);
        if (hasKeyboardFocus(false))
        {
            g.setColour(palette.accent);
            g.drawRoundedRectangle(box.expanded(1.0f), ui::tokens::radius::medium + 1.0f, 2.0f);
        }
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            showMenu();
            return;
        }
        if (!dragged && getLocalBounds().contains(event.getPosition()))
            owner.session.setActiveTake(id);
        dragged = false;
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (dragged || event.getDistanceFromDragStart() < 8)
            return;
        dragged = true;
        if (auto file = owner.session.exportTake(id); file.ok())
            juce::DragAndDropContainer::performExternalDragDropOfFiles({file.value().getFullPathName()}, false, this);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey)
        {
            owner.session.setActiveTake(id);
            return true;
        }
        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        {
            owner.session.deleteTake(id);
            return true;
        }
        return false;
    }

private:
    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(utf8(strings::editor::exportAudio), [this] { owner.exportTake(id); });
        menu.addItem(utf8(strings::editor::deleteTake), [this] { owner.session.deleteTake(id); });
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this));
    }

    TakesRegion& owner;
    std::string id;
    juce::String title;
    juce::String instrument;
    juce::String caption;
    bool dragged = false;
};

TakesRegion::TakesRegion(Session& songSession, juce::AudioProcessorValueTreeState& state)
    : session(songSession)
    , parameters(state)
    , monitor(utf8(strings::editor::takes), {utf8(strings::editor::withSong), utf8(strings::editor::alone)},
              ui::SegmentedControl::Size::small)
    , level(utf8(strings::editor::takeLevel), {.minimum = -60.0, .maximum = 12.0, .step = 0.5, .fineStep = 0.1},
            [](double decibels)
            { return juce::String(decibels, 1).replace("-", juce::String::fromUTF8("\xe2\x88\x92")) + " dB"; })
{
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
    addAndMakeVisible(monitor);
    addAndMakeVisible(level);
    session.changes().addChangeListener(this);
    rebuild();
}

TakesRegion::~TakesRegion()
{
    session.changes().removeChangeListener(this);
}

void TakesRegion::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    rebuild();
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
        resized();
    }
    for (auto& card : cards)
        card->repaint();
    repaint();
}

void TakesRegion::exportTake(const std::string& id)
{
    auto copy = session.exportTake(id);
    if (!copy.ok())
        return;
    chooser = std::make_unique<juce::FileChooser>(
        utf8(strings::editor::exportAudio),
        juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile(copy.value().getFileName()),
        "*.wav");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [source = copy.value()](const juce::FileChooser& chosen)
                         {
                             const auto target = chosen.getResult();
                             if (target != juce::File())
                                 static_cast<void>(source.copyFileTo(target));
                         });
}

void TakesRegion::paint(juce::Graphics& g)
{
    if (!cards.empty())
        return;
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    g.setColour(look.palette().textSecondary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
    g.drawText(utf8(strings::editor::takesEmpty), getLocalBounds().withTrimmedTop(36), juce::Justification::centred);
}

void TakesRegion::resized()
{
    auto area = getLocalBounds();
    auto controls = area.removeFromTop(32);
    monitor.setBounds(controls.removeFromLeft(monitor.idealWidth())
                          .withSizeKeepingCentre(monitor.idealWidth(), monitor.idealHeight()));
    controls.removeFromLeft(gap * 2);
    level.setBounds(controls.removeFromLeft(220));
    area.removeFromTop(4);
    for (auto& card : cards)
    {
        card->setBounds(area.removeFromLeft(cardWidth));
        area.removeFromLeft(gap);
    }
}
} // namespace sideman
