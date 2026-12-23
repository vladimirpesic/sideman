// The UI kit gallery (task P6.5): every finished Sideman component in its states, in the dark and the light theme side
// by side, for the owner's review and the T7 baselines. A development tool, never shipped.
//
//   sideman-gallery                 opens the gallery window (with a Reduce motion & effects switch)
//   sideman-gallery --render DIR    opens it, writes gallery-{dark,light}.png and gallery-{dark,light}@2x.png into DIR
//                                   once the components' entry transitions have run, and quits
//
// Both need a display (Xvfb on CI, as for the T7 renders): the components advance their transitions on its refresh.

#include "ui/BalanceDots.h"
#include "ui/Banner.h"
#include "ui/Buttons.h"
#include "ui/CheckLine.h"
#include "ui/DescriptionChip.h"
#include "ui/InstrumentTiles.h"
#include "ui/NotesChip.h"
#include "ui/PhaseList.h"
#include "ui/ProgressRing.h"
#include "ui/SegmentedControl.h"
#include "ui/SidemanLookAndFeel.h"
#include "ui/SongChip.h"
#include "ui/Strings.h"
#include "ui/SuggestionCard.h"
#include "ui/Toggle.h"
#include "ui/ValueSlider.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

namespace
{
using namespace sideman::ui;

constexpr int columnWidth = 1000; // the ten instrument tiles at their minimum width
constexpr int rowHeight = 36;     // at least; taller items get their height and 8 px
constexpr int labelWidth = 140;
constexpr int margin = 24;
// Longer than the longest transition (tokens motion.durations.maximum), so a render shows the settled states.
constexpr int settleMs = tokens::motion::maximumMs + 200;

juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

// One theme's column: a heading and labelled rows of components.
class ThemeColumn final : public juce::Component
{
public:
    ThemeColumn(const tokens::Theme& theme, juce::String name)
        : look(theme)
        , title(std::move(name))
    {
        setLookAndFeel(&look);
        addRow("Primary button", items(make<SidemanButton>(SidemanButton::Kind::primary, "Generate"),
                                       busy(make<SidemanButton>(SidemanButton::Kind::primary, "Generate")),
                                       disabled(make<SidemanButton>(SidemanButton::Kind::primary, "Generate"))));
        addRow("Small button", items(small(make<SidemanButton>(SidemanButton::Kind::secondary, "Restart engine")),
                                     small(make<SidemanButton>(SidemanButton::Kind::primary, "Try again"))));
        addRow("Secondary button", items(make<SidemanButton>(SidemanButton::Kind::secondary, "Cancel"),
                                         disabled(make<SidemanButton>(SidemanButton::Kind::secondary, "Cancel"))));
        addRow("Text button", items(make<SidemanButton>(SidemanButton::Kind::text, "Replace"),
                                    make<SidemanButton>(SidemanButton::Kind::text, "Show in folder")));
        addRow("Icon button",
               items(make<SidemanButton>(SidemanButton::Kind::icon, "Settings", tokens::icons::settings),
                     toggled(make<SidemanButton>(SidemanButton::Kind::icon, "Pin", tokens::icons::pinned)),
                     make<SidemanButton>(SidemanButton::Kind::icon, "Delete", tokens::icons::trash)));
        addRow("Segmented control",
               items(segmented(SegmentedControl::Size::regular, {"Draft", "Standard", "High"}, 1),
                     disabled(segmented(SegmentedControl::Size::regular, {"With song", "Alone"}, 0)),
                     segmented(SegmentedControl::Size::small, {"1", "2", "4"}, 2)));
        addRow("Toggle", items(toggle("Show tips and hints", false), toggle("Write out notes automatically", true),
                               disabled(toggle("Reduce motion & effects", true))));
        addRow("Slider",
               items(slider("Take level", {.minimum = -60.0, .maximum = 12.0, .step = 0.5, .fineStep = 0.1}, -3.5,
                            " dB", 1),
                     slider("Memory budget", {.minimum = 4.0, .maximum = 32.0, .step = 1.0, .fineStep = 1.0}, 12.0,
                            " GB", 0),
                     disabled(slider("Memory budget", {.minimum = 4.0, .maximum = 32.0, .step = 1.0, .fineStep = 1.0},
                                     16.0, " GB", 0))));
        addRow("Progress ring", items(ring(ProgressRing::largeDiameter, ProgressRing::State::determinate, 0.42),
                                      ring(ProgressRing::largeDiameter, ProgressRing::State::indeterminate, 0.0),
                                      ring(ProgressRing::largeDiameter, ProgressRing::State::done, 1.0),
                                      ring(ProgressRing::largeDiameter, ProgressRing::State::cancelled, 0.6),
                                      ring(ProgressRing::smallDiameter, ProgressRing::State::determinate, 0.7),
                                      ring(ProgressRing::smallDiameter, ProgressRing::State::indeterminate, 0.0)));
        addRow("Notes chip", items(notesChip(NotesChip::State::writing), notesChip(NotesChip::State::ready),
                                   notesChip(NotesChip::State::showing), notesChip(NotesChip::State::failed),
                                   notesChip(NotesChip::State::notWritten)));
        addRow("Phase list", items(phases()), true);
        addRow("Instrument tiles", items(tiles()), true);
        addRow("Suggestion cards",
               items(suggestion("Walking bass", "warm upright bass, walking quarter notes, relaxed swing", false),
                     suggestion("Funk slap", "punchy slap bass, syncopated sixteenths, tight with the kick", true),
                     loadingSuggestion()));
        addRow("Song chips",
               items(songChip(juce::String::fromUTF8("♩ 96"), {}, false, false), songChip("7/8", {}, true, false),
                     songChip("A minor", tokens::icons::pinned, false, true), songChip("Soul, funk", {}, false, true),
                     loadingChip(SongChip::Skeleton::regular), loadingChip(SongChip::Skeleton::wide)));
        addRow("Balance dots", items(dots({false, false, false, false}), dots({true, true, false, false}),
                                     dots({true, true, true, true})));
        addRow("Description chips", items(chip("warm round tone", true, false),
                                          chip("locked to the kick", false, false), chip("laid-back", true, true)));
        addRow("Banner, error", items(banner(Banner::Level::error, {"Restart engine"})), true);
        addRow("Banner, warning", items(banner(Banner::Level::warning, {"Restart engine", "Copy diagnostics"})), true);
        auto line = std::make_unique<CheckLine>();
        line->setHints({{.id = "hint.g1",
                         .warning = true,
                         .message = utf8("Sideman takes the tempo and time signature from your project and the key "
                                         "from your song, so you can leave out “120 bpm”."),
                         .fixLabels = {"Remove"}},
                        {.id = "hint.g6",
                         .warning = false,
                         .message = utf8("Add how it should sound or be played, e.g. “warm fingerstyle electric "
                                         "bass”."),
                         .fixLabels = {utf8("Add…")}}});
        std::vector<std::unique_ptr<juce::Component>> lineRow;
        lineRow.push_back(std::move(line));
        addRow("Check line", std::move(lineRow), true);
        setSize(columnWidth, rowTop(rows.size()) + margin);
    }

