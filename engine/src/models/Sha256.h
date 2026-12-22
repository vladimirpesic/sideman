#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace sideman::engine
{
// SHA-256 (FIPS 180-4), fed incrementally so that a download is hashed while it arrives and a long file can be
// hashed in chunks between cancel checks.
class Sha256
{
public:
    Sha256() noexcept;

    void update(std::span<const std::byte> data) noexcept;
    void update(std::string_view text) noexcept;

    // The digest as 64 lowercase hexadecimal digits. The object starts over afterwards.
    [[nodiscard]] std::string finishHex() noexcept;

    // Bytes fed since construction or the last finishHex().
    [[nodiscard]] std::uint64_t length() const noexcept { return totalBytes; }

private:
    void reset() noexcept;
    void compress(const std::byte* block) noexcept;

    std::array<std::uint32_t, 8> state{};
    std::array<std::byte, 64> buffer{};
    std::size_t buffered = 0;
    std::uint64_t totalBytes = 0;
};
} // namespace sideman::engine
