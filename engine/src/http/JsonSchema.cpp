#include "http/JsonSchema.h"

#include <cmath>
#include <cstdint>
#include <map>
#include <regex>
#include <sstream>
#include <utility>
#include <vector>

namespace sideman::engine
{
namespace
{
// JSON types as bits, so a "type" list is one mask.
constexpr std::uint8_t objectType = 1U << 0U;
constexpr std::uint8_t arrayType = 1U << 1U;
constexpr std::uint8_t stringType = 1U << 2U;
constexpr std::uint8_t integerType = 1U << 3U;
constexpr std::uint8_t numberType = 1U << 4U;
constexpr std::uint8_t booleanType = 1U << 5U;
constexpr std::uint8_t nullType = 1U << 6U;

// Values nest at most this deep below a schema (requests are small; this only stops runaway recursion).
constexpr int maxDepth = 64;

const std::map<std::string, std::uint8_t, std::less<>>& typeBits()
{
    static const std::map<std::string, std::uint8_t, std::less<>> bits{
        {"object", objectType}, {"array", arrayType},     {"string", stringType}, {"integer", integerType},
        {"number", numberType}, {"boolean", booleanType}, {"null", nullType}};
    return bits;
}

std::string escapePointer(std::string_view key)
{
    std::string escaped;
    for (const char c : key)
    {
        if (c == '~')
            escaped += "~0";
        else if (c == '/')
            escaped += "~1";
        else
            escaped += c;
    }
    return escaped;
}

std::string formatNumber(double number)
{
    if (std::isfinite(number) && std::floor(number) == number && std::fabs(number) < 1e15)
        return std::to_string(static_cast<std::int64_t>(number));
    std::ostringstream text;
    text << number;
    return text.str();
}

// Number of Unicode code points in UTF-8 text (JSON Schema counts characters, not bytes).
std::size_t codePoints(std::string_view text)
{
    std::size_t count = 0;
    for (const char c : text)
    {
        if ((static_cast<unsigned char>(c) & 0xC0U) != 0x80U)
            ++count;
    }
    return count;
}

bool isInteger(json::Value value)
{
    if (value.asInt64().has_value())
        return true;
    const auto number = value.asNumber();
    return number.has_value() && std::isfinite(*number) && std::floor(*number) == *number;
}

std::uint8_t typeOf(json::Value value)
{
    if (value.isObject())
        return objectType;
    if (value.isArray())
        return arrayType;
    if (value.isString())
        return stringType;
    if (value.isBool())
        return booleanType;
    if (value.isNull())
        return nullType;
    return isInteger(value) ? static_cast<std::uint8_t>(integerType | numberType) : numberType;
}

std::string typeNames(std::uint8_t mask)
{
    std::string names;
    for (const auto& [name, bit] : typeBits())
    {
        if ((mask & bit) == 0 || (name == "integer" && (mask & numberType) != 0))
            continue;
        names += names.empty() ? name : " or " + name;
    }
    return names;
}

SchemaProblem problemAt(const std::string& path, std::string problem)
{
    return SchemaProblem{.path = path, .problem = std::move(problem)};
}

// Reads a non-negative integer keyword ("minLength") into `target`; the error message on failure.
std::optional<std::string> readSize(json::Value value, std::optional<std::size_t>& target, std::string_view keyword)
{
    const auto number = value.asInt64();
    if (!number || *number < 0)
        return std::string(keyword) + " must be a non-negative integer";
    target = static_cast<std::size_t>(*number);
    return std::nullopt;
}

// Reads a number keyword ("minimum") into `target`; the error message on failure.
std::optional<std::string> readNumber(json::Value value, std::optional<double>& target, std::string_view keyword)
{
    target = value.asNumber();
    return target ? std::nullopt : std::optional<std::string>(std::string(keyword) + " must be a number");
}
} // namespace

struct JsonSchema::Compiled
{
    struct Node
    {
        bool acceptsAll = false;
        bool rejectsAll = false;
        std::optional<std::uint8_t> types;
        std::vector<json::Value> enumValues;
        std::optional<json::Value> constValue;
        std::map<std::string, int, std::less<>> properties;
        std::vector<std::string> required;
        int additional = -1; // index of the additionalProperties schema; -1 when any member is allowed
        int items = -1;
        std::optional<std::size_t> minItems, maxItems, minLength, maxLength;
        std::optional<double> minimum, maximum, exclusiveMinimum, exclusiveMaximum;
        std::optional<std::regex> pattern;
        std::string patternText;
        std::vector<int> allOf, anyOf, oneOf;
        int reference = -1;
    };

