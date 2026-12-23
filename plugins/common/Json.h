#pragma once

#include "common/Result.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct yyjson_doc;
struct yyjson_val;
struct yyjson_mut_doc;
struct yyjson_mut_val;

namespace sideman::json
{
class Document;

// A read-only view of a value inside a parsed Document. Valid only while its Document is alive.
class Value
{
public:
    Value() = default;

    [[nodiscard]] bool exists() const noexcept { return value != nullptr; }

    [[nodiscard]] bool isNull() const noexcept;
    [[nodiscard]] bool isObject() const noexcept;
    [[nodiscard]] bool isArray() const noexcept;
    [[nodiscard]] bool isString() const noexcept;
    [[nodiscard]] bool isBool() const noexcept;
    [[nodiscard]] bool isNumber() const noexcept;

    // Member of an object; an absent member (or a non-object) gives a Value for which exists() is false.
    [[nodiscard]] Value operator[](std::string_view key) const noexcept;

    [[nodiscard]] std::optional<std::string> asString() const;
    [[nodiscard]] std::optional<bool> asBool() const noexcept;
    // Integers only (no fractional numbers); unsigned values above INT64_MAX are rejected.
    [[nodiscard]] std::optional<std::int64_t> asInt64() const noexcept;
    // Any JSON number.
    [[nodiscard]] std::optional<double> asNumber() const noexcept;

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] Value at(std::size_t index) const noexcept;

    // Number of members of an object (0 for anything else), and each member in document order.
    [[nodiscard]] std::size_t memberCount() const noexcept;
    void forEachMember(const std::function<void(std::string_view key, Value member)>& visit) const;

    // True when both values have the same JSON content: object members compared regardless of order, numbers by
    // their value (4 equals 4.0). Two values that do not exist are equal.
    [[nodiscard]] bool equals(Value other) const noexcept;

    // The value as compact JSON text ("null" for a value that does not exist).
    [[nodiscard]] std::string toJson() const;

private:
    friend class Document;
    friend class Node;

    explicit Value(yyjson_val* v) noexcept
        : value(v)
    {
    }

    yyjson_val* value = nullptr;
};

// An immutable parsed JSON document.
class Document
{
public:
    // Parses UTF-8 JSON text (no comments, no trailing commas); error code "invalid_json" on failure.
    static Result<Document> parse(std::string_view text);

    [[nodiscard]] Value root() const noexcept;

private:
    struct Deleter
    {
        void operator()(yyjson_doc* doc) const noexcept;
    };

    explicit Document(yyjson_doc* doc) noexcept
        : document(doc)
    {
    }

    std::unique_ptr<yyjson_doc, Deleter> document;
};

class Writer;

// A mutable JSON object or array under construction, owned by a Writer.
class Node
{
public:
    Node& set(std::string_view name, std::string_view text);
    Node& set(std::string_view name, const char* text);
    Node& set(std::string_view name, bool flag);
    Node& set(std::string_view name, std::int64_t number);
    Node& set(std::string_view name, int number);
    // Non-finite numbers have no JSON form and are written as null.
    Node& set(std::string_view name, double number);
    Node& setNull(std::string_view name);
    Node setObject(std::string_view name);
    Node setArray(std::string_view name);
    // A copy of a value from a parsed document (for example a job's result).
    Node& set(std::string_view name, Value copied);

    Node& append(std::string_view text);
    Node& append(std::int64_t number);
    // Non-finite numbers are written as null, as by set().
    Node& appendNumber(double number);
    Node& appendNull();
    Node appendObject();

private:
    friend class Writer;

    Node(yyjson_mut_doc* d, yyjson_mut_val* v) noexcept
        : doc(d)
        , value(v)
    {
    }

    yyjson_mut_val* key(std::string_view name) const;

    yyjson_mut_doc* doc;
    yyjson_mut_val* value;
};

// Builds a JSON document whose root is an object (or an array) and serialises it compactly.
class Writer
{
public:
    enum class Root
    {
        object,
        array,
    };

    Writer();
    explicit Writer(Root kind);

    [[nodiscard]] Node root() const noexcept { return {document.get(), rootValue}; }

    [[nodiscard]] std::string toString() const;

private:
    struct Deleter
    {
        void operator()(yyjson_mut_doc* doc) const noexcept;
    };

    std::unique_ptr<yyjson_mut_doc, Deleter> document;
    yyjson_mut_val* rootValue;
};
} // namespace sideman::json
