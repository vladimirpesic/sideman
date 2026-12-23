#pragma once

#include "Notes.h"
#include "common/Result.h"

#include <string>
#include <string_view>

namespace sideman::notation
{
// The notes JSON of a take (plan §8.10.6, engine/src/http/schemas/notes.schema.json), written by the engine beside the
// take and read by the plugin for the preview, MIDI and MusicXML.
std::string toJson(const Notes& notes);

// Error "notes_invalid" for anything that is not a version-1 notes document.
Result<Notes> notesFromJson(std::string_view text);
} // namespace sideman::notation
