#include "editor/Regions.h"

#include "common/Json.h"
#include "ui/Strings.h"
#include "ui/Theme.h"
#include "ui/TooltipText.h"

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

juce::String utf8(const std::string& text)
{
    return juce::String::fromUTF8(text.c_str(), static_cast<int>(text.size()));
}

constexpr int headerHeight = 52;
constexpr int padding = 16;
constexpr int paragraphGap = 8;
constexpr int sectionGap = 16;
constexpr int bulletIndent = 14;
constexpr int switcherGap = 4;

// A text that wraps to `width`: its height in the given style.
int wrappedHeight(const juce::String& text, const juce::Font& font, int width)
{
    juce::AttributedString attributed(text);
    attributed.setFont(font);
    attributed.setWordWrap(juce::AttributedString::byWord);
    juce::TextLayout layout;
    layout.createLayout(attributed, static_cast<float>(width));
    return static_cast<int>(std::ceil(layout.getHeight()));
}

void drawWrapped(juce::Graphics& g, const juce::String& text, const juce::Font& font, juce::Colour colour,
                 juce::Rectangle<int> area)
{
    juce::AttributedString attributed(text);
    attributed.setFont(font);
    attributed.setColour(colour);
    attributed.setWordWrap(juce::AttributedString::byWord);
    attributed.draw(g, area.toFloat());
}

// An instrument in the guide's switcher: its icon on a small tile, filled with the accent colour when selected.
class SwitcherTile final : public juce::Button
{
public:
    static constexpr int size = 26;

    SwitcherTile(const juce::String& name, std::string_view iconName)
        : juce::Button(name)
        , icon(iconName)
    {
        setTitle(name);
        setTooltip(name);
        setWantsKeyboardFocus(true);
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        const auto area = getLocalBounds().toFloat().reduced(0.5f);
        const bool selected = getToggleState();
        auto fill = selected ? palette.accentFill : palette.surface2;
        if (!selected && (highlighted || down))
            fill = fill.brighter(0.08f);
        g.setColour(fill);
        g.fillRoundedRectangle(area, ui::tokens::radius::small / 1.5f);
        if (!selected)
        {
            g.setColour(palette.hairline);
            g.drawRoundedRectangle(area, ui::tokens::radius::small / 1.5f, 1.0f);
        }
        if (hasKeyboardFocus(false))
        {
            g.setColour(palette.accent);
            g.drawRoundedRectangle(area, ui::tokens::radius::small / 1.5f, 2.0f);
        }
        if (auto drawable = ui::icon(icon, selected ? palette.onAccent : palette.textPrimary))
            drawable->drawWithin(g, area.withSizeKeepingCentre(16.0f, 16.0f), juce::RectanglePlacement::centred, 1.0f);
    }

private:
    std::string icon;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

// A specific example: its text in the accent colour, wrapped; a click loads it into the description.
class ExampleButton final : public juce::Button
{
public:
    explicit ExampleButton(const juce::String& example)
        : juce::Button(example)
    {
        setTitle(utf8(strings::guide::exampleTitle));
        setTooltip(utf8(strings::guide::exampleTitle) + "\n" + utf8(strings::guide::exampleBody));
        setWantsKeyboardFocus(true);
    }

    [[nodiscard]] int heightFor(int width) const { return wrappedHeight(getButtonText(), font(), width) + 4; }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        if (highlighted || down || hasKeyboardFocus(false))
        {
            g.setColour(palette.surface2);
            g.fillRoundedRectangle(getLocalBounds().toFloat(), ui::tokens::radius::small / 2.0f);
        }
        drawWrapped(g, getButtonText(), font(), down ? palette.accentPressed : palette.accentText,
                    getLocalBounds().withTrimmedTop(2));
    }

private:
    [[nodiscard]] juce::Font font() const
    {
        return {ui::lookOf(*this, &fallbackLook.get()).typography().font(ui::tokens::type::body)};
    }

    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};
} // namespace

// The guide's content: the instrument's name, the switcher, the four dimensions, what works well and what to avoid,
// the examples and the footer.
class GuidePanel::Body final : public juce::Component
{
public:
    explicit Body(Session& songSession)
        : session(songSession)
    {
        for (const auto& instrument : strings::instruments)
        {
            auto& button = *switcher.emplace_back(
                std::make_unique<SwitcherTile>(utf8(instrument.full), iconFor(instrument.track)));
            button.onClick = [this, track = std::string(instrument.track)]
            {
                session.setInstrument(track);
            };
            addAndMakeVisible(button);
        }
    }

    void onUseExample(std::function<void(const juce::String&)> handler) { useExample = std::move(handler); }

