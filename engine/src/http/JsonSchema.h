#pragma once

#include "common/Json.h"
#include "common/Result.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace sideman::engine
{
// The first place where a value breaks its schema: a JSON Pointer to the value ("" for the root, "/params/bpm") and
// a plain-language description of the problem.
struct SchemaProblem
{
    std::string path;
    std::string problem;
};

// A JSON Schema (draft 2020-12) limited to the keywords the engine's schemas use (engine/src/http/schemas/): type,
// enum, const, properties, required, additionalProperties, items, minItems, maxItems, minimum, maximum,
// exclusiveMinimum, exclusiveMaximum, minLength, maxLength, pattern, allOf, anyOf, oneOf, $ref to "#/$defs/<name>",
// and the annotations $schema, $id, $defs, title, description and examples. A schema that uses any other keyword is
// refused when it is compiled, so no rule is ever silently ignored.
class JsonSchema
{
public:
    // A schema that accepts any value ({}).
    JsonSchema();

    // Parses and checks a schema; error code "invalid_schema".
    static Result<JsonSchema> compile(std::string_view text);

    // The first problem of `value`, or nothing when it is valid.
    [[nodiscard]] std::optional<SchemaProblem> validate(json::Value value) const;

private:
    struct Compiled;

    explicit JsonSchema(std::shared_ptr<const Compiled> compiled) noexcept;

    std::shared_ptr<const Compiled> state;
};
} // namespace sideman::engine
