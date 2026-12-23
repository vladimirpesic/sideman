#include "prompts/EmbeddedTexts.h"

namespace sideman::engine
{
std::optional<std::string> embeddedText(std::string_view name)
{
    for (const auto& text : embeddedTexts())
    {
        if (text.name != name)
            continue;
        std::string joined;
        for (const auto chunk : text.chunks)
            joined.append(chunk);
        return joined;
    }
    return std::nullopt;
}
} // namespace sideman::engine
