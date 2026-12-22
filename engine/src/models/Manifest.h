#pragma once

#include "common/Result.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sideman::engine
{
// One downloadable file of a model set: its name in the models folder, pinned URL, size and SHA-256.
struct ModelFile
{
    std::string name;
    std::string url;
    std::int64_t size = 0;
    std::string sha256; // 64 lowercase hexadecimal digits
};

// A model set (plan §8.7, §8.9): what the user sees is display_name (Core, Arranger, Performer, Sketch performer),
// never the set's or the files' names (plan §5.8).
struct ModelSet
{
    std::string id; // "ace-core"
    std::string displayName;
    std::string licence;
    std::vector<std::string> usedBy; // job types
    std::vector<ModelFile> files;

    [[nodiscard]] std::int64_t totalSize() const noexcept;
};

// engine/models/manifest.json (task P0.7): every file of every set at a pinned commit of the model repository.
struct Manifest
{
    std::string repository;
    std::string commit;
    std::vector<ModelSet> sets;

    // Parses and checks a manifest. It is refused (error "invalid_manifest", the message naming the problem) unless
    // it is complete: format 1, a 40-digit commit, at least one set, unique set IDs, known display names, and for
    // every file a plain name, the pinned HTTPS URL of that name at that commit, a positive size and a SHA-256.
    static Result<Manifest> parse(std::string_view text);

    // The manifest built into the engine.
    static const Result<Manifest>& embedded();

    [[nodiscard]] const ModelSet* find(std::string_view setId) const noexcept;
};

// The text of engine/models/manifest.json, embedded at build time.
std::string_view embeddedManifestText() noexcept;
} // namespace sideman::engine
