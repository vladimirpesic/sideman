// What sideman-testhost's checks share: the test signal, the processing settings and the PASS/FAIL report.
#pragma once

#include <array>
#include <cstdint>
#include <iostream>
#include <string>

namespace sideman::testhost
{
inline constexpr double sampleRate = 48000.0;
inline constexpr int maximumBlockSize = 512;

// Block sizes that vary the way hosts vary them; every size is at most maximumBlockSize.
inline constexpr std::array<int, 6> blockSizes{maximumBlockSize, 1, 64, 511, 128, 333};

// Prints one PASS or FAIL line per check and counts the failures.
class Checks
{
public:
    void expect(bool condition, const std::string& what)
    {
        std::cout << (condition ? "PASS " : "FAIL ") << what << '\n';
        failures += condition ? 0 : 1;
    }

    [[nodiscard]] bool passed() const noexcept { return failures == 0; }

private:
    int failures = 0;
};

// Deterministic white noise in [-1, 1): every run feeds the plugin the same samples.
class Noise
{
public:
    explicit Noise(std::uint32_t seed)
        : state(seed)
    {
    }

    float next() noexcept
    {
        state = (state * 1664525U) + 1013904223U;
        return (static_cast<float>(state >> 8U) / static_cast<float>(1U << 23U)) - 1.0f;
    }

private:
    std::uint32_t state;
};
} // namespace sideman::testhost
