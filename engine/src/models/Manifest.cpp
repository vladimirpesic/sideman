#include "models/Manifest.h"

#include "common/Json.h"

#include <algorithm>
#include <array>
#include <set>

namespace sideman::engine
{
namespace
{
// The user-facing names of plan §5.8; nothing else may reach the UI.
constexpr std::array<std::string_view, 4> displayNames{"Core", "Arranger", "Performer", "Sketch performer"};

bool isLowerHex(std::string_view text, std::size_t length)
{
    return text.size() == length
           && std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool isNameCharacter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_'
           || c == '-';
}

// A file or set name that cannot leave its folder: [A-Za-z0-9][A-Za-z0-9._-]*.
bool isPlainName(std::string_view name)
{
    return !name.empty() && isNameCharacter(name.front()) && name.front() != '.' && name.front() != '_'
           && name.front() != '-' && std::ranges::all_of(name, isNameCharacter);
}

Error invalid(const std::string& problem)
{
    return makeError("invalid_manifest", "The model manifest is incomplete: " + problem + ".");
}

Result<ModelFile> parseFile(json::Value value, const Manifest& manifest, const std::string& setId)
{
    ModelFile file{.name = value["name"].asString().value_or(""),
                   .url = value["url"].asString().value_or(""),
                   .size = value["size"].asInt64().value_or(0),
                   .sha256 = value["sha256"].asString().value_or("")};
    const std::string where = "set " + setId + ", file " + (file.name.empty() ? "(unnamed)" : file.name);
    if (!isPlainName(file.name))
        return invalid(where + ": the name must be a plain file name");
    if (file.url != "https://huggingface.co/" + manifest.repository + "/resolve/" + manifest.commit + "/" + file.name)
        return invalid(where + ": the URL must name this file at the pinned commit over HTTPS");
    if (file.size <= 0)
        return invalid(where + ": the size must be positive");
    if (!isLowerHex(file.sha256, 64))
        return invalid(where + ": the SHA-256 must be 64 lowercase hexadecimal digits");
    return file;
}

Result<ModelSet> parseSet(json::Value value, const Manifest& manifest)
{
    ModelSet set{.id = value["id"].asString().value_or(""),
                 .displayName = value["display_name"].asString().value_or(""),
                 .licence = value["licence"].asString().value_or(""),
                 .usedBy = {},
                 .files = {}};
    if (!isPlainName(set.id))
        return invalid("a set has no valid id");
    if (std::ranges::find(displayNames, set.displayName) == displayNames.end())
        return invalid("set " + set.id + ": the display name must be Core, Arranger, Performer or Sketch performer");
    if (set.licence.empty())
        return invalid("set " + set.id + ": the licence is missing");
    const auto usedBy = value["used_by"];
    for (std::size_t i = 0; i < usedBy.size(); ++i)
    {
        if (auto job = usedBy.at(i).asString(); job && !job->empty())
            set.usedBy.push_back(std::move(*job));
    }
    if (set.usedBy.empty() || set.usedBy.size() != usedBy.size())
        return invalid("set " + set.id + ": used_by must list the job types that need it");
    const auto files = value["files"];
    if (!files.isArray() || files.size() == 0)
        return invalid("set " + set.id + ": it has no files");
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        auto file = parseFile(files.at(i), manifest, set.id);
        if (!file.ok())
            return file.error();
        set.files.push_back(std::move(file).value());
    }
    return set;
}
} // namespace

std::int64_t ModelSet::totalSize() const noexcept
{
    std::int64_t total = 0;
    for (const auto& file : files)
        total += file.size;
    return total;
}

Result<Manifest> Manifest::parse(std::string_view text)
{
    const auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("it is not valid JSON");
    const auto root = document.value().root();
    if (root["format"].asInt64() != 1)
        return invalid("format must be 1");
    Manifest manifest;
    manifest.repository = root["repository"].asString().value_or("");
    manifest.commit = root["commit"].asString().value_or("");
    const auto slash = manifest.repository.find('/');
    if (slash == std::string::npos || !isPlainName(manifest.repository.substr(0, slash))
        || !isPlainName(manifest.repository.substr(slash + 1)))
        return invalid("the repository must be <owner>/<name>");
    if (!isLowerHex(manifest.commit, 40))
        return invalid("the commit must be 40 lowercase hexadecimal digits");
    const auto sets = root["sets"];
    if (!sets.isArray() || sets.size() == 0)
        return invalid("it lists no sets");
    std::set<std::string, std::less<>> ids;
    for (std::size_t i = 0; i < sets.size(); ++i)
    {
        auto set = parseSet(sets.at(i), manifest);
        if (!set.ok())
            return set.error();
        if (!ids.insert(set.value().id).second)
            return invalid("set " + set.value().id + " is listed twice");
        manifest.sets.push_back(std::move(set).value());
    }
    return manifest;
}

const Result<Manifest>& Manifest::embedded()
{
    static const Result<Manifest> manifest = parse(embeddedManifestText());
    return manifest;
}

const ModelSet* Manifest::find(std::string_view setId) const noexcept
{
    const auto found = std::ranges::find(sets, setId, &ModelSet::id);
    return found == sets.end() ? nullptr : &*found;
}
} // namespace sideman::engine
