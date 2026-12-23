#include "editor/Regions.h"

#include "common/Json.h"
#include "ui/Strings.h"
#include "ui/TooltipText.h"

#include <algorithm>

namespace sideman
{
namespace
{
juce::String utf8(const char* text)
{
    return juce::String::fromUTF8(text);
}

constexpr int gap = 8;
constexpr int maxCards = 4;
constexpr int checkDelayMs = 350; // the hint line updates within 350 ms of the last keystroke (plan §10.4)
constexpr int counterFrom = 300;  // the counter shows from 300 characters (plan §6.7)
constexpr int maxCharacters = 400;

std::vector<ui::InstrumentTiles::Instrument> tileList()
{
    std::vector<ui::InstrumentTiles::Instrument> list;
    list.reserve(strings::instruments.size());
    for (const auto& name : strings::instruments)
        list.push_back({utf8(name.tile), utf8(name.full), std::string(iconFor(name.track))});
    return list;
}

int tileIndex(const std::string& track)
{
    for (std::size_t i = 0; i < std::size(strings::instruments); ++i)
    {
        if (track == strings::instruments[i].track)
            return static_cast<int>(i);
    }
    return -1;
}

std::string signatureText(const TimeSignature& signature)
{
    return std::to_string(signature.numerator) + "/" + std::to_string(signature.denominator);
}
} // namespace

std::string_view iconFor(std::string_view track)
{
    namespace icons = ui::tokens::icons;
    if (track == "drums")
        return icons::drums;
    if (track == "bass")
        return icons::bass;
    if (track == "guitar")
        return icons::guitar;
    if (track == "keyboard")
        return icons::keys;
    if (track == "strings")
        return icons::strings;
    if (track == "synth")
        return icons::synth;
    if (track == "brass")
        return icons::brass;
    if (track == "woodwinds")
        return icons::woodwinds;
    if (track == "percussion")
        return icons::percussion;
    return icons::fx;
}

DescribeRegion::DescribeRegion(Session& songSession, SidemanCore& sidemanCore)
    : session(songSession)
    , core(sidemanCore)
    , tiles(std::make_unique<ui::InstrumentTiles>(tileList()))
{
    tiles->setSelected(tileIndex(session.instrument()), juce::dontSendNotification);
    tiles->onSelect(
        [this](int index)
        {
            session.setInstrument(strings::instruments[static_cast<std::size_t>(index)].track);
            requestGuide();
            requestCheck();
        });
    addAndMakeVisible(*tiles);
    for (int i = 0; i < maxCards; ++i)
    {
        auto& card = *cards.emplace_back(std::make_unique<ui::SuggestionCard>());
        card.setTooltip(utf8(strings::describe::suggestionBody) + "\n" + utf8(strings::describe::suggestionTip));
        card.onLoad(
            [this, i]
            {
                if (static_cast<std::size_t>(i) < cardCaptions.size())
                {
                    editor.setText(juce::String(cardCaptions[static_cast<std::size_t>(i)]), true);
                    for (int c = 0; c < maxCards; ++c)
                        cards[static_cast<std::size_t>(c)]->setLoaded(c == i);
                }
            });
        addAndMakeVisible(card);
    }
    editor.setMultiLine(true, true);
    editor.setTooltip(ui::tooltipText(strings::tips::editor));
    editor.setReturnKeyStartsNewLine(false);
    editor.setInputRestrictions(maxCharacters);
    editor.setText(juce::String(session.description()), false);
    editor.onTextChange = [this]
    {
        editing = true;
        session.setDescription(editor.getText().toStdString());
        editing = false;
        dismissed.clear();
        startTimer(checkDelayMs);
        repaint();
    };
    addAndMakeVisible(editor);
    addAndMakeVisible(dots);
    addAndMakeVisible(checkLine);
    checkLine.onFix([this](int hint, int fix) { applyFix(hint, fix); });
    checkLine.onDismiss([this](int hint) { dismiss(hint); });
    session.changes().addChangeListener(this);
    core.statusBroadcaster().addChangeListener(this);
    requestSuggestions();
    requestGuide();
    requestCheck();
}

DescribeRegion::~DescribeRegion()
{
    stopTimer();
    session.changes().removeChangeListener(this);
    core.statusBroadcaster().removeChangeListener(this);
}

void DescribeRegion::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &core.statusBroadcaster())
    {
        // The engine became ready: what could not be asked before is asked now.
        if (core.engineStatus().state == SidemanCore::EngineState::ready)
        {
            requestSuggestions();
            requestGuide();
            requestCheck();
        }
        return;
    }
    if (!editing && editor.getText().toStdString() != session.description())
        editor.setText(juce::String(session.description()), false);
    tiles->setSelected(tileIndex(session.instrument()), juce::dontSendNotification);
    requestSuggestions();
}

