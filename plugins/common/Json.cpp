#include "common/Json.h"

#include <yyjson.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <new>

namespace sideman::json
{
bool Value::isNull() const noexcept
{
    return yyjson_is_null(value);
}

bool Value::isObject() const noexcept
{
    return yyjson_is_obj(value);
}

bool Value::isArray() const noexcept
{
    return yyjson_is_arr(value);
}

bool Value::isString() const noexcept
{
    return yyjson_is_str(value);
}

bool Value::isBool() const noexcept
{
    return yyjson_is_bool(value);
}

bool Value::isNumber() const noexcept
{
    return yyjson_is_num(value);
}

Value Value::operator[](std::string_view key) const noexcept
{
    if (!yyjson_is_obj(value))
        return {};
    return Value(yyjson_obj_getn(value, key.data(), key.size()));
}

std::optional<std::string> Value::asString() const
{
    if (!yyjson_is_str(value))
        return std::nullopt;
    return std::string(yyjson_get_str(value), yyjson_get_len(value));
}

std::optional<bool> Value::asBool() const noexcept
{
    if (!yyjson_is_bool(value))
        return std::nullopt;
    return yyjson_get_bool(value);
}

std::optional<std::int64_t> Value::asInt64() const noexcept
{
    if (yyjson_is_sint(value))
        return yyjson_get_sint(value);
    if (yyjson_is_uint(value))
    {
        const auto number = yyjson_get_uint(value);
        if (number <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            return static_cast<std::int64_t>(number);
    }
    return std::nullopt;
}

std::optional<double> Value::asNumber() const noexcept
{
    if (!yyjson_is_num(value))
        return std::nullopt;
    return yyjson_get_num(value);
}

std::size_t Value::size() const noexcept
{
    return yyjson_is_arr(value) ? yyjson_arr_size(value) : 0;
}

Value Value::at(std::size_t index) const noexcept
{
    if (!yyjson_is_arr(value))
        return {};
    return Value(yyjson_arr_get(value, index));
}

std::size_t Value::memberCount() const noexcept
{
    return yyjson_is_obj(value) ? yyjson_obj_size(value) : 0;
}

void Value::forEachMember(const std::function<void(std::string_view key, Value member)>& visit) const
{
    if (!yyjson_is_obj(value))
        return;
    yyjson_obj_iter iterator = yyjson_obj_iter_with(value);
    while (yyjson_val* key = yyjson_obj_iter_next(&iterator))
        visit(std::string_view(yyjson_get_str(key), yyjson_get_len(key)), Value(yyjson_obj_iter_get_val(key)));
}

namespace
{
// Numbers are equal when they have the same mathematical value, whatever their notation: 4, 4.0 and 4e0 are one number
// (the JSON data model, and JSON Schema's const and enum). yyjson keeps integers and reals apart.
bool numbersEqual(yyjson_val* a, yyjson_val* b) noexcept
{
    if (yyjson_is_int(a) && yyjson_is_int(b))
        return yyjson_equals(a, b); // yyjson compares signed and unsigned integers by value
    if (yyjson_is_real(a) && yyjson_is_real(b))
        return yyjson_get_real(a) == yyjson_get_real(b);
    const double real = yyjson_is_real(a) ? yyjson_get_real(a) : yyjson_get_real(b);
    const yyjson_val* integer = yyjson_is_real(a) ? b : a;
    if (!std::isfinite(real) || std::floor(real) != real)
        return false;
    constexpr double twoTo63 = 9223372036854775808.0;
    if (yyjson_is_uint(integer))
        return real >= 0.0 && real < 2.0 * twoTo63 && static_cast<std::uint64_t>(real) == yyjson_get_uint(integer);
    return real >= -twoTo63 && real < twoTo63 && static_cast<std::int64_t>(real) == yyjson_get_sint(integer);
}

// A value nests as deep as its document; each call descends one level of both values, so the recursion ends at the
// shallower of the two.
// NOLINTNEXTLINE(misc-no-recursion): see above
bool sameContent(yyjson_val* a, yyjson_val* b) noexcept
{
    if (a == nullptr || b == nullptr)
        return a == b;
    if (yyjson_is_num(a) && yyjson_is_num(b))
        return numbersEqual(a, b);
    if (yyjson_get_type(a) != yyjson_get_type(b))
        return false;
    if (yyjson_is_arr(a))
    {
        if (yyjson_arr_size(a) != yyjson_arr_size(b))
            return false;
        yyjson_arr_iter left = yyjson_arr_iter_with(a);
        yyjson_arr_iter right = yyjson_arr_iter_with(b);
        for (yyjson_val* item = yyjson_arr_iter_next(&left); item != nullptr; item = yyjson_arr_iter_next(&left))
        {
            if (!sameContent(item, yyjson_arr_iter_next(&right)))
                return false;
        }
        return true;
    }
    if (yyjson_is_obj(a))
    {
        if (yyjson_obj_size(a) != yyjson_obj_size(b))
            return false;
        yyjson_obj_iter members = yyjson_obj_iter_with(a);
        for (yyjson_val* key = yyjson_obj_iter_next(&members); key != nullptr; key = yyjson_obj_iter_next(&members))
        {
            if (!sameContent(yyjson_obj_iter_get_val(key),
                             yyjson_obj_getn(b, yyjson_get_str(key), yyjson_get_len(key))))
                return false;
        }
        return true;
    }
    return yyjson_equals(a, b); // strings, booleans and null
}
} // namespace

bool Value::equals(Value other) const noexcept
{
    return sameContent(value, other.value);
}

std::string Value::toJson() const
{
    if (value == nullptr)
        return "null";
    std::size_t length = 0;
    char* text = yyjson_val_write(value, YYJSON_WRITE_NOFLAG, &length);
    if (text == nullptr)
        throw std::bad_alloc(); // a parsed value always has a JSON form, so allocation is the only possible failure
    std::string result(text, length);
    // yyjson allocates the text with malloc.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    std::free(text);
    return result;
}

void Document::Deleter::operator()(yyjson_doc* doc) const noexcept
{
    yyjson_doc_free(doc);
}

Result<Document> Document::parse(std::string_view text)
{
    // yyjson takes a mutable buffer; without YYJSON_READ_INSITU it does not modify it, but a copy keeps that explicit.
    std::string buffer(text);
    yyjson_read_err readError{};
    auto* doc = yyjson_read_opts(buffer.data(), buffer.size(), YYJSON_READ_NOFLAG, nullptr, &readError);
    if (doc == nullptr)
    {
        return makeError("invalid_json", std::string("JSON parse error at byte ") + std::to_string(readError.pos) + ": "
                                             + (readError.msg != nullptr ? readError.msg : "unknown error"));
    }
    return Document(doc);
}

Value Document::root() const noexcept
{
    return Value(yyjson_doc_get_root(document.get()));
}

yyjson_mut_val* Node::key(std::string_view name) const
{
    return yyjson_mut_strncpy(doc, name.data(), name.size());
}

Node& Node::set(std::string_view name, std::string_view text)
{
    yyjson_mut_obj_add(value, key(name), yyjson_mut_strncpy(doc, text.data(), text.size()));
    return *this;
}

Node& Node::set(std::string_view name, const char* text)
{
    return set(name, std::string_view(text));
}

Node& Node::set(std::string_view name, bool flag)
{
    yyjson_mut_obj_add(value, key(name), yyjson_mut_bool(doc, flag));
    return *this;
}

Node& Node::set(std::string_view name, std::int64_t number)
{
    yyjson_mut_obj_add(value, key(name), yyjson_mut_sint(doc, number));
    return *this;
}

Node& Node::set(std::string_view name, int number)
{
    return set(name, static_cast<std::int64_t>(number));
}

Node& Node::set(std::string_view name, double number)
{
    if (!std::isfinite(number))
        return setNull(name);
    yyjson_mut_obj_add(value, key(name), yyjson_mut_real(doc, number));
    return *this;
}

Node& Node::setNull(std::string_view name)
{
    yyjson_mut_obj_add(value, key(name), yyjson_mut_null(doc));
    return *this;
}

Node Node::setObject(std::string_view name)
{
    auto* object = yyjson_mut_obj(doc);
    yyjson_mut_obj_add(value, key(name), object);
    return {doc, object};
}

Node Node::setArray(std::string_view name)
{
    auto* array = yyjson_mut_arr(doc);
    yyjson_mut_obj_add(value, key(name), array);
    return {doc, array};
}

Node& Node::set(std::string_view name, Value copied)
{
    if (copied.value == nullptr)
        return setNull(name);
    yyjson_mut_val* copy = yyjson_val_mut_copy(doc, copied.value);
    if (copy == nullptr)
        throw std::bad_alloc(); // copying a valid value can only fail for lack of memory
    yyjson_mut_obj_add(value, key(name), copy);
    return *this;
}

Node& Node::append(std::string_view text)
{
    yyjson_mut_arr_append(value, yyjson_mut_strncpy(doc, text.data(), text.size()));
    return *this;
}

Node& Node::append(std::int64_t number)
{
    yyjson_mut_arr_append(value, yyjson_mut_sint(doc, number));
    return *this;
}

Node& Node::appendNumber(double number)
{
    yyjson_mut_arr_append(value, std::isfinite(number) ? yyjson_mut_real(doc, number) : yyjson_mut_null(doc));
    return *this;
}

Node& Node::appendNull()
{
    yyjson_mut_arr_append(value, yyjson_mut_null(doc));
    return *this;
}

Node Node::appendObject()
{
    auto* object = yyjson_mut_obj(doc);
    yyjson_mut_arr_append(value, object);
    return {doc, object};
}

void Writer::Deleter::operator()(yyjson_mut_doc* doc) const noexcept
{
    yyjson_mut_doc_free(doc);
}

Writer::Writer()
    : Writer(Root::object)
{
}

Writer::Writer(Root kind)
    : document(yyjson_mut_doc_new(nullptr))
    , rootValue(kind == Root::array ? yyjson_mut_arr(document.get()) : yyjson_mut_obj(document.get()))
{
    yyjson_mut_doc_set_root(document.get(), rootValue);
}

std::string Writer::toString() const
{
    std::size_t length = 0;
    char* text = yyjson_mut_write(document.get(), YYJSON_WRITE_NOFLAG, &length);
    if (text == nullptr)
        throw std::bad_alloc(); // the document holds only finite numbers, so allocation is the only possible failure
    std::string result(text, length);
    // yyjson allocates the text with malloc.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    std::free(text);
    return result;
}
} // namespace sideman::json
