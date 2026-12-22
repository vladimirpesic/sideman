#pragma once

#include "common/Result.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace sideman
{
// Looks up an environment variable; std::nullopt when it is not set.
using EnvironmentLookup = std::function<std::optional<std::string>(std::string_view name)>;

// The process environment.
EnvironmentLookup processEnvironment();

// Sideman's fixed per-user storage folders (plan §8.9). They are shown to the user, never asked for.
//
//   macOS:   models  ~/Library/Application Support/Sideman/Models
//            app data ~/Library/Application Support/Sideman, cache ~/Library/Caches/Sideman
//   Windows: models  %LOCALAPPDATA%\Sideman\Models
//            app data %LOCALAPPDATA%\Sideman, cache %LOCALAPPDATA%\Sideman\Cache
//   Linux:   models  $XDG_DATA_HOME/sideman/models
//            app data $XDG_DATA_HOME/sideman, cache $XDG_CACHE_HOME/sideman
//
// On Linux, XDG_DATA_HOME defaults to ~/.local/share and XDG_CACHE_HOME to ~/.cache; relative values are ignored, as
// the XDG Base Directory specification requires. SIDEMAN_MODELS_DIR (an absolute path) overrides the models folder.
struct StorageLocations
{
    juce::File models;
    juce::File appData;
    juce::File cache;

    // Resolves the folders for the current OS from `environment`. Nothing is created on disk.
    static Result<StorageLocations> resolve(const EnvironmentLookup& environment);

    // Engine discovery and lock files (plan §8.3).
    [[nodiscard]] juce::File engineDirectory() const;
    [[nodiscard]] juce::File discoveryFile(int protocol) const;
    [[nodiscard]] juce::File lockFile(int protocol) const;

    [[nodiscard]] juce::File logsDirectory() const;

    // Kept takes (<app data>/takes, plan §8.9) and exports (<app data>/exports): never cleaned up automatically.
    [[nodiscard]] juce::File keptTakesDirectory() const;
    [[nodiscard]] juce::File exportsDirectory() const;
};
} // namespace sideman
