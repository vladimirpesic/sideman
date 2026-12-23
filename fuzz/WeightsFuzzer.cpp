// T10: a transcriber weights file (plan §8.10.3) read by the weights reader.

#include "transcribe/Weights.h"

#include <cstddef>
#include <cstdint>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    static_cast<void>(sideman::engine::transcribe::parseWeights(std::as_bytes(std::span(data, size))));
    return 0;
}