    void show(const json::Value& root)
    {
        label = utf8(root["label"].asString().value_or(""));
        lines.clear();
        constexpr std::array<const char*, 4> templates{strings::guide::soundLine, strings::guide::playingLine,
                                                       strings::guide::feelLine, strings::guide::styleLine};
        const auto dimensions = root["dimensions"];
        for (std::size_t d = 0; d < dimensions.size() && d < templates.size(); ++d)
        {
            juce::StringArray examples;
            const auto list = dimensions.at(d)["examples"];
            for (std::size_t e = 0; e < list.size(); ++e)
                examples.add(utf8("“") + utf8(list.at(e).asString().value_or("")) + utf8("”"));
            lines.add(utf8(templates.at(d)).replace("{examples}", examples.joinIntoString(", ")));
        }
        const auto strings = [](const json::Value& list)
        {
            juce::StringArray result;
            for (std::size_t i = 0; i < list.size(); ++i)
                result.add(utf8(list.at(i).asString().value_or("")));
            return result;
        };
        works = strings(root["works_well"]);
        avoid = strings(root["avoid"]);
        vague.clear();
        specific.clear();
        const auto pairs = root["examples"];
        for (std::size_t i = 0; i < pairs.size(); ++i)
        {
            vague.add(utf8(pairs.at(i)["vague"].asString().value_or("")));
            const auto text = utf8(pairs.at(i)["specific"].asString().value_or(""));
            auto& button = *specific.emplace_back(std::make_unique<ExampleButton>(text));
            button.onClick = [this, text]
            {
                if (useExample)
                    useExample(text);
            };
            addAndMakeVisible(button);
        }
        updateSwitcher();
    }

    void updateSwitcher()
    {
        for (std::size_t i = 0; i < switcher.size(); ++i)
            switcher[i]->setToggleState(session.instrument() == strings::instruments.at(i).track,
                                        juce::dontSendNotification);
    }

    // Places the content for `available` width and returns its height.
    int layout(int available)
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const juce::Font text(look.typography().font(ui::tokens::type::body));
        const juce::Font section(look.typography().font(ui::tokens::type::sectionHeading));
        blocks.clear();
        int y = 0;
        const auto add = [&](const juce::String& words, const juce::Font& font, Role role, int indent, int after)
        {
            const int height = wrappedHeight(words, font, available - indent);
            blocks.push_back(
                {.area = {indent, y, available - indent, height}, .text = words, .font = font, .role = role});
            y += height + after;
        };
        const auto bullet = [&](Role role, int lineHeight)
        {
            blocks.push_back({.area = {0, y, bulletIndent, lineHeight}, .text = {}, .font = text, .role = role});
        };
        add(label, text, Role::secondary, 0, paragraphGap);
        int x = 0;
        for (auto& tile : switcher)
        {
            tile->setBounds(x, y, SwitcherTile::size, SwitcherTile::size);
            x += SwitcherTile::size + switcherGap;
        }
        y += SwitcherTile::size + sectionGap;
        const int lineHeight = static_cast<int>(std::ceil(text.getHeight()));
        add(utf8(strings::guide::intro), text, Role::primary, 0, paragraphGap);
        for (const auto& line : lines)
        {
            bullet(Role::dot, lineHeight);
            add(line, text, Role::primary, bulletIndent + 2, paragraphGap);
        }
        y += sectionGap - paragraphGap;
        const auto list = [&](const char* title, const juce::StringArray& items)
        {
            add(utf8(title).toUpperCase(), section, Role::secondary, 0, paragraphGap + 2);
            for (const auto& item : items)
            {
                bullet(Role::bullet, lineHeight);
                add(item, text, Role::primary, bulletIndent, paragraphGap);
            }
            y += sectionGap - paragraphGap;
        };
        list(strings::guide::worksWell, works);
        list(strings::guide::avoid, avoid);
        add(utf8(strings::guide::examples).toUpperCase(), section, Role::secondary, 0, paragraphGap + 2);
        for (std::size_t i = 0; i < specific.size(); ++i)
        {
            add(vague[static_cast<int>(i)] + " " + juce::String::charToString(0x2192), text, Role::struck, 0, 2);
            const int height = specific[i]->heightFor(available);
            specific[i]->setBounds(0, y, available, height);
            y += height + paragraphGap;
        }
        y += sectionGap - paragraphGap;
        add(utf8(strings::guide::footer), text, Role::secondary, 0, padding);
        repaint();
        return y;
    }

    void paint(juce::Graphics& g) override
    {
        const auto& look = ui::lookOf(*this, &fallbackLook.get());
        const auto& palette = look.palette();
        for (const auto& block : blocks)
        {
            if (block.role == Role::dot || block.role == Role::bullet)
            {
                // A dimension's accent dot, or a list's bullet, centred on the first line.
                const float diameter = block.role == Role::dot ? 6.0f : 4.0f;
                g.setColour(block.role == Role::dot ? palette.accent : palette.textPrimary);
                g.fillEllipse(juce::Rectangle<float>(diameter, diameter)
                                  .withCentre({static_cast<float>(block.area.getX()) + 4.0f,
                                               static_cast<float>(block.area.getCentreY())}));
                continue;
            }
            const auto colour = block.role == Role::primary ? palette.textPrimary : palette.textSecondary;
            drawWrapped(g, block.text, block.font, colour, block.area);
            if (block.role == Role::struck)
            {
                // The vague text struck through, up to its arrow.
                const auto vagueText = block.text.upToLastOccurrenceOf(" ", false, false);
                const float struck = juce::GlyphArrangement::getStringWidth(block.font, vagueText);
                const float middle = static_cast<float>(block.area.getY()) + (block.font.getHeight() / 2.0f) + 1.0f;
                g.setColour(palette.textSecondary);
                g.fillRect(static_cast<float>(block.area.getX()), middle, struck, 1.0f);
            }
        }
    }