    ~ThemeColumn() override
    {
        rows.clear();
        setLookAndFeel(nullptr);
    }

    ThemeColumn(const ThemeColumn&) = delete;
    ThemeColumn& operator=(const ThemeColumn&) = delete;
    ThemeColumn(ThemeColumn&&) = delete;
    ThemeColumn& operator=(ThemeColumn&&) = delete;

    void setReduceMotion(bool reduced) { look.setReduceMotion(reduced); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(look.palette().background);
        g.setColour(look.palette().textPrimary);
        g.setFont(juce::Font(look.typography().font(tokens::type::heading)));
        g.drawText(title, margin, margin, getWidth() - (2 * margin), 26, juce::Justification::centredLeft);
        g.setFont(juce::Font(look.typography().font(tokens::type::caption)));
        g.setColour(look.palette().textSecondary);
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            g.drawText(rows[i].label, margin, rowTop(i), labelWidth, rows[i].height, juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            int x = margin + labelWidth;
            for (auto& item : rows[i].items)
            {
                const int width = rows[i].fill ? getWidth() - x - margin : widthOf(*item);
                const int height = itemHeight(*item);
                item->setBounds(x, rowTop(i) + ((rows[i].height - height) / 2), width, height);
                x += width + static_cast<int>(tokens::spacing::m);
            }
        }
    }

private:
    struct Row
    {
        juce::String label;
        std::vector<std::unique_ptr<juce::Component>> items;
        bool fill = false;
        int height = rowHeight;
    };

