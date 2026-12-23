// T10: an API request body (plan §8.6): parsed as JSON and checked against every request schema the engine embeds.

#include "common/Json.h"
#include "http/Schemas.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char*>(data), size); // NOLINT: libFuzzer's bytes as text
    const auto document = sideman::json::Document::parse(text);
    if (!document.ok())
        return 0;
    for (const auto& schema : sideman::engine::embeddedSchemaTexts())
    {
        if (const auto compiled = sideman::engine::embeddedSchema(schema.name); compiled.ok())
            static_cast<void>(compiled.value()->validate(document.value().root()));
    }
    static_cast<void>(document.value().root().toJson());
    return 0;
}
