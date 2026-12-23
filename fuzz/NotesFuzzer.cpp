// T10: a take's notes JSON (plan §8.10.6) read by the notes codec; a valid one is written again, and as MIDI and
// MusicXML, as the plugin does on a drag or an export.

#include "Midi.h"
#include "MusicXml.h"
#include "NotesJson.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char*>(data), size); // NOLINT: libFuzzer's bytes as text
    const auto notes = sideman::notation::notesFromJson(text);
    if (!notes.ok())
        return 0;
    if (!sideman::notation::notesFromJson(sideman::notation::toJson(notes.value())).ok())
        __builtin_trap();
    static_cast<void>(
        sideman::notation::writeMidi(notes.value(), {.quantised = true, .pitchBends = true, .takeNumber = 1}));
    static_cast<void>(
        sideman::notation::writeMidi(notes.value(), {.quantised = false, .pitchBends = true, .takeNumber = 2}));
    static_cast<void>(sideman::notation::writeMusicXml(
        notes.value(),
        {.instrumentName = "Bass", .takeNumber = 1, .software = "Sideman", .encodingDate = "2026-12-23"}));
    return 0;
}