    // The components of one row.
    template <typename... Parts>
    static std::vector<std::unique_ptr<juce::Component>> items(Parts... parts)
    {
        std::vector<std::unique_ptr<juce::Component>> list;
        (list.push_back(std::move(parts)), ...);
        return list;
    }

    template <typename T, typename... Args>
    static std::unique_ptr<juce::Component> make(Args&&... args)
    {
        return std::make_unique<T>(std::forward<Args>(args)...);
    }

    static std::unique_ptr<juce::Component> busy(std::unique_ptr<juce::Component> button)
    {
        dynamic_cast<SidemanButton&>(*button).setBusy(true);
        return button;
    }

    static std::unique_ptr<juce::Component> small(std::unique_ptr<juce::Component> button)
    {
        dynamic_cast<SidemanButton&>(*button).setSmall(true);
        return button;
    }

    static std::unique_ptr<juce::Component> disabled(std::unique_ptr<juce::Component> component)
    {
        component->setEnabled(false);
        return component;
    }

    static std::unique_ptr<juce::Component> toggled(std::unique_ptr<juce::Component> button)
    {
        dynamic_cast<SidemanButton&>(*button).setToggleState(true, juce::dontSendNotification);
        return button;
    }

    static std::unique_ptr<juce::Component> dots(const std::array<bool, 4>& covered)
    {
        auto balance = std::make_unique<BalanceDots>();
        balance->setCoverage(covered);
        return balance;
    }

    static std::unique_ptr<juce::Component> segmented(SegmentedControl::Size size, const juce::StringArray& labels,
                                                      int selected)
    {
        auto control = std::make_unique<SegmentedControl>("Gallery", labels, size);
        control->setSelected(selected, juce::dontSendNotification);
        return control;
    }

    static std::unique_ptr<juce::Component> toggle(const char* label, bool on)
    {
        auto control = std::make_unique<Toggle>(utf8(label));
        control->setOn(on, juce::dontSendNotification);
        return control;
    }

    static std::unique_ptr<juce::Component> ring(float diameter, ProgressRing::State state, double fraction)
    {
        auto progress = std::make_unique<ProgressRing>(diameter);
        switch (state)
        {
        case ProgressRing::State::determinate:
            progress->setProgress(fraction);
            break;
        case ProgressRing::State::indeterminate:
            progress->setIndeterminate();
            break;
        case ProgressRing::State::done:
            progress->setDone();
            break;
        case ProgressRing::State::cancelled:
            progress->setProgress(fraction);
            progress->setCancelled();
            break;
        }
        return progress;
    }

    static std::unique_ptr<juce::Component> notesChip(NotesChip::State state)
    {
        auto chip = std::make_unique<NotesChip>();
        chip->setState(state);
        chip->setSize(NotesChip::chipWidth, NotesChip::chipHeight);
        return chip;
    }

    static std::unique_ptr<juce::Component> phases()
    {
        namespace phase = sideman::strings::phase;
        auto list = std::make_unique<PhaseList>();
        list->setPhases({utf8(phase::preparing), utf8(phase::reading),
                         utf8(phase::writing).replace("{part}", "bass part"), utf8(phase::rendering),
                         utf8(phase::locking)},
                        2);
        return list;
    }

    static std::unique_ptr<juce::Component> banner(Banner::Level level, const juce::StringArray& fixes)
    {
        return std::make_unique<Banner>(level, utf8(sideman::strings::engine::unreachable), fixes);
    }

    static std::unique_ptr<juce::Component> slider(const char* name, ValueSlider::Range range, double value,
                                                   const char* unit, int decimals)
    {
        auto control = std::make_unique<ValueSlider>(
            name, range,
            [unit, decimals](double shown)
            {
                // A real minus sign, as the design writes "−60 dB".
                return juce::String(shown, decimals).replace("-", juce::String::fromUTF8("−")) + unit;
            });
        control->setValue(value, juce::dontSendNotification);
        return control;
    }

    static std::unique_ptr<juce::Component> songChip(const juce::String& value, std::string_view iconName, bool warning,
                                                     bool interactive)
    {
        auto songValue = std::make_unique<SongChip>();
        songValue->setValue(value, iconName);
        songValue->setWarning(warning);
        songValue->setInteractive(interactive);
        return songValue;
    }

