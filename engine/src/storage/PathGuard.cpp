#include "storage/PathGuard.h"

#include <algorithm>
#include <array>
#include <system_error>
#include <utility>

namespace sideman::engine
{
namespace
{
Error outside(std::string_view path)
{
    return makeError("path_outside_allowed", "The path " + std::string(path)
                                                 + " is not inside Sideman's cache, kept takes or exports folders.");
}

// Components equal, ignoring case on Windows, whose file systems ignore it.
bool sameComponent(const std::filesystem::path& a, const std::filesystem::path& b)
{
#if defined(_WIN32)
    return juce::String(a.wstring().c_str()).equalsIgnoreCase(juce::String(b.wstring().c_str()));
#else
    return a == b;
#endif
}

// A request path as a std::filesystem path, or nothing when it is not an absolute path without NUL characters.
std::optional<std::filesystem::path> absoluteRequestPath(std::string_view path)
{
    if (path.empty() || path.find('\0') != std::string_view::npos)
        return std::nullopt;
    auto converted = PathGuard::toPath(juce::String::fromUTF8(path.data(), static_cast<int>(path.size())));
    if (!converted.is_absolute())
        return std::nullopt;
    return converted;
}
} // namespace

std::filesystem::path PathGuard::toPath(const juce::String& text)
{
#if defined(_WIN32)
    return {text.toWideCharPointer()};
#else
    return {text.toStdString()};
#endif
}

juce::File PathGuard::toFile(const std::filesystem::path& path)
{
#if defined(_WIN32)
    return {juce::String(path.wstring().c_str())};
#else
    return {juce::String::fromUTF8(path.c_str())};
#endif
}

bool PathGuard::isWithin(const std::filesystem::path& path, const std::filesystem::path& root)
{
    return std::ranges::mismatch(root, path, sameComponent).in1 == root.end();
}

PathGuard::PathGuard(std::filesystem::path cache, std::filesystem::path takes, std::filesystem::path exports)
    : cacheRoot(std::move(cache))
    , takesRoot(std::move(takes))
    , exportsRoot(std::move(exports))
{
}

Result<PathGuard> PathGuard::create(const juce::File& cache, const juce::File& takes, const juce::File& exports)
{
    std::array<std::filesystem::path, 3> roots;
    const std::array<const juce::File*, 3> folders{&cache, &takes, &exports};
    for (std::size_t i = 0; i < folders.size(); ++i)
    {
        const auto name = folders[i]->getFullPathName().toStdString();
        if (!folders[i]->createDirectory())
            return makeError("io_error", "Cannot create " + name);
        std::error_code error;
        roots[i] = std::filesystem::canonical(toPath(folders[i]->getFullPathName()), error);
        if (error)
            return makeError("io_error", "Cannot resolve " + name + ": " + error.message());
    }
    return PathGuard(std::move(roots[0]), std::move(roots[1]), std::move(roots[2]));
}

const std::filesystem::path& PathGuard::root(Root which) const noexcept
{
    switch (which)
    {
    case Root::takes:
        return takesRoot;
    case Root::exports:
        return exportsRoot;
    case Root::cache:
        break;
    }
    return cacheRoot;
}

std::optional<PathGuard::Root> PathGuard::rootOf(const std::filesystem::path& canonical) const
{
    for (const auto which : {Root::cache, Root::takes, Root::exports})
    {
        if (isWithin(canonical, root(which)))
            return which;
    }
    return std::nullopt;
}

Result<PathGuard::Resolved> PathGuard::existingFile(std::string_view path) const
{
    const auto requested = absoluteRequestPath(path);
    if (!requested)
        return outside(path);
    std::error_code error;
    const auto canonical = std::filesystem::canonical(*requested, error);
    if (error)
    {
        // Say "not found" only for a path that would lie inside a root; anything else is outside.
        const auto lexical = std::filesystem::weakly_canonical(*requested, error);
        if (!error && rootOf(lexical))
            return makeError("file_not_found", "There is no file " + std::string(path) + ".");
        return outside(path);
    }
    const auto which = rootOf(canonical);
    if (!which || canonical == root(*which))
        return outside(path);
    if (!std::filesystem::is_regular_file(canonical, error))
        return makeError("file_not_found", "There is no file " + std::string(path) + ".");
    return Resolved{.file = toFile(canonical), .root = *which};
}

Result<juce::File> PathGuard::outputFile(std::string_view path) const
{
    const auto requested = absoluteRequestPath(path);
    if (!requested || !requested->has_filename() || requested->filename() == ".." || requested->filename() == ".")
        return outside(path);
    std::error_code error;
    const auto folder = std::filesystem::canonical(requested->parent_path(), error);
    if (error)
        return outside(path);
    const auto which = rootOf(folder);
    if (!which || *which == Root::exports)
        return outside(path);
    const auto target = folder / requested->filename();
    if (std::filesystem::exists(std::filesystem::symlink_status(target, error)))
    {
        // Writing would follow a link or replace a folder; only a regular file inside the same root is replaced.
        const auto resolved = std::filesystem::canonical(target, error);
        if (error || std::filesystem::is_symlink(std::filesystem::symlink_status(target, error))
            || !std::filesystem::is_regular_file(resolved, error) || !isWithin(resolved, root(*which)))
            return outside(path);
    }
    return toFile(target);
}
} // namespace sideman::engine
