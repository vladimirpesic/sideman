#pragma once

#include "common/Result.h"
#include "http/JsonSchema.h"

#include <span>
#include <string_view>

namespace sideman::engine
{
// A JSON Schema of the engine's API, embedded at build time from engine/src/http/schemas/<name>.
struct SchemaText
{
    std::string_view name;
    std::string_view text;
};

// Every embedded schema, in file-name order.
std::span<const SchemaText> embeddedSchemaTexts() noexcept;

// The compiled schema of an embedded file (for example "job-status.json"), compiled once on first use; error code
// "unknown_schema" for a name that is not embedded, "invalid_schema" for a schema that does not compile.
Result<const JsonSchema*> embeddedSchema(std::string_view name);
} // namespace sideman::engine
