// T10: a WAV file read by the engine's WAV reader (songs, takes, plan §8.5).

#include "audio/WavFile.h"

#include <cstddef>
#include <cstdint>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const auto bytes = std::as_bytes(std::span(data, size));
    if (const auto audio = sideman::engine::parseWav(bytes); audio.ok())
    {
        // A readable file has whole frames.
        if (audio.value().channels <= 0
            || audio.value().samples.size() % static_cast<std::size_t>(audio.value().channels) != 0)
            __builtin_trap();
    }
    return 0;
}
