// T10: a saved plugin state (plan §12) read by the state codec, and what can be recovered from it.

#include "common/StateCodec.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char*>(data), size); // NOLINT: libFuzzer's bytes as text
    if (const auto decoded = sideman::StateCodec::decode(text); decoded.ok())
    {
        // What decodes encodes again and reads back the same.
        const auto again = sideman::StateCodec::decode(sideman::StateCodec::encode(decoded.value().state));
        if (!again.ok() || !(again.value().state == decoded.value().state))
            __builtin_trap();
    }
    static_cast<void>(sideman::StateCodec::recover(text));
    return 0;
}