    // A keyword's compiler: fills `node` from the keyword's value and returns an error message on failure.
    using KeywordCompiler = std::optional<std::string> (*)(Compiled& self, json::Value value, Node& node,
                                                           const std::string& where);

    json::Document document;
    std::vector<Node> nodes;
    std::map<std::string, int, std::less<>> definitions;
    int root = -1;

    explicit Compiled(json::Document parsed)
        : document(std::move(parsed))
    {
    }

    Result<int> compile(json::Value schema, const std::string& where);
    [[nodiscard]] std::optional<SchemaProblem> check(int index, json::Value value, const std::string& path,
                                                     int depth) const;

private:
    static const std::map<std::string, KeywordCompiler, std::less<>>& keywordCompilers();

    Result<int> subschema(json::Value schema, const std::string& where);
    std::optional<std::string> subschemas(json::Value list, std::vector<int>& target, const std::string& where);

    static std::optional<std::string> annotation(Compiled& self, json::Value value, Node& node,
                                                 const std::string& where);
    static std::optional<std::string> type(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> enumeration(Compiled& self, json::Value value, Node& node,
                                                  const std::string& where);
    static std::optional<std::string> constant(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> properties(Compiled& self, json::Value value, Node& node,
                                                 const std::string& where);
    static std::optional<std::string> required(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> additionalProperties(Compiled& self, json::Value value, Node& node,
                                                           const std::string& where);
    static std::optional<std::string> items(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> minItems(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> maxItems(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> minLength(Compiled& self, json::Value value, Node& node,
                                                const std::string& where);
    static std::optional<std::string> maxLength(Compiled& self, json::Value value, Node& node,
                                                const std::string& where);
    static std::optional<std::string> minimum(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> maximum(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> exclusiveMinimum(Compiled& self, json::Value value, Node& node,
                                                       const std::string& where);
    static std::optional<std::string> exclusiveMaximum(Compiled& self, json::Value value, Node& node,
                                                       const std::string& where);
    static std::optional<std::string> pattern(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> allOf(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> anyOf(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> oneOf(Compiled& self, json::Value value, Node& node, const std::string& where);
    static std::optional<std::string> reference(Compiled& self, json::Value value, Node& node,
                                                const std::string& where);

    [[nodiscard]] static std::optional<SchemaProblem> checkType(const Node& node, json::Value value,
                                                                const std::string& path);
    [[nodiscard]] static std::optional<SchemaProblem> checkValue(const Node& node, json::Value value,
                                                                 const std::string& path);
    [[nodiscard]] std::optional<SchemaProblem> checkObject(const Node& node, json::Value value, const std::string& path,
                                                           int depth) const;
    [[nodiscard]] std::optional<SchemaProblem> checkArray(const Node& node, json::Value value, const std::string& path,
                                                          int depth) const;
    [[nodiscard]] static std::optional<SchemaProblem> checkString(const Node& node, json::Value value,
                                                                  const std::string& path);
    [[nodiscard]] static std::optional<SchemaProblem> checkNumber(const Node& node, json::Value value,
                                                                  const std::string& path);
    [[nodiscard]] std::optional<SchemaProblem> checkCombinations(const Node& node, json::Value value,
                                                                 const std::string& path, int depth) const;
};

const std::map<std::string, JsonSchema::Compiled::KeywordCompiler, std::less<>>&
JsonSchema::Compiled::keywordCompilers()
{
    static const std::map<std::string, KeywordCompiler, std::less<>> compilers{
        {"$schema", &Compiled::annotation},
        {"$id", &Compiled::annotation},
        {"$defs", &Compiled::annotation}, // compiled first, by JsonSchema::compile()
        {"title", &Compiled::annotation},
        {"description", &Compiled::annotation},
        {"examples", &Compiled::annotation},
        {"type", &Compiled::type},
        {"enum", &Compiled::enumeration},
        {"const", &Compiled::constant},
        {"properties", &Compiled::properties},
        {"required", &Compiled::required},
        {"additionalProperties", &Compiled::additionalProperties},
        {"items", &Compiled::items},
        {"minItems", &Compiled::minItems},
        {"maxItems", &Compiled::maxItems},
        {"minLength", &Compiled::minLength},
        {"maxLength", &Compiled::maxLength},
        {"minimum", &Compiled::minimum},
        {"maximum", &Compiled::maximum},
        {"exclusiveMinimum", &Compiled::exclusiveMinimum},
        {"exclusiveMaximum", &Compiled::exclusiveMaximum},
        {"pattern", &Compiled::pattern},
        {"allOf", &Compiled::allOf},
        {"anyOf", &Compiled::anyOf},
        {"oneOf", &Compiled::oneOf},
        {"$ref", &Compiled::reference},
    };
    return compilers;
}

// Schemas nest (properties, items, combinations); the nesting of a schema text is finite.
// NOLINTNEXTLINE(misc-no-recursion)
Result<int> JsonSchema::Compiled::compile(json::Value schema, const std::string& where)
{
    const int index = static_cast<int>(nodes.size());
    nodes.emplace_back();
    if (const auto flag = schema.asBool())
    {
        nodes[static_cast<std::size_t>(index)].acceptsAll = *flag;
        nodes[static_cast<std::size_t>(index)].rejectsAll = !*flag;
        return index;
    }
    if (!schema.isObject())
        return makeError("invalid_schema", where + ": a schema must be an object or a boolean");

    Node node;
    std::optional<std::string> failure;
    schema.forEachMember(
        [&](std::string_view keyword, json::Value value)
        {
            if (failure)
                return;
            const auto compiler = keywordCompilers().find(keyword);
            if (compiler == keywordCompilers().end())
                failure = "unsupported keyword \"" + std::string(keyword) + "\"";
            else
                failure = compiler->second(*this, value, node, where);
        });
    if (failure)
        return makeError("invalid_schema", where + ": " + *failure);
    nodes[static_cast<std::size_t>(index)] = std::move(node);
    return index;
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
Result<int> JsonSchema::Compiled::subschema(json::Value schema, const std::string& where)
{
    return compile(schema, where);
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::subschemas(json::Value list, std::vector<int>& target,
                                                            const std::string& where)
{
    if (!list.isArray() || list.size() == 0)
        return "must be a non-empty array of schemas";
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        auto compiled = subschema(list.at(i), where + "/" + std::to_string(i));
        if (!compiled.ok())
            return compiled.error().message;
        target.push_back(compiled.value());
    }
    return std::nullopt;
}

std::optional<std::string> JsonSchema::Compiled::annotation(Compiled& /*self*/, json::Value /*value*/, Node& /*node*/,
                                                            const std::string& /*where*/)
{
    return std::nullopt;
}

std::optional<std::string> JsonSchema::Compiled::type(Compiled& /*self*/, json::Value value, Node& node,
                                                      const std::string& /*where*/)
{
    std::uint8_t mask = 0;
    const std::size_t count = value.isArray() ? value.size() : 1;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto name = (value.isArray() ? value.at(i) : value).asString();
        const auto found = name ? typeBits().find(*name) : typeBits().end();
        if (found == typeBits().end())
            return std::string("type names an unknown type");
        mask = static_cast<std::uint8_t>(mask | found->second);
    }
    node.types = mask; // "integer" without "number" admits integral numbers only (see checkType())
    return std::nullopt;
}

std::optional<std::string> JsonSchema::Compiled::enumeration(Compiled& /*self*/, json::Value value, Node& node,
                                                             const std::string& /*where*/)
{
    if (!value.isArray() || value.size() == 0)
        return std::string("enum must be a non-empty array");
    for (std::size_t i = 0; i < value.size(); ++i)
        node.enumValues.push_back(value.at(i));
    return std::nullopt;
}

std::optional<std::string> JsonSchema::Compiled::constant(Compiled& /*self*/, json::Value value, Node& node,
                                                          const std::string& /*where*/)
{
    node.constValue = value;
    return std::nullopt;
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::properties(Compiled& self, json::Value value, Node& node,
                                                            const std::string& where)
{
    if (!value.isObject())
        return std::string("properties must be an object");
    std::optional<std::string> failure;
    value.forEachMember(
        [&](std::string_view name, json::Value property)
        {
            if (failure)
                return;
            auto compiled = self.subschema(property, where + "/properties/" + escapePointer(name));
            if (!compiled.ok())
                failure = compiled.error().message;
            else
                node.properties.emplace(std::string(name), compiled.value());
        });
    return failure;
}

std::optional<std::string> JsonSchema::Compiled::required(Compiled& /*self*/, json::Value value, Node& node,
                                                          const std::string& /*where*/)
{
    if (!value.isArray())
        return std::string("required must be an array");
    for (std::size_t i = 0; i < value.size(); ++i)
    {
        const auto name = value.at(i).asString();
        if (!name)
            return std::string("required must list member names");
        node.required.push_back(*name);
    }
    return std::nullopt;
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::additionalProperties(Compiled& self, json::Value value, Node& node,
                                                                      const std::string& where)
{
    auto compiled = self.subschema(value, where + "/additionalProperties");
    if (!compiled.ok())
        return compiled.error().message;
    node.additional = compiled.value();
    return std::nullopt;
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::items(Compiled& self, json::Value value, Node& node,
                                                       const std::string& where)
{
    auto compiled = self.subschema(value, where + "/items");
    if (!compiled.ok())
        return compiled.error().message;
    node.items = compiled.value();
    return std::nullopt;
}

std::optional<std::string> JsonSchema::Compiled::minItems(Compiled& /*self*/, json::Value value, Node& node,
                                                          const std::string& /*where*/)
{
    return readSize(value, node.minItems, "minItems");
}

std::optional<std::string> JsonSchema::Compiled::maxItems(Compiled& /*self*/, json::Value value, Node& node,
                                                          const std::string& /*where*/)
{
    return readSize(value, node.maxItems, "maxItems");
}

std::optional<std::string> JsonSchema::Compiled::minLength(Compiled& /*self*/, json::Value value, Node& node,
                                                           const std::string& /*where*/)
{
    return readSize(value, node.minLength, "minLength");
}

std::optional<std::string> JsonSchema::Compiled::maxLength(Compiled& /*self*/, json::Value value, Node& node,
                                                           const std::string& /*where*/)
{
    return readSize(value, node.maxLength, "maxLength");
}

std::optional<std::string> JsonSchema::Compiled::minimum(Compiled& /*self*/, json::Value value, Node& node,
                                                         const std::string& /*where*/)
{
    return readNumber(value, node.minimum, "minimum");
}

std::optional<std::string> JsonSchema::Compiled::maximum(Compiled& /*self*/, json::Value value, Node& node,
                                                         const std::string& /*where*/)
{
    return readNumber(value, node.maximum, "maximum");
}

std::optional<std::string> JsonSchema::Compiled::exclusiveMinimum(Compiled& /*self*/, json::Value value, Node& node,
                                                                  const std::string& /*where*/)
{
    return readNumber(value, node.exclusiveMinimum, "exclusiveMinimum");
}

std::optional<std::string> JsonSchema::Compiled::exclusiveMaximum(Compiled& /*self*/, json::Value value, Node& node,
                                                                  const std::string& /*where*/)
{
    return readNumber(value, node.exclusiveMaximum, "exclusiveMaximum");
}

std::optional<std::string> JsonSchema::Compiled::pattern(Compiled& /*self*/, json::Value value, Node& node,
                                                         const std::string& /*where*/)
{
    const auto text = value.asString();
    if (!text)
        return std::string("pattern must be a string");
    try
    {
        node.pattern.emplace(*text, std::regex::ECMAScript);
    }
    catch (const std::regex_error&)
    {
        return std::string("pattern is not a valid regular expression");
    }
    node.patternText = *text;
    return std::nullopt;
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::allOf(Compiled& self, json::Value value, Node& node,
                                                       const std::string& where)
{
    return self.subschemas(value, node.allOf, where + "/allOf");
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::anyOf(Compiled& self, json::Value value, Node& node,
                                                       const std::string& where)
{
    return self.subschemas(value, node.anyOf, where + "/anyOf");
}

// NOLINTNEXTLINE(misc-no-recursion): see compile()
std::optional<std::string> JsonSchema::Compiled::oneOf(Compiled& self, json::Value value, Node& node,
                                                       const std::string& where)
{
    return self.subschemas(value, node.oneOf, where + "/oneOf");
}

std::optional<std::string> JsonSchema::Compiled::reference(Compiled& self, json::Value value, Node& node,
                                                           const std::string& /*where*/)
{
    constexpr std::string_view prefix = "#/$defs/";
    const auto target = value.asString().value_or("");
    const auto found =
        target.starts_with(prefix) ? self.definitions.find(target.substr(prefix.size())) : self.definitions.end();
    if (found == self.definitions.end())
        return std::string("$ref must name a definition of this schema (#/$defs/<name>)");
    node.reference = found->second;
    return std::nullopt;
}

// Values are checked level by level against nested schemas; `depth` bounds the recursion (maxDepth).
// NOLINTNEXTLINE(misc-no-recursion)
std::optional<SchemaProblem> JsonSchema::Compiled::check(int index, json::Value value, const std::string& path,
                                                         int depth) const
{
    if (depth > maxDepth)
        return problemAt(path, "is nested too deeply");
    const Node& node = nodes[static_cast<std::size_t>(index)];
    if (node.acceptsAll)
        return std::nullopt;
    if (node.rejectsAll)
        return problemAt(path, "is not allowed");
    if (node.reference >= 0)
    {
        if (auto problem = check(node.reference, value, path, depth + 1))
            return problem;
    }
    if (auto problem = checkType(node, value, path))
        return problem;
    if (auto problem = checkValue(node, value, path))
        return problem;
    if (auto problem = checkObject(node, value, path, depth))
        return problem;
    if (auto problem = checkArray(node, value, path, depth))
        return problem;
    if (auto problem = checkString(node, value, path))
        return problem;
    if (auto problem = checkNumber(node, value, path))
        return problem;
    return checkCombinations(node, value, path, depth);
}

std::optional<SchemaProblem> JsonSchema::Compiled::checkType(const Node& node, json::Value value,
                                                             const std::string& path)
{
    if (!node.types)
        return std::nullopt;
    const std::uint8_t actual = typeOf(value);
    const bool integralOnly = (*node.types & integerType) != 0 && (*node.types & numberType) == 0;
    if ((actual & *node.types) == 0 || (integralOnly && actual == numberType))
        return problemAt(path, "must be " + typeNames(*node.types));
    return std::nullopt;
}

std::optional<SchemaProblem> JsonSchema::Compiled::checkValue(const Node& node, json::Value value,
                                                              const std::string& path)
{
    if (!node.enumValues.empty())
    {
        bool found = false;
        std::string choices;
        for (const auto& allowed : node.enumValues)
        {
            found = found || value.equals(allowed);
            const auto text = allowed.asString();
            choices += (choices.empty() ? "" : ", ") + (text ? "\"" + *text + "\"" : std::string("a listed value"));
        }
        if (!found)
            return problemAt(path, "must be one of " + choices);
    }
    if (node.constValue && !value.equals(*node.constValue))
        return problemAt(path, "must be the fixed value of the schema");
    return std::nullopt;
}

// NOLINTNEXTLINE(misc-no-recursion): see check()
std::optional<SchemaProblem> JsonSchema::Compiled::checkObject(const Node& node, json::Value value,
                                                               const std::string& path, int depth) const
{
    if (!value.isObject())
        return std::nullopt;
    for (const auto& name : node.required)
    {
        if (!value[name].exists())
            return problemAt(path + "/" + escapePointer(name), "is required");
    }
    std::optional<SchemaProblem> problem;
    value.forEachMember(
        [&](std::string_view name, json::Value member)
        {
            if (problem)
                return;
            const std::string memberPath = path + "/" + escapePointer(name);
            if (const auto property = node.properties.find(name); property != node.properties.end())
                problem = check(property->second, member, memberPath, depth + 1);
            else if (node.additional >= 0)
                problem = check(node.additional, member, memberPath, depth + 1);
        });
    return problem;
}

// NOLINTNEXTLINE(misc-no-recursion): see check()
std::optional<SchemaProblem> JsonSchema::Compiled::checkArray(const Node& node, json::Value value,
                                                              const std::string& path, int depth) const
{
    if (!value.isArray())
        return std::nullopt;
    if (node.minItems && value.size() < *node.minItems)
        return problemAt(path, "must have at least " + std::to_string(*node.minItems) + " items");
    if (node.maxItems && value.size() > *node.maxItems)
        return problemAt(path, "must have at most " + std::to_string(*node.maxItems) + " items");
    if (node.items < 0)
        return std::nullopt;
    for (std::size_t i = 0; i < value.size(); ++i)
    {
        if (auto problem = check(node.items, value.at(i), path + "/" + std::to_string(i), depth + 1))
            return problem;
    }
    return std::nullopt;
}

std::optional<SchemaProblem> JsonSchema::Compiled::checkString(const Node& node, json::Value value,
                                                               const std::string& path)
{
    const auto text = value.asString();
    if (!text)
        return std::nullopt;
    const auto length = codePoints(*text);
    if (node.minLength && length < *node.minLength)
        return problemAt(path, "must have at least " + std::to_string(*node.minLength) + " characters");
    if (node.maxLength && length > *node.maxLength)
        return problemAt(path, "must have at most " + std::to_string(*node.maxLength) + " characters");
    if (node.pattern && !std::regex_search(*text, *node.pattern))
        return problemAt(path, "must match the pattern " + node.patternText);
    return std::nullopt;
}

std::optional<SchemaProblem> JsonSchema::Compiled::checkNumber(const Node& node, json::Value value,
                                                               const std::string& path)
{
    const auto number = value.asNumber();
    if (!number)
        return std::nullopt;
    if (node.minimum && *number < *node.minimum)
        return problemAt(path, "must be at least " + formatNumber(*node.minimum));
    if (node.maximum && *number > *node.maximum)
        return problemAt(path, "must be at most " + formatNumber(*node.maximum));
    if (node.exclusiveMinimum && *number <= *node.exclusiveMinimum)
        return problemAt(path, "must be greater than " + formatNumber(*node.exclusiveMinimum));
    if (node.exclusiveMaximum && *number >= *node.exclusiveMaximum)
        return problemAt(path, "must be less than " + formatNumber(*node.exclusiveMaximum));
    return std::nullopt;
}

// NOLINTNEXTLINE(misc-no-recursion): see check()
std::optional<SchemaProblem> JsonSchema::Compiled::checkCombinations(const Node& node, json::Value value,
                                                                     const std::string& path, int depth) const
{
    for (const int part : node.allOf)
    {
        if (auto problem = check(part, value, path, depth + 1))
            return problem;
    }
    if (!node.anyOf.empty())
    {
        bool any = false;
        for (const int part : node.anyOf)
            any = any || !check(part, value, path, depth + 1).has_value();
        if (!any)
            return problemAt(path, "does not match any of the allowed forms");
    }
    if (!node.oneOf.empty())
    {
        int matches = 0;
        for (const int part : node.oneOf)
            matches += check(part, value, path, depth + 1).has_value() ? 0 : 1;
        if (matches == 0)
            return problemAt(path, "does not match any of the allowed forms");
        if (matches > 1)
            return problemAt(path, "matches more than one of the allowed forms");
    }
    return std::nullopt;
}

JsonSchema::JsonSchema(std::shared_ptr<const Compiled> compiled) noexcept
    : state(std::move(compiled))
{
}

JsonSchema::JsonSchema()
    : JsonSchema(compile("{}").value())
{
}

Result<JsonSchema> JsonSchema::compile(std::string_view text)
{
    auto parsed = json::Document::parse(text);
    if (!parsed.ok())
        return makeError("invalid_schema", parsed.error().message);
    auto compiled = std::make_shared<Compiled>(std::move(parsed).value());
    const json::Value rootValue = compiled->document.root();

    // Definitions first, so that $ref anywhere (also inside other definitions) can name them: each gets a slot that
    // refers to its compiled schema.
    const json::Value definitions = rootValue["$defs"];
    if (definitions.exists() && !definitions.isObject())
        return makeError("invalid_schema", "$defs must be an object");
    std::vector<std::pair<std::string, json::Value>> pending;
    definitions.forEachMember(
        [&](std::string_view name, json::Value definition)
        {
            compiled->definitions.emplace(std::string(name), static_cast<int>(compiled->nodes.size()));
            compiled->nodes.emplace_back();
            pending.emplace_back(std::string(name), definition);
        });
    for (const auto& [name, definition] : pending)
    {
        auto node = compiled->compile(definition, "/$defs/" + escapePointer(name));
        if (!node.ok())
            return node.error();
        compiled->nodes[static_cast<std::size_t>(compiled->definitions.at(name))].reference = node.value();
    }
    auto rootNode = compiled->compile(rootValue, "");
    if (!rootNode.ok())
        return rootNode.error();
    compiled->root = rootNode.value();
    return JsonSchema(std::move(compiled));
}

std::optional<SchemaProblem> JsonSchema::validate(json::Value value) const
{
    return state->check(state->root, value, "", 0);
}
} // namespace sideman::engine
