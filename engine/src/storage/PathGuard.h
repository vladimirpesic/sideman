#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <filesystem>
#include <optional>
#include <string_view>

namespace sideman::engine
{
// The file contract of plan §8.6 (.claude/rules/engine.md): every path in a request is canonicalised (symlinks
// resolved) and must lie inside one of the allowed roots, <cache>, <app data>/takes (kept takes) or
// <app data>/exports; jobs write only inside <cache> or beside an input take in <app data>/takes.
class PathGuard
{
public:
    enum class Root
    {
        cache,
        takes,
        exports,
    };

    struct Resolved
    {
        juce::File file; // canonical
        Root root;
    };

    // Creates the roots when they are missing and canonicalises them (a root may itself lie below a symbolic link,
    // as /var does on macOS); error "io_error" when one cannot be created.
    static Result<PathGuard> create(const juce::File& cache, const juce::File& takes, const juce::File& exports);

    // An existing regular file named by a request. Errors: "path_outside_allowed" for a relative path, a path that
    // resolves outside every root (also through "..", or a symbolic link pointing out), or one that names a root
    // itself; "file_not_found" for a path inside a root that does not name an existing regular file.
    [[nodiscard]] Result<Resolved> existingFile(std::string_view path) const;

    // Whether a job may write `path` (which need not exist yet): its folder must exist and lie inside <cache> or
    // <app data>/takes (where a job writes beside its input take), and an existing file there must be a regular file
    // that resolves inside the same root. Error "path_outside_allowed" otherwise.
    [[nodiscard]] Result<juce::File> outputFile(std::string_view path) const;

    [[nodiscard]] const std::filesystem::path& root(Root which) const noexcept;

    // Whether a canonical path is `root` or lies inside it (component-wise; case-insensitive on Windows).
    [[nodiscard]] static bool isWithin(const std::filesystem::path& path, const std::filesystem::path& root);

    // Conversions that keep non-ASCII names intact on every OS.
    [[nodiscard]] static std::filesystem::path toPath(const juce::String& text);
    [[nodiscard]] static juce::File toFile(const std::filesystem::path& path);

private:
    PathGuard(std::filesystem::path cache, std::filesystem::path takes, std::filesystem::path exports);

    // The root that contains a canonical path, if any.
    [[nodiscard]] std::optional<Root> rootOf(const std::filesystem::path& canonical) const;

    std::filesystem::path cacheRoot;
    std::filesystem::path takesRoot;
    std::filesystem::path exportsRoot;
};
} // namespace sideman::engine
