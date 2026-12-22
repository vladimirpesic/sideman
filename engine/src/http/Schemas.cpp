#include "http/Schemas.h"

#include <map>
#include <mutex>
#include <string>
#include <utility>

namespace sideman::engine
{
Result<const JsonSchema*> embeddedSchema(std::string_view name)
{
    static std::mutex guard;
    static std::map<std::string, JsonSchema, std::less<>> compiled;
    const std::scoped_lock lock(guard);
    if (const auto found = compiled.find(name); found != compiled.end())
        return &found->second;
    for (const auto& schema : embeddedSchemaTexts())
    {
        if (schema.name != name)
            continue;
        auto parsed = JsonSchema::compile(schema.text);
        if (!parsed.ok())
            return makeError("invalid_schema", std::string(name) + ": " + parsed.error().message);
        return &compiled.emplace(std::string(name), std::move(parsed).value()).first->second;
    }
    return makeError("unknown_schema", "No embedded schema named " + std::string(name));
}
} // namespace sideman::engine