    static std::unique_ptr<juce::Component> loadingChip(SongChip::Skeleton width)
    {
        auto songValue = std::make_unique<SongChip>();
        songValue->setLoading(width);
        return songValue;
    }

    static std::unique_ptr<juce::Component> tiles()
    {
        namespace icons = tokens::icons;
        const std::vector<InstrumentTiles::Instrument> instruments{
            {"Drums", "Drums", std::string(icons::drums)},
            {"Bass", "Bass", std::string(icons::bass)},
            {"Guitar", "Guitar", std::string(icons::guitar)},
            {"Keys", "Keys", std::string(icons::keys)},
            {"Strings", "Strings", std::string(icons::strings)},
            {"Synth", "Synth", std::string(icons::synth)},
            {"Brass", "Brass", std::string(icons::brass)},
            {"Winds", "Woodwinds", std::string(icons::woodwinds)},
            {"Perc", "Percussion", std::string(icons::percussion)},
            {"FX", "FX", std::string(icons::fx)}};
        auto row = std::make_unique<InstrumentTiles>(instruments);
        row->setSelected(1, juce::dontSendNotification);
        return row;
    }

    static std::unique_ptr<juce::Component> suggestion(const char* title, const char* description, bool loaded)
    {
        auto card = std::make_unique<SuggestionCard>();
        card->setSuggestion(title, description);
        card->setLoaded(loaded);
        return card;
    }

    static std::unique_ptr<juce::Component> loadingSuggestion() { return std::make_unique<SuggestionCard>(); }

    static std::unique_ptr<juce::Component> chip(const char* phrase, bool on, bool menuOpen)
    {
        auto descriptionChip = std::make_unique<DescriptionChip>(phrase);
        descriptionChip->setOn(on);
        descriptionChip->setMenuOpen(menuOpen);
        return descriptionChip;
    }

    static int widthOf(const juce::Component& item)
    {
        if (const auto* button = dynamic_cast<const SidemanButton*>(&item))
            return button->idealWidth();
        if (const auto* descriptionChip = dynamic_cast<const DescriptionChip*>(&item))
            return descriptionChip->idealWidth();
        if (const auto* control = dynamic_cast<const SegmentedControl*>(&item))
            return control->idealWidth();
        if (const auto* control = dynamic_cast<const Toggle*>(&item))
            return control->idealWidth();
        if (dynamic_cast<const ProgressRing*>(&item) != nullptr || dynamic_cast<const NotesChip*>(&item) != nullptr)
            return item.getWidth();
        if (dynamic_cast<const ValueSlider*>(&item) != nullptr)
            return 180;
        if (dynamic_cast<const SongChip*>(&item) != nullptr)
            return item.getWidth();
        if (dynamic_cast<const SuggestionCard*>(&item) != nullptr)
            return 220;
        return dynamic_cast<const BalanceDots&>(item).idealWidth();
    }

    static int itemHeight(const juce::Component& item)
    {
        if (dynamic_cast<const DescriptionChip*>(&item) != nullptr)
            return DescriptionChip::height;
        if (const auto* control = dynamic_cast<const SegmentedControl*>(&item))
            return control->idealHeight();
        if (dynamic_cast<const Toggle*>(&item) != nullptr)
            return tokens::layout::hitTarget;
        if (dynamic_cast<const ValueSlider*>(&item) != nullptr)
            return tokens::layout::hitTarget;
        if (dynamic_cast<const SongChip*>(&item) != nullptr)
            return SongChip::idealHeight();
        if (dynamic_cast<const SuggestionCard*>(&item) != nullptr)
            return SuggestionCard::idealHeight(false);
        if (const auto* row = dynamic_cast<const InstrumentTiles*>(&item))
            return row->idealHeight();
        if (dynamic_cast<const ProgressRing*>(&item) != nullptr || dynamic_cast<const NotesChip*>(&item) != nullptr)
            return item.getHeight();
        if (dynamic_cast<const CheckLine*>(&item) != nullptr)
            return CheckLine::lineHeight;
        if (const auto* notice = dynamic_cast<const Banner*>(&item))
            return notice->idealHeight(columnWidth - (2 * margin) - labelWidth);
        if (dynamic_cast<const PhaseList*>(&item) != nullptr)
            return PhaseList::idealHeight();
        if (const auto* button = dynamic_cast<const SidemanButton*>(&item))
            return button->idealHeight();
        return 24;
    }

