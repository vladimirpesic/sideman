#include "editor/Regions.h"

#include "ui/SidemanLookAndFeel.h"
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

constexpr int gap = 8;
} // namespace

ListenRegion::ListenRegion(Session& songSession)
    : session(songSession)
    , grab(ui::SidemanButton::Kind::secondary, utf8(strings::editor::grab), ui::tokens::icons::grab)
    , replace(ui::SidemanButton::Kind::text, utf8(strings::editor::replace))
{
    grab.onClick = [this]
    {
        if (auto grabbed = session.grabFromProject(); !grabbed.ok())
            showError(grabbed.error(), {});
    };
    replace.onClick = [this]
    {
        banner.reset();
        session.clearSong();
    };
    for (auto* component : std::initializer_list<juce::Component*>{&grab, &replace, &tempo, &metre, &key, &style})
        addChildComponent(component);
    session.changes().addChangeListener(this);
    update();
}

ListenRegion::~ListenRegion()
{
    session.changes().removeChangeListener(this);
}

void ListenRegion::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    update();
}

void ListenRegion::update()
{
    const auto& song = session.song();
    const bool hasSong = song.state != Session::SongState::none;
    grab.setVisible(!hasSong && session.canGrab());
    replace.setVisible(hasSong);
    for (auto* chip : {&tempo, &metre, &key, &style})
        chip->setVisible(hasSong);
    if (hasSong)
    {
        tempo.setValue(juce::String::fromUTF8("\u2669 ") + juce::String(juce::roundToInt(song.bpm)),
                       ui::tokens::icons::tempo);
        metre.setValue(juce::String(song.signature.numerator) + "/" + juce::String(song.signature.denominator));
        if (song.keyscale)
            key.setValue(juce::String(*song.keyscale));
        else if (song.state == Session::SongState::analysing)
            key.setLoading(ui::SongChip::Skeleton::regular);
        else
            key.setValue(utf8(strings::editor::keyUnknown));
        if (song.state == Session::SongState::analysing)
        {
            style.setLoading(ui::SongChip::Skeleton::wide);
        }
        else
        {
            juce::StringArray genres;
            for (const auto& genre : song.genres)
                genres.add(juce::String(genre));
            style.setValue(genres.isEmpty() ? juce::String::fromUTF8("\u2013") : genres.joinIntoString(", "));
        }
        if (song.state == Session::SongState::failed && banner == nullptr)
            showError(makeError("analysis_failed", ""), {});
    }
    resized();
    repaint();
}

void ListenRegion::showError(const Error& error, const juce::String& fileName)
{
    juce::String message;
    if (error.code == "song_too_short")
        message = utf8(strings::errors::songTooShort).replace("{seconds}", juce::String(error.message));
    else if (error.code == "nothing_to_grab")
        message = utf8(strings::errors::grabNothing);
    else if (error.code == "unreadable_audio")
        message = utf8(strings::errors::dropUnreadable).replace("{file name}", fileName);
    else if (error.code == "analysis_failed")
        message = utf8(strings::errors::analysisFailed);
    else
        message = utf8(strings::errors::grabFailed);
    banner = std::make_unique<ui::Banner>(error.code == "analysis_failed" ? ui::Banner::Level::warning
                                                                          : ui::Banner::Level::error,
                                          message, juce::StringArray{});
    banner->onDismiss(
        [this]
        {
            juce::MessageManager::callAsync(
                [safe = juce::Component::SafePointer<ListenRegion>(this)]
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

bool ListenRegion::isInterestedInFileDrag(const juce::StringArray& files)
{
    return files.size() == 1;
}

void ListenRegion::filesDropped(const juce::StringArray& files, int /*x*/, int /*y*/)
{
    banner.reset();
    const juce::File file(files[0]);
    if (auto used = session.useFile(file); !used.ok())
        showError(used.error(), file.getFileName());
    resized();
}

void ListenRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const auto& song = session.song();
    if (song.state == Session::SongState::none)
    {
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::body)));
        auto area = getLocalBounds();
        if (grab.isVisible())
            area.removeFromLeft(grab.getRight() + gap);
        g.drawText(utf8(strings::editor::drop), area, juce::Justification::centredLeft);
        return;
    }
    // The song card: the captured section's waveform.
    const auto box = waveformArea.toFloat();
    g.setColour(palette.surface2);
    g.fillRoundedRectangle(box, ui::tokens::radius::small);
    if (!song.overview.empty())
    {
        g.setColour(palette.accent.withAlpha(0.8f));
        const auto columns = static_cast<int>(box.getWidth());
        for (int x = 0; x < columns; ++x)
        {
            const auto index =
                static_cast<std::size_t>(static_cast<double>(x) / columns * static_cast<double>(song.overview.size()));
            const float peak = std::min(1.0f, song.overview[std::min(index, song.overview.size() - 1)]);
            const float half = peak * (box.getHeight() / 2.0f - 2.0f);
            g.fillRect(box.getX() + static_cast<float>(x), box.getCentreY() - half, 1.0f, std::max(1.0f, half * 2.0f));
        }
    }
    if (song.state == Session::SongState::analysing)
    {
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(utf8(strings::phase::listening), tempo.getBounds().withX(style.getRight() + gap).withWidth(320),
                   juce::Justification::centredLeft);
    }
}

void ListenRegion::resized()
{
    auto area = getLocalBounds();
    if (banner != nullptr)
        banner->setBounds(area.removeFromTop(banner->idealHeight(area.getWidth())));
    if (session.song().state == Session::SongState::none)
    {
        grab.setBounds(0, (getHeight() - grab.idealHeight()) / 2, grab.idealWidth(), grab.idealHeight());
        return;
    }
    replace.setBounds(area.getRight() - replace.idealWidth(), area.getY() + 4, replace.idealWidth(),
                      replace.idealHeight());
    auto card = area.withTrimmedRight(replace.idealWidth() + gap);
    auto chips = card.removeFromBottom(ui::SongChip::idealHeight());
    waveformArea = card.reduced(0, 4);
    for (auto* chip : {&tempo, &metre, &key, &style})
    {
        chip->setBounds(chips.removeFromLeft(chip->getWidth()));
        chips.removeFromLeft(gap);
    }
}
} // namespace sideman
