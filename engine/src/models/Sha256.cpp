#include "models/Sha256.h"

#include <algorithm>
#include <bit>

namespace sideman::engine
{
namespace
{
// FIPS 180-4 §4.2.2: the first 32 bits of the fractional parts of the cube roots of the first 64 primes.
constexpr std::array<std::uint32_t, 64> roundConstants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

// FIPS 180-4 §5.3.3: the first 32 bits of the fractional parts of the square roots of the first 8 primes.
constexpr std::array<std::uint32_t, 8> initialState{0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
                                                    0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};

constexpr std::size_t blockBytes = 64;
constexpr std::size_t lengthBytes = 8;

std::uint32_t bigEndianWord(const std::byte* bytes) noexcept
{
    return (std::to_integer<std::uint32_t>(bytes[0]) << 24U) | (std::to_integer<std::uint32_t>(bytes[1]) << 16U)
           | (std::to_integer<std::uint32_t>(bytes[2]) << 8U) | std::to_integer<std::uint32_t>(bytes[3]);
}
} // namespace

Sha256::Sha256() noexcept
{
    reset();
}

void Sha256::reset() noexcept
{
    state = initialState;
    buffered = 0;
    totalBytes = 0;
}

void Sha256::compress(const std::byte* block) noexcept
{
    std::array<std::uint32_t, 64> schedule{};
    for (std::size_t t = 0; t < 16; ++t)
        schedule[t] = bigEndianWord(block + (t * 4));
    for (std::size_t t = 16; t < 64; ++t)
    {
        const auto w15 = schedule[t - 15];
        const auto w2 = schedule[t - 2];
        const auto sigma0 = std::rotr(w15, 7) ^ std::rotr(w15, 18) ^ (w15 >> 3U);
        const auto sigma1 = std::rotr(w2, 17) ^ std::rotr(w2, 19) ^ (w2 >> 10U);
        schedule[t] = schedule[t - 16] + sigma0 + schedule[t - 7] + sigma1;
    }

    auto [a, b, c, d, e, f, g, h] = state;
    for (std::size_t t = 0; t < 64; ++t)
    {
        const auto bigSigma1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
        const auto choose = (e & f) ^ (~e & g);
        const auto temp1 = h + bigSigma1 + choose + roundConstants[t] + schedule[t];
        const auto bigSigma0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
        const auto majority = (a & b) ^ (a & c) ^ (b & c);
        const auto temp2 = bigSigma0 + majority;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

void Sha256::update(std::span<const std::byte> data) noexcept
{
    totalBytes += data.size();
    const auto* bytes = data.data();
    std::size_t remaining = data.size();
    if (buffered > 0)
    {
        const auto take = std::min(remaining, blockBytes - buffered);
        std::copy_n(bytes, take, buffer.begin() + static_cast<std::ptrdiff_t>(buffered));
        buffered += take;
        bytes += take;
        remaining -= take;
        if (buffered < blockBytes)
            return;
        compress(buffer.data());
        buffered = 0;
    }
    while (remaining >= blockBytes)
    {
        compress(bytes);
        bytes += blockBytes;
        remaining -= blockBytes;
    }
    std::copy_n(bytes, remaining, buffer.begin());
    buffered = remaining;
}

void Sha256::update(std::string_view text) noexcept
{
    update(std::as_bytes(std::span(text.data(), text.size())));
}

std::string Sha256::finishHex() noexcept
{
    // FIPS 180-4 §5.1.1: a 1 bit, zeros up to 56 bytes modulo 64, then the message length in bits, big-endian.
    const std::uint64_t bitLength = totalBytes * 8U;
    buffer[buffered++] = std::byte{0x80};
    if (buffered > blockBytes - lengthBytes)
    {
        std::fill(buffer.begin() + static_cast<std::ptrdiff_t>(buffered), buffer.end(), std::byte{0});
        compress(buffer.data());
        buffered = 0;
    }
    std::fill(buffer.begin() + static_cast<std::ptrdiff_t>(buffered),
              buffer.begin() + static_cast<std::ptrdiff_t>(blockBytes - lengthBytes), std::byte{0});
    for (std::size_t i = 0; i < lengthBytes; ++i)
        buffer[blockBytes - 1 - i] = static_cast<std::byte>(bitLength >> (8U * i));
    compress(buffer.data());

    constexpr std::string_view digits = "0123456789abcdef";
    std::string hex;
    hex.reserve(64);
    for (const auto word : state)
    {
        for (int shift = 28; shift >= 0; shift -= 4)
            hex.push_back(digits[(word >> static_cast<unsigned>(shift)) & 0xFU]);
    }
    reset();
    return hex;
}
} // namespace sideman::engine