private:
    enum class Role
    {
        primary,
        secondary,
        struck,
        dot,    // a dimension's accent dot
        bullet, // a list item's bullet
    };

    struct Block
    {
        juce::Rectangle<int> area;
        juce::String text;
        juce::Font font;
        Role role = Role::primary;
    };

    Session& session;
    std::vector<std::unique_ptr<SwitcherTile>> switcher;
    std::vector<std::unique_ptr<ExampleButton>> specific;
    juce::String label;
    juce::StringArray lines;
    juce::StringArray works;
    juce::StringArray avoid;
    juce::StringArray vague;
    std::vector<Block> blocks;
    std::function<void(const juce::String&)> useExample;
    juce::SharedResourcePointer<ui::SidemanLookAndFeel> fallbackLook;
};

GuidePanel::GuidePanel(Session& songSession, SidemanCore& sidemanCore)
    : session(songSession)
    , core(sidemanCore)
    , body(std::make_unique<Body>(songSession))
    , close(ui::SidemanButton::Kind::icon, utf8(strings::common::close), ui::tokens::icons::close)
{
    setTitle(utf8(strings::guide::title));
    close.setTooltip(utf8(strings::common::close));
    viewport.setViewedComponent(body.get(), false);
    viewport.setScrollBarsShown(true, false);
    viewport.setWantsKeyboardFocus(false); // the panel's controls take the focus, not its scrolling area
    close.onClick = [this]
    {
        requestClose();
    };
    addAndMakeVisible(viewport);
    addAndMakeVisible(close);
    session.changes().addChangeListener(this);
}

GuidePanel::~GuidePanel()
{
    session.changes().removeChangeListener(this);
}

void GuidePanel::onUseExample(std::function<void(const juce::String&)> handler)
{
    body->onUseExample(std::move(handler));
}

void GuidePanel::refresh()
{
    const auto instrument = session.instrument();
    if (instrument.empty() || instrument == shownFor)
        return; // without an instrument the switcher chooses one
    shownFor = instrument;
    core.get("/v1/prompts/guide?instrument=" + instrument,
             [safe = juce::Component::SafePointer<GuidePanel>(this), instrument](Result<std::string> response)
             {
                 auto* self = safe.getComponent();
                 if (self == nullptr || instrument != self->shownFor)
                     return;
                 if (!response.ok())
                 {
                     self->shownFor.clear(); // asked again when the panel opens next
                     return;
                 }
                 const auto document = json::Document::parse(response.value());
                 if (!document.ok())
                 {
                     self->shownFor.clear();
                     return;
                 }
                 self->body->show(document.value().root());
                 self->resized();
             });
}

void GuidePanel::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    // The switcher or the Describe tiles chose another instrument.
    body->updateSwitcher();
    if (isVisible())
        refresh();
}

void GuidePanel::focusClose()
{
    if (close.isShowing())
        close.grabKeyboardFocus();
}

void GuidePanel::requestClose()
{
    if (closed)
        closed();
}

void GuidePanel::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    g.setColour(palette.surface1.withAlpha(1.0f));
    g.fillRect(getLocalBounds());
    g.setColour(palette.hairline);
    g.fillRect(getLocalBounds().withWidth(1));
    g.setColour(palette.textPrimary);
    g.setFont(juce::Font(look.typography().font(ui::tokens::type::heading)));
    g.drawText(utf8(strings::guide::title), getLocalBounds().removeFromTop(headerHeight).reduced(padding, 0),
               juce::Justification::centredLeft);
}

void GuidePanel::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(headerHeight);
    close.setBounds(header.removeFromRight(close.idealWidth() + padding)
                        .withSizeKeepingCentre(close.idealWidth(), close.idealHeight()));
    viewport.setBounds(area.reduced(padding, 0));
    const int contentWidth = viewport.getWidth() - viewport.getScrollBarThickness();
    body->setSize(contentWidth, body->layout(contentWidth));
}

bool GuidePanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        requestClose();
        return true;
    }
    return false;
}
} // namespace sideman