void DescribeRegion::timerCallback()
{
    stopTimer();
    requestCheck();
}

void DescribeRegion::requestSuggestions()
{
    const auto& song = session.song();
    const auto key = session.instrument() + "|" + song.analysisId + "|" + std::to_string(song.bpm);
    if (key == suggestedFor)
        return;
    const json::Writer writer;
    auto body = writer.root();
    body.set("instrument", session.instrument())
        .set("host_bpm", song.bpm)
        .set("time_signature", signatureText(song.signature))
        .set("count", maxCards);
    if (!song.analysisId.empty())
        body.set("analysis_id", song.analysisId);
    core.post("/v1/prompts/suggest", writer.toString(),
              [safe = juce::Component::SafePointer<DescribeRegion>(this), key](Result<std::string> response)
              {
                  auto* self = safe.getComponent();
                  if (self == nullptr || !response.ok())
                      return;
                  auto document = json::Document::parse(response.value());
                  if (!document.ok())
                      return;
                  const auto list = document.value().root();
                  self->cardCaptions.clear();
                  for (int i = 0; i < maxCards; ++i)
                  {
                      auto& card = *self->cards[static_cast<std::size_t>(i)];
                      if (static_cast<std::size_t>(i) < list.size())
                      {
                          const auto entry = list.at(static_cast<std::size_t>(i));
                          const auto caption = entry["caption"].asString().value_or("");
                          self->cardCaptions.push_back(caption);
                          card.setSuggestion(juce::String(entry["title"].asString().value_or("")),
                                             juce::String(caption));
                          card.setLoaded(caption == self->session.description());
                          card.setVisible(true);
                      }
                      else
                      {
                          card.setVisible(false);
                      }
                  }
                  self->suggestedFor = key;
              });
}

void DescribeRegion::requestGuide()
{
    core.get("/v1/prompts/guide?instrument=" + session.instrument(),
             [safe = juce::Component::SafePointer<DescribeRegion>(this)](Result<std::string> response)
             {
                 auto* self = safe.getComponent();
                 if (self == nullptr || !response.ok())
                     return;
                 if (auto document = json::Document::parse(response.value()); document.ok())
                 {
                     const auto ghost = document.value().root()["ghost_text"].asString().value_or("");
                     const auto& look = ui::lookOf(*self, &self->fallbackLook.get());
                     self->editor.setTextToShowWhenEmpty(juce::String(ghost), look.palette().textSecondary);
                     self->editor.repaint();
                 }
             });
}

void DescribeRegion::requestCheck()
{
    const auto text = session.description();
    if (juce::String(text).trim().isEmpty())
    {
        hints.clear();
        checkLine.setHints({});
        dots.setCoverage({false, false, false, false});
        return;
    }
    const auto& song = session.song();
    const json::Writer writer;
    writer.root()
        .set("instrument", session.instrument())
        .set("caption", text)
        .set("host_bpm", song.bpm)
        .set("time_signature", signatureText(song.signature));
    core.post("/v1/prompts/check", writer.toString(),
              [safe = juce::Component::SafePointer<DescribeRegion>(this), text](Result<std::string> response)
              {
                  // Only the answer for the description as it still stands is shown.
                  auto* self = safe.getComponent();
                  if (self != nullptr && response.ok() && text == self->session.description())
                      self->showCheck(response.value());
              });
}

void DescribeRegion::showCheck(const std::string& json)
{
    auto document = json::Document::parse(json);
    if (!document.ok())
        return;
    const auto root = document.value().root();
    const auto coverage = root["coverage"];
    dots.setCoverage({coverage["sound"].asBool().value_or(false), coverage["playing"].asBool().value_or(false),
                      coverage["feel"].asBool().value_or(false), coverage["style"].asBool().value_or(false)});
    hints.clear();
    std::vector<ui::CheckHint> shown;
    const auto list = root["hints"];
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto entry = list.at(i);
        Hint hint;
        hint.id = entry["id"].asString().value_or("");
        if (std::ranges::find(dismissed, hint.id) != dismissed.end())
            continue;
        hint.warning = entry["severity"].asString() == "warning";
        hint.message = entry["message"].asString().value_or("");
        hint.spanStart = static_cast<int>(entry["span"].at(0).asInt64().value_or(0));
        hint.spanEnd = static_cast<int>(entry["span"].at(1).asInt64().value_or(0));
        juce::StringArray labels;
        const auto fixes = entry["fixes"];
        for (std::size_t f = 0; f < fixes.size(); ++f)
        {
            const auto fix = fixes.at(f);
            const auto kind = fix["kind"].asString().value_or("");
            if (kind == "add")
                continue; // the dimension menus arrive with P7.4's chip menus
            Hint::Fix made{.kind = kind,
                           .label = fix["text"].asString().value_or(""),
                           .replacement = fix["replacement"].asString().value_or(""),
                           .instrument = fix["instrument"].asString().value_or(""),
                           .spanStart = static_cast<int>(fix["span"].at(0).asInt64().value_or(hint.spanStart)),
                           .spanEnd = static_cast<int>(fix["span"].at(1).asInt64().value_or(hint.spanEnd))};
            labels.add(juce::String(made.label));
            hint.fixes.push_back(std::move(made));
        }
        shown.push_back({.id = juce::String(hint.id),
                         .warning = hint.warning,
                         .message = juce::String(hint.message),
                         .fixLabels = labels});
        hints.push_back(std::move(hint));
    }
    checkLine.setHints(std::move(shown));
}

