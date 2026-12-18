#pragma once

#include <string>
#include <utility>
#include <variant>

namespace sideman
{
// An error with a stable machine-readable code (snake_case, e.g. "path_outside_allowed") and a plain-language message
// for logs and diagnostics. User-facing copy is chosen from the code, never from the message (plan §5.8).
struct Error
{
    std::string code;
    std::string message;
};

// The outcome of an operation that can fail: either a value or an Error. Used across module boundaries instead of
// exceptions (.claude/rules/engine.md).
template <typename T>
class [[nodiscard]] Result
{
public:
    Result(T value) // NOLINT(google-explicit-constructor): implicit success keeps call sites readable
        : state(std::in_place_index<0>, std::move(value))
    {
    }

    Result(Error error) // NOLINT(google-explicit-constructor): implicit failure keeps call sites readable
        : state(std::in_place_index<1>, std::move(error))
    {
    }

    [[nodiscard]] bool ok() const noexcept { return state.index() == 0; }

    [[nodiscard]] const T& value() const& { return std::get<0>(state); }

    [[nodiscard]] T& value() & { return std::get<0>(state); }

    [[nodiscard]] T&& value() && { return std::get<0>(std::move(state)); }

    [[nodiscard]] const Error& error() const& { return std::get<1>(state); }

private:
    std::variant<T, Error> state;
};

// The outcome of an operation that returns nothing on success.
template <>
class [[nodiscard]] Result<void>
{
public:
    Result() = default;

    Result(Error error) // NOLINT(google-explicit-constructor): implicit failure keeps call sites readable
        : failure(std::move(error))
        , failed(true)
    {
    }

    [[nodiscard]] bool ok() const noexcept { return !failed; }

    [[nodiscard]] const Error& error() const& { return failure; }

private:
    Error failure;
    bool failed = false;
};

inline Error makeError(std::string code, std::string message)
{
    return Error{.code = std::move(code), .message = std::move(message)};
}
} // namespace sideman
