#include "editor/Regions.h"

#include "ui/Format.h"
#include "ui/Strings.h"
#include "ui/TooltipText.h"

#include <cmath>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int cardWidth = 560;
constexpr int cardPadding = 24;
constexpr int lineGap = 6;
constexpr int sectionGap = 14;
constexpr int buttonGap = 8;
constexpr double bytesPerGibibyte = 1024.0 * 1024.0 * 1024.0;

juce::String qualityName(const std::string& quality)
{
    if (quality == "draft")
        return utf8(strings::editor::draft);
    if (quality == "best")
        return utf8(strings::editor::best);
    return utf8(strings::editor::good);
}

// Memory as the computer's own spec states it ("16 GB").
juce::String memoryText(std::int64_t bytes)
{
    return juce::String(std::lround(static_cast<double>(bytes) / bytesPerGibibyte)) + " GB";
}

float textHeight(const juce::String& text, const juce::Font& font, float width)
{
    juce::AttributedString attributed;
    attributed.setWordWrap(juce::AttributedString::byWord);
    attributed.append(text, font);
    juce::TextLayout layout;
    layout.createLayout(attributed, std::max(1.0f, width));
    return std::ceil(layout.getHeight());
}
} // namespace

WelcomeCard::WelcomeCard(ModelSetup& modelSetup)
    : setup(modelSetup)
    , download(ui::SidemanButton::Kind::primary, {}, ui::tokens::icons::download)
    , notNow(ui::SidemanButton::Kind::secondary, utf8(strings::welcome::notNow))
    , included(ui::SidemanButton::Kind::text, utf8(strings::welcome::included))
    , openFolder(ui::SidemanButton::Kind::text, utf8(strings::common::openFolder))
{
    download.onClick = [this]
    {
        setup.download();
    };
    notNow.onClick = [this]
    {
        setup.postpone();
    };
    included.onClick = [this]
    {
        showDetails = !showDetails;
        included.setTrailingFlipped(showDetails);
        resized();
        repaint();
    };
    openFolder.onClick = [this]
    {
        if (setup.report())
            juce::File(juce::String(setup.report()->folder)).startAsProcess();
    };
    for (auto* button : {&download, &notNow, &included})
        addAndMakeVisible(button);
    addChildComponent(openFolder);
    notNow.setTooltip(ui::tooltipText(strings::tips::welcomeNotNow));
    download.setTooltip(ui::tooltipText(strings::tips::welcomeDownload));
    openFolder.setTooltip(utf8(strings::common::openFolder) + "\n" + utf8(strings::settings::showFolderBody));
    included.setTooltip(ui::tooltipText(strings::tips::welcomeIncluded));
    included.setQuiet(true);
    included.setTrailingIcon(ui::tokens::icons::chevronDown);
    setup.changes().addChangeListener(this);
    update();
}

WelcomeCard::~WelcomeCard()
{
    setup.changes().removeChangeListener(this);
}

void WelcomeCard::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    update();
}

void WelcomeCard::update()
{
    setVisible(setup.state() == ModelSetup::State::missing && setup.report().has_value());
    if (!setup.report())
        return;
    const auto& report = *setup.report();
    enoughSpace = report.freeBytes >= report.missingBytes();
    download.setButtonText(utf8(strings::welcome::download).replace("{size}", ui::sizeText(report.missingBytes())));
    download.setEnabled(enoughSpace);
    download.setTooltip(enoughSpace ? ui::tooltipText(strings::tips::welcomeDownload)
                                    : utf8(strings::welcome::notEnoughSpace)
                                          .replace("{free}", ui::sizeText(report.freeBytes))
                                          .replace("{needed}", ui::sizeText(report.missingBytes())));
    openFolder.setVisible(!enoughSpace);
    resized();
    repaint();
}

std::vector<WelcomeCard::Line> WelcomeCard::lines() const
{
    std::vector<Line> result;
    if (!setup.report())
        return result;
    const auto& report = *setup.report();
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    const juce::Font heading(look.typography().font(ui::tokens::type::heading));
    const juce::Font body(look.typography().font(ui::tokens::type::body));
    const juce::Font caption(look.typography().font(ui::tokens::type::caption));
    namespace copy = strings::welcome;
    const auto device = report.onGraphicsCard
                            ? utf8(copy::graphicsCard).replace("{name}", juce::String(report.deviceName))
                            : utf8(copy::processor);
    result.push_back({utf8(copy::title), heading, palette.textPrimary, 0});
    result.push_back({utf8(copy::body), body, palette.textPrimary, lineGap});
    result.push_back({utf8(copy::downloadNeeded), body, palette.textPrimary, sectionGap});
    result.push_back(
        {utf8(copy::tier).replace("{device}", device).replace("{quality}", qualityName(report.defaultQuality)), caption,
         palette.textSecondary, lineGap});
    result.push_back({utf8(copy::sizeAndFolder)
                          .replace("{size}", ui::sizeText(report.missingBytes()))
                          .replace("{path}", juce::String(report.folder)),
                      caption, palette.textSecondary, lineGap});
    if (enoughSpace)
    {
        result.push_back({utf8(copy::freeSpace).replace("{free}", ui::sizeText(report.freeBytes)), caption,
                          palette.textSecondary, lineGap});
    }
    else
    {
        result.push_back({utf8(copy::notEnoughSpace)
                              .replace("{free}", ui::sizeText(report.freeBytes))
                              .replace("{needed}", ui::sizeText(report.missingBytes())),
                          caption, palette.warning, lineGap});
    }
    if (report.lowMemory)
    {
        result.push_back({utf8(copy::lowMemory).replace("{memory}", memoryText(report.memoryBytes)), caption,
                          palette.warning, lineGap});
    }
    return result;
}

