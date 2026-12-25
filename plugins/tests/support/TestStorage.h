#pragma once

#include "common/StorageLocations.h"

#include <juce_core/juce_core.h>

#include <cstdlib>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sideman::test
{
// A uniquely named folder under the system temporary folder, deleted with everything in it at the end of the scope.
class TemporaryFolder
{
public:
    TemporaryFolder()
        : folder(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getNonexistentChildFile("sideman-test-" + juce::Uuid().toString(), {}, false))
    {
        if (folder.createDirectory().failed())
            throw std::runtime_error("cannot create " + folder.getFullPathName().toStdString());
    }

    ~TemporaryFolder() { folder.deleteRecursively(); }

    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;
    TemporaryFolder(TemporaryFolder&&) = delete;
    TemporaryFolder& operator=(TemporaryFolder&&) = delete;

    [[nodiscard]] const juce::File& path() const noexcept { return folder; }

private:
    juce::File folder;
};

// The models of real-model tests: SIDEMAN_TEST_MODELS_DIR, else Sideman's own models folder, with the engine's record
// of their checks (model-checks.json). Found before a ScopedTestStorage moves the folders; its useModels() then lets a
// test engine start from the checks the developer's engine made of the same files instead of hashing several gigabytes
// before its first job (each entry names its file's path, size and date, so a changed file is checked again).
struct DeveloperModels
{
    juce::File folder;
    juce::File checks;

    [[nodiscard]] static DeveloperModels find()
    {
        auto locations = StorageLocations::resolve(processEnvironment());
        if (!locations.ok())
            throw std::runtime_error(locations.error().message);
        auto checks = locations.value().appData.getChildFile("model-checks.json");
        if (const auto configured = processEnvironment()("SIDEMAN_TEST_MODELS_DIR"))
            return {.folder = juce::File(juce::String(*configured)), .checks = std::move(checks)};
        return {.folder = locations.value().models, .checks = std::move(checks)};
    }
};

// Points this process's per-user storage folders (plan §8.9) at a temporary folder for the lifetime of the object, by
// setting the environment variables the current OS uses; child processes such as the engine inherit them. The
// previous values are restored afterwards.
class ScopedTestStorage
{
public:
    ScopedTestStorage()
    {
#if defined(_WIN32)
        set("LOCALAPPDATA", root.path().getChildFile("LocalAppData"));
#elif defined(__APPLE__)
        set("HOME", root.path().getChildFile("home"));
#else
        set("XDG_DATA_HOME", root.path().getChildFile("data"));
        set("XDG_CACHE_HOME", root.path().getChildFile("cache"));
#endif
        unset("SIDEMAN_MODELS_DIR");
        auto resolved = StorageLocations::resolve(processEnvironment());
        if (!resolved.ok())
            throw std::runtime_error(resolved.error().message);
        storage = std::move(resolved).value();
    }

    ~ScopedTestStorage()
    {
        for (const auto& [name, value] : std::ranges::reverse_view(saved))
            apply(name, value);
    }

    ScopedTestStorage(const ScopedTestStorage&) = delete;
    ScopedTestStorage& operator=(const ScopedTestStorage&) = delete;
    ScopedTestStorage(ScopedTestStorage&&) = delete;
    ScopedTestStorage& operator=(ScopedTestStorage&&) = delete;

    [[nodiscard]] const StorageLocations& locations() const noexcept { return storage; }

    // The developer's models for the engines this scope starts, with their checks (see DeveloperModels).
    void useModels(const DeveloperModels& models)
    {
        setVariable("SIDEMAN_MODELS_DIR", models.folder.getFullPathName().toStdString());
        if (!models.checks.existsAsFile())
            return;
        const auto target = storage.appData.getChildFile("model-checks.json");
        if (target.getParentDirectory().createDirectory().failed() || !models.checks.copyFileTo(target))
            throw std::runtime_error("cannot copy " + models.checks.getFullPathName().toStdString());
    }

    // Sets an environment variable for the rest of the scope (also seen by child processes); restored afterwards.
    void setVariable(const std::string& name, const std::string& value)
    {
        remember(name);
        apply(name, value);
    }

private:
    void set(const std::string& name, const juce::File& value)
    {
        remember(name);
        apply(name, value.getFullPathName().toStdString());
    }

    void unset(const std::string& name)
    {
        remember(name);
        apply(name, std::nullopt);
    }

    void remember(const std::string& name) { saved.emplace_back(name, processEnvironment()(name)); }

    static void apply(const std::string& name, const std::optional<std::string>& value)
    {
#if defined(_WIN32)
        _putenv_s(name.c_str(), value.value_or("").c_str());
#else
        if (value.has_value())
            ::setenv(name.c_str(), value->c_str(), 1); // NOLINT(concurrency-mt-unsafe): tests set it before threads
        else
            ::unsetenv(name.c_str()); // NOLINT(concurrency-mt-unsafe): tests set it before threads
#endif
    }

    TemporaryFolder root;
    std::vector<std::pair<std::string, std::optional<std::string>>> saved;
    StorageLocations storage;
};
} // namespace sideman::test
