#include "common/StorageLocations.h"

#include <sideman/Product.h>

#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace sideman
{
namespace
{
#if defined(_WIN32)
std::optional<std::string> readEnvironmentVariable(std::string_view name)
{
    const juce::String nameText(std::string{name});
    const auto* wideName = nameText.toWideCharPointer();
    const DWORD length = GetEnvironmentVariableW(wideName, nullptr, 0);
    if (length == 0)
        return std::nullopt;
    std::wstring buffer(length, L'\0');
    const DWORD written = GetEnvironmentVariableW(wideName, buffer.data(), length);
    if (written == 0 || written >= length)
        return std::nullopt;
    buffer.resize(written);
    return juce::String(buffer.c_str()).toStdString();
}
#else
std::optional<std::string> readEnvironmentVariable(std::string_view name)
{
    // getenv is not thread-safe against concurrent setenv; Sideman never modifies its own environment.
    const char* value = std::getenv(std::string(name).c_str()); // NOLINT(concurrency-mt-unsafe)
    if (value == nullptr)
        return std::nullopt;
    return std::string(value);
}
#endif

// A non-empty, absolute path from `environment`, or std::nullopt.
std::optional<juce::File> absolutePathFrom(const EnvironmentLookup& environment, std::string_view name)
{
    const auto value = environment(name);
    if (!value.has_value() || value->empty())
        return std::nullopt;
    const juce::String path(*value);
    if (!juce::File::isAbsolutePath(path))
        return std::nullopt;
    return juce::File(path);
}
} // namespace

EnvironmentLookup processEnvironment()
{
    return readEnvironmentVariable;
}

Result<StorageLocations> StorageLocations::resolve(const EnvironmentLookup& environment)
{
    StorageLocations locations;

#if defined(__APPLE__)
    const auto home = absolutePathFrom(environment, "HOME");
    if (!home.has_value())
        return makeError("no_home_directory", "HOME is not set to an absolute path");
    const auto support = home->getChildFile("Library/Application Support").getChildFile(product::dataFolderName);
    locations.appData = support;
    locations.models = support.getChildFile("Models");
    locations.cache = home->getChildFile("Library/Caches").getChildFile(product::dataFolderName);
#elif defined(_WIN32)
    const auto localAppData = absolutePathFrom(environment, "LOCALAPPDATA");
    if (!localAppData.has_value())
        return makeError("no_home_directory", "LOCALAPPDATA is not set to an absolute path");
    locations.appData = localAppData->getChildFile(product::dataFolderName);
    locations.models = locations.appData.getChildFile("Models");
    locations.cache = locations.appData.getChildFile("Cache");
#elif defined(__linux__) || defined(__FreeBSD__)
    const auto home = absolutePathFrom(environment, "HOME");
    const auto dataHome = absolutePathFrom(environment, "XDG_DATA_HOME");
    const auto cacheHome = absolutePathFrom(environment, "XDG_CACHE_HOME");
    if (!home.has_value() && (!dataHome.has_value() || !cacheHome.has_value()))
        return makeError("no_home_directory", "HOME is not set to an absolute path");
    const auto dataRoot = dataHome.value_or(home.value_or(juce::File()).getChildFile(".local/share"));
    const auto cacheRoot = cacheHome.value_or(home.value_or(juce::File()).getChildFile(".cache"));
    locations.appData = dataRoot.getChildFile(product::dataFolderNameLinux);
    locations.models = locations.appData.getChildFile("models");
    locations.cache = cacheRoot.getChildFile(product::dataFolderNameLinux);
#else
#error "Unsupported platform"
#endif

    if (const auto override = environment("SIDEMAN_MODELS_DIR"); override.has_value() && !override->empty())
    {
        const juce::String path(*override);
        if (!juce::File::isAbsolutePath(path))
            return makeError("invalid_models_dir", "SIDEMAN_MODELS_DIR must be an absolute path: " + *override);
        locations.models = juce::File(path);
    }

    return locations;
}

juce::File StorageLocations::engineDirectory() const
{
    return appData.getChildFile("engine");
}

juce::File StorageLocations::discoveryFile(int protocol) const
{
    return engineDirectory().getChildFile("engine-p" + juce::String(protocol) + ".json");
}

juce::File StorageLocations::lockFile(int protocol) const
{
    return engineDirectory().getChildFile("engine-p" + juce::String(protocol) + ".lock");
}

juce::File StorageLocations::logsDirectory() const
{
    return appData.getChildFile("logs");
}

juce::File StorageLocations::keptTakesDirectory() const
{
    return appData.getChildFile("takes");
}

juce::File StorageLocations::exportsDirectory() const
{
    return appData.getChildFile("exports");
}
} // namespace sideman