std::vector<WelcomeCard::Line> WelcomeCard::detailLines(const ModelSetup::Report& report,
                                                        const ui::SidemanLookAndFeel& look)
{
    std::vector<Line> result;
    result.reserve(report.needed.size() + 1);
    const juce::Font caption(look.typography().font(ui::tokens::type::caption));
    for (const auto& component : report.needed)
    {
        result.push_back({utf8(strings::welcome::componentRow)
                              .replace("{component}", juce::String(component.name))
                              .replace("{size}", ui::sizeText(component.sizeBytes)),
                          caption, look.palette().textSecondary, 2});
    }
    if (report.sketch)
    {
        result.push_back({utf8(strings::welcome::sketchLater).replace("{size}", ui::sizeText(report.sketch->sizeBytes)),
                          caption, look.palette().textSecondary, lineGap});
    }
    return result;
}

juce::Rectangle<int> WelcomeCard::cardBounds() const
{
    const int width = std::min(cardWidth, getWidth() - (2 * cardPadding));
    const int height =
        std::min(getHeight() - cardPadding, contentHeight(width - (2 * cardPadding)) + (2 * cardPadding));
    return getLocalBounds().withSizeKeepingCentre(width, height);
}

int WelcomeCard::contentHeight(int width) const
{
    float height = 0.0f;
    for (const auto& line : lines())
        height += static_cast<float>(line.gapBefore) + textHeight(line.text, line.font, static_cast<float>(width));
    height += static_cast<float>(sectionGap + included.idealHeight());
    if (showDetails && setup.report())
    {
        for (const auto& line : detailLines(*setup.report(), ui::lookOf(*this, &fallbackLook.get())))
            height += static_cast<float>(line.gapBefore) + textHeight(line.text, line.font, static_cast<float>(width));
    }
    const juce::Font caption(ui::lookOf(*this, &fallbackLook.get()).typography().font(ui::tokens::type::caption));
    height += static_cast<float>(sectionGap) + textHeight(utf8(strings::welcome::keepWorking), caption, 1000.0f);
    height += static_cast<float>(sectionGap + download.idealHeight());
    return static_cast<int>(std::ceil(height));
}

void WelcomeCard::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    // Describe dimmed beneath, the card on a glass surface.
    g.setColour(palette.scrim);
    g.fillRect(getLocalBounds());
    const auto card = cardBounds().toFloat();
    g.setColour(palette.surface1.withAlpha(1.0f)); // opaque: the copy stays legible over the dimmed regions
    g.fillRoundedRectangle(card, ui::tokens::radius::large);
    g.setColour(palette.glassHighlight);
    g.drawRoundedRectangle(card.reduced(0.5f), ui::tokens::radius::large, 1.0f);

    auto area = textArea.toFloat();
    const auto draw = [&g, &area](const Line& line)
    {
        area.removeFromTop(static_cast<float>(line.gapBefore));
        juce::AttributedString attributed;
        attributed.setWordWrap(juce::AttributedString::byWord);
        attributed.append(line.text, line.font, line.colour);
        juce::TextLayout layout;
        layout.createLayout(attributed, area.getWidth());
        layout.draw(g, area.removeFromTop(std::ceil(layout.getHeight())));
    };
    for (const auto& line : lines())
        draw(line);
    area.removeFromTop(static_cast<float>(sectionGap + included.idealHeight()));
    if (showDetails && setup.report())
    {
        for (const auto& line : detailLines(*setup.report(), look))
            draw(line);
    }
    draw({.text = utf8(strings::welcome::keepWorking),
          .font = juce::Font(look.typography().font(ui::tokens::type::caption)),
          .colour = palette.textSecondary,
          .gapBefore = sectionGap});
}

void WelcomeCard::resized()
{
    auto card = cardBounds().reduced(cardPadding);
    textArea = card;
    // The buttons along the bottom: Open folder on the left (not enough space), Not now and Download on the right.
    auto buttons = card.removeFromBottom(download.idealHeight());
    download.setBounds(buttons.removeFromRight(download.idealWidth()));
    buttons.removeFromRight(buttonGap);
    notNow.setBounds(buttons.removeFromRight(notNow.idealWidth()));
    openFolder.setBounds(buttons.removeFromLeft(openFolder.idealWidth()));
    // "What's included" sits after the summary lines.
    auto top = static_cast<float>(textArea.getY());
    for (const auto& line : lines())
        top +=
            static_cast<float>(line.gapBefore) + textHeight(line.text, line.font, static_cast<float>(card.getWidth()));
    included.setBounds(textArea.getX(), static_cast<int>(top) + sectionGap, included.idealWidth(),
                       included.idealHeight());
}
} // namespace sideman
