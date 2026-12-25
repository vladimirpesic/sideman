#include "StartingPoints.h"

#include "common/Json.h"

#include <SidemanAssets.h>

#include <optional>

namespace sideman
{
namespace
{
// The content library's templates, parsed once.
const std::optional<json::Document>& templates()
{
    static const std::optional<json::Document> parsed = []() -> std::optional<json::Document>
    {
        int size = 0;
        const auto* data = SidemanAssets::getNamedResource("templates_json", size);
        if (data == nullptr)
            return std::nullopt;
        auto document = json::Document::parse(std::string_view(data, static_cast<std::size_t>(size)));
        if (!document.ok())
            return std::nullopt;
        return std::move(document).value();
    }();
    return parsed;
}

std::vector<std::string> stringsOf(const json::Value& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i)
        result.push_back(list.at(i).asString().value_or(""));
    return result;
}

// The template's caption with each "{chip}" replaced by the chip's text; phrases of chips that are off are left out.
std::string filled(const std::string& caption, const json::Value& chips)
{
    std::string result;
    std::size_t from = 0;
    while (from <= caption.size())
    {
        const auto comma = caption.find(", ", from);
        auto phrase = caption.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
        from = comma == std::string::npos ? caption.size() + 1 : comma + 2;
        const auto open = phrase.find('{');
        const auto close = phrase.find('}', open == std::string::npos ? 0 : open);
        if (open != std::string::npos && close != std::string::npos)
        {
            const auto name = phrase.substr(open + 1, close - open - 1);
            std::optional<std::string> text;
            for (std::size_t c = 0; c < chips.size(); ++c)
            {
                const auto chip = chips.at(c);
                if (chip["id"].asString() == name && chip["default_active"].asBool().value_or(true))
                    text = chip["text"].asString().value_or("");
            }
            if (!text)
                continue;
            phrase.replace(open, close - open + 1, *text);
        }
        if (!result.empty())
            result += ", ";
        result += phrase;
    }
    return result;
}
} // namespace

std::vector<StartingPoint> startingPoints(std::string_view instrument, std::size_t count)
{
    std::vector<StartingPoint> points;
    const auto& document = templates();
    if (!document)
        return points;
    const auto list = document->root()["templates"];
    for (std::size_t i = 0; i < list.size() && points.size() < count; ++i)
    {
        const auto entry = list.at(i);
        if (entry["instrument"].asString() != std::string(instrument))
            continue;
        const auto chips = entry["chips"];
        StartingPoint point{.title = entry["title"].asString().value_or(""),
                            .caption = filled(entry["caption"].asString().value_or(""), chips),
                            .chips = {}};
        for (std::size_t c = 0; c < chips.size(); ++c)
        {
            const auto chip = chips.at(c);
            point.chips.push_back({.phrase = chip["text"].asString().value_or(""),
                                   .dimension = chip["dimension"].asString().value_or(""),
                                   .on = chip["default_active"].asBool().value_or(true),
                                   .alternatives = stringsOf(chip["alternatives"]),
                                   .slot = -1});
        }
        points.push_back(std::move(point));
    }
    return points;
}
} // namespace sideman