void DescribeRegion::applyFix(int hintIndex, int fixIndex)
{
    if (hintIndex < 0 || static_cast<std::size_t>(hintIndex) >= hints.size())
        return;
    const auto& hint = hints[static_cast<std::size_t>(hintIndex)];
    if (fixIndex < 0 || static_cast<std::size_t>(fixIndex) >= hint.fixes.size())
        return;
    const auto& fix = hint.fixes[static_cast<std::size_t>(fixIndex)];
    if (fix.kind == "switch_instrument")
    {
        session.setInstrument(fix.instrument);
        requestGuide();
        requestCheck();
        return;
    }
    // Spans count characters (code points), as juce::String does.
    auto text = juce::String(session.description());
    const auto start = std::clamp(fix.spanStart, 0, text.length());
    const auto end = std::clamp(fix.spanEnd, start, text.length());
    const auto with = fix.kind == "replace" ? juce::String(fix.replacement) : juce::String();
    text = text.substring(0, start) + with + text.substring(end);
    // Tidy what a removal leaves: doubled commas and spaces, a leading or trailing comma.
    while (text.contains(", ,") || text.contains(",,") || text.contains("  "))
        text = text.replace(", ,", ",").replace(",,", ",").replace("  ", " ");
    text = text.trim();
    while (text.startsWithChar(','))
        text = text.substring(1).trim();
    while (text.endsWithChar(','))
        text = text.dropLastCharacters(1).trim();
    editor.setText(text, true);
}

void DescribeRegion::dismiss(int hintIndex)
{
    if (hintIndex >= 0 && static_cast<std::size_t>(hintIndex) < hints.size())
        dismissed.push_back(hints[static_cast<std::size_t>(hintIndex)].id);
    requestCheck();
}

void DescribeRegion::paint(juce::Graphics& g)
{
    const auto& look = ui::lookOf(*this, &fallbackLook.get());
    const auto& palette = look.palette();
    editor.setColour(juce::TextEditor::backgroundColourId, palette.surface2);
    editor.setColour(juce::TextEditor::textColourId, palette.textPrimary);
    editor.setColour(juce::TextEditor::outlineColourId, palette.hairline);
    editor.setColour(juce::TextEditor::focusedOutlineColourId, palette.accent);
    editor.setColour(juce::CaretComponent::caretColourId, palette.accent);
    const juce::Font body(look.typography().font(ui::tokens::type::body));
    if (editor.getFont() != body)
    {
        editor.setFont(body);
        editor.applyFontToAllText(body);
    }
    const auto length = editor.getText().length();
    if (length >= counterFrom)
    {
        g.setColour(palette.textSecondary);
        g.setFont(juce::Font(look.typography().font(ui::tokens::type::caption)));
        g.drawText(utf8(strings::editor::counter).replace("{count}", juce::String(length)),
                   editor.getBounds().withTop(editor.getBottom() - 18).reduced(6, 0),
                   juce::Justification::centredRight);
    }
}

void DescribeRegion::layoutCards()
{
    auto row = juce::Rectangle<int>(0, tiles->getBottom() + gap, getWidth(), ui::SuggestionCard::idealHeight(false));
    const auto visible =
        static_cast<int>(std::ranges::count_if(cards, [](const auto& card) { return card->isVisible(); }));
    const int count = std::max(visible, 1);
    const int width = (row.getWidth() - ((count - 1) * gap)) / count;
    for (auto& card : cards)
    {
        if (!card->isVisible())
            continue;
        card->setBounds(row.removeFromLeft(width));
        row.removeFromLeft(gap);
    }
}

void DescribeRegion::resized()
{
    auto area = getLocalBounds();
    tiles->setBounds(area.removeFromTop(tiles->idealHeight()));
    area.removeFromTop(gap + ui::SuggestionCard::idealHeight(false) + gap);
    layoutCards();
    auto bottom = area.removeFromBottom(ui::CheckLine::lineHeight);
    checkLine.setBounds(bottom);
    auto strip = area.removeFromBottom(24);
    dots.setBounds(strip.removeFromLeft(dots.idealWidth()));
    area.removeFromBottom(4);
    editor.setBounds(area);
}
} // namespace sideman