    [[nodiscard]] int rowTop(std::size_t index) const
    {
        int top = margin + 32;
        for (std::size_t i = 0; i < index; ++i)
            top += rows[i].height;
        return top;
    }

    void addRow(const juce::String& label, std::vector<std::unique_ptr<juce::Component>> items, bool fill = false)
    {
        int height = rowHeight;
        for (auto& item : items)
        {
            addAndMakeVisible(*item);
            height = std::max(height, itemHeight(*item) + 8);
        }
        rows.push_back({label, std::move(items), fill, height});
    }

    SidemanLookAndFeel look;
    juce::String title;
    std::vector<Row> rows;
};

// Both themes side by side, with the Reduce motion & effects switch.
class Gallery final : public juce::Component
{
public:
    Gallery()
    {
        addAndMakeVisible(dark);
        addAndMakeVisible(light);
        reduce.setButtonText(utf8(sideman::strings::settings::reduceMotion));
        reduce.onClick = [this]
        {
            dark.setReduceMotion(reduce.getToggleState());
            light.setReduceMotion(reduce.getToggleState());
        };
        addAndMakeVisible(reduce);
        setSize((2 * columnWidth), std::max(dark.getHeight(), light.getHeight()) + 32);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        reduce.setBounds(area.removeFromTop(32).reduced(8, 4).removeFromLeft(240));
        dark.setBounds(area.removeFromLeft(columnWidth));
        light.setBounds(area);
    }

    [[nodiscard]] ThemeColumn& column(bool isDark) { return isDark ? dark : light; }

private:
    ThemeColumn dark{tokens::dark, "Dark"};
    ThemeColumn light{tokens::light, "Light"};
    juce::ToggleButton reduce;
};

bool render(Gallery& gallery, const juce::File& folder)
{
    if (!folder.createDirectory())
        return false;
    for (const bool isDark : {true, false})
    {
        auto& column = gallery.column(isDark);
        for (const int scale : {1, 2})
        {
            const juce::Image image(juce::Image::ARGB, column.getWidth() * scale, column.getHeight() * scale, true);
            juce::Graphics g(image);
            g.addTransform(juce::AffineTransform::scale(static_cast<float>(scale)));
            column.paintEntireComponent(g, false);
            const auto file = folder.getChildFile(juce::String("gallery-") + (isDark ? "dark" : "light")
                                                  + (scale == 2 ? "@2x" : "") + ".png");
            file.deleteFile();
            juce::FileOutputStream out(file);
            juce::PNGImageFormat png;
            if (!out.openedOk() || !png.writeImageToStream(image, out))
                return false;
        }
    }
    return true;
}

class GalleryApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Sideman UI kit gallery"; }

    const juce::String getApplicationVersion() override { return "1"; }

    void initialise(const juce::String& commandLine) override
    {
        const auto arguments = juce::StringArray::fromTokens(commandLine, true);
        const auto at = arguments.indexOf("--render");
        if (at >= 0 && arguments[at + 1].unquoted().isEmpty())
        {
            std::cerr << "usage: sideman-gallery [--render DIR]\n";
            setApplicationReturnValue(2);
            quit();
            return;
        }
        auto gallery = std::make_unique<Gallery>();
        auto* shown = gallery.get();
        window = std::make_unique<juce::DocumentWindow>(getApplicationName(), juce::Colours::black,
                                                        juce::DocumentWindow::allButtons);
        window->setUsingNativeTitleBar(true);
        window->setContentOwned(gallery.release(), true);
        window->setResizable(true, false);
        window->centreWithSize(window->getWidth(), window->getHeight());
        window->setVisible(true);
        if (at >= 0)
        {
            const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile(arguments[at + 1].unquoted());
            juce::Timer::callAfterDelay(settleMs,
                                        [this, shown, folder]
                                        {
                                            setApplicationReturnValue(render(*shown, folder) ? 0 : 1);
                                            quit();
                                        });
        }
    }

    void shutdown() override { window.reset(); }

    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<juce::DocumentWindow> window;
};
} // namespace

// JUCE's application entry point casts argv to const char** (Clang's -Wcast-qual); the cast is JUCE's own.
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE("-Wcast-qual")
START_JUCE_APPLICATION(GalleryApplication)
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
