// T1 tests of the file contract (task P2.4, plan §8.6, §8.9): the path guard against traversal and symbolic-link
// escapes, and the cache's layout and size-limited cleanup, on real files in a temporary folder.

#include "storage/CacheStore.h"
#include "storage/PathGuard.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
void write(const juce::File& file, std::size_t bytes = 16)
{
    REQUIRE(file.getParentDirectory().createDirectory());
    const std::string content(bytes, 'x');
    REQUIRE(file.replaceWithData(content.data(), content.size()));
}

std::string pathOf(const juce::File& file)
{
    return file.getFullPathName().toStdString();
}

// cache/, appdata/takes/, appdata/exports/ and outside/ in a temporary folder, with a guard over the first three.
struct Folders
{
    test::TemporaryFolder temporary;
    juce::File cache = temporary.path().getChildFile("cache");
    juce::File takes = temporary.path().getChildFile("appdata").getChildFile("takes");
    juce::File exports = temporary.path().getChildFile("appdata").getChildFile("exports");
    juce::File outside = temporary.path().getChildFile("outside");

    [[nodiscard]] PathGuard guard() const
    {
        auto created = PathGuard::create(cache, takes, exports);
        REQUIRE(created.ok());
        return std::move(created).value();
    }
};

std::string errorOf(const Result<PathGuard::Resolved>& result)
{
    return result.ok() ? std::string("ok") : result.error().code;
}

std::string errorOf(const Result<juce::File>& result)
{
    return result.ok() ? std::string("ok") : result.error().code;
}

// Gives everything in an entry the modification time `when` (an entry's files tell when it was last used).
void ageEntry(const juce::File& entry, juce::Time when)
{
    for (const auto& file : entry.findChildFiles(juce::File::findFiles, true))
        REQUIRE(file.setLastModificationTime(when));
    if (!entry.isDirectory())
        REQUIRE(entry.setLastModificationTime(when));
    else
        static_cast<void>(
            entry.setLastModificationTime(when)); // a link's time is its folder's; not settable on Windows
}

juce::Time hoursAgo(int hours)
{
    return juce::Time::getCurrentTime() - juce::RelativeTime::hours(hours);
}
} // namespace

TEST_CASE_METHOD(Folders, "Request paths must resolve to files inside the cache, kept takes or exports", "[storage]")
{
    const auto song = cache.getChildFile("inputs/a1/song.wav");
    const auto take = takes.getChildFile("project/take.wav");
    const auto exported = exports.getChildFile("bass.wav");
    const auto secret = outside.getChildFile("secret.wav");
    for (const auto& file : {song, take, exported, secret})
        write(file);
    const auto guard = this->guard();

    const auto resolved = guard.existingFile(pathOf(song));
    REQUIRE(resolved.ok());
    CHECK(resolved.value().root == PathGuard::Root::cache);
    CHECK(resolved.value().file.getFileName() == "song.wav");
    CHECK(guard.existingFile(pathOf(take)).value().root == PathGuard::Root::takes);
    CHECK(guard.existingFile(pathOf(exported)).value().root == PathGuard::Root::exports);

    const std::vector<std::pair<std::string, std::string>> cases{
        {pathOf(secret), "path_outside_allowed"},
        {pathOf(cache) + "/inputs/../../outside/secret.wav", "path_outside_allowed"}, // traversal
        {pathOf(temporary.path()) + "/cache/../outside/secret.wav", "path_outside_allowed"},
        {"inputs/a1/song.wav", "path_outside_allowed"}, // relative
        {"", "path_outside_allowed"},
        {pathOf(song).append(1, '\0').append("x"), "path_outside_allowed"},
        {pathOf(cache), "path_outside_allowed"}, // a root itself
        {pathOf(cache.getChildFile("inputs/a1/missing.wav")), "file_not_found"},
        {pathOf(cache.getChildFile("inputs/a1")), "file_not_found"}, // a folder
        {pathOf(outside.getChildFile("missing.wav")), "path_outside_allowed"},
    };
    for (const auto& [path, expected] : cases)
    {
        INFO(path);
        CHECK(errorOf(guard.existingFile(path)) == expected);
    }

    // A sibling whose name only starts like a root is outside it.
    const auto lookalike = temporary.path().getChildFile("cache-other/song.wav");
    write(lookalike);
    CHECK(errorOf(guard.existingFile(pathOf(lookalike))) == "path_outside_allowed");
}

TEST_CASE_METHOD(Folders, "Outputs go only inside the cache or beside a kept take", "[storage]")
{
    const auto guard = this->guard();
    REQUIRE(cache.getChildFile("results/job").createDirectory());
    REQUIRE(takes.getChildFile("project").createDirectory());
    write(cache.getChildFile("results/job/existing.wav"));

    CHECK(errorOf(guard.outputFile(pathOf(cache.getChildFile("results/job/take1.wav")))) == "ok");
    CHECK(errorOf(guard.outputFile(pathOf(cache.getChildFile("results/job/existing.wav")))) == "ok");
    CHECK(errorOf(guard.outputFile(pathOf(takes.getChildFile("project/take.notes.json")))) == "ok");
    CHECK(errorOf(guard.outputFile(pathOf(exports.getChildFile("bass.wav")))) == "path_outside_allowed");
    CHECK(errorOf(guard.outputFile(pathOf(cache.getChildFile("results/missing/take1.wav")))) == "path_outside_allowed");
    CHECK(errorOf(guard.outputFile(pathOf(cache) + "/results/job/..")) == "path_outside_allowed");
    CHECK(errorOf(guard.outputFile(pathOf(cache) + "/../outside.wav")) == "path_outside_allowed");
    CHECK(errorOf(guard.outputFile("results/job/take1.wav")) == "path_outside_allowed");
    REQUIRE(cache.getChildFile("results/job/folder").createDirectory());
    CHECK(errorOf(guard.outputFile(pathOf(cache.getChildFile("results/job/folder")))) == "path_outside_allowed");
}

#if !defined(_WIN32)
// Symbolic links need no privileges on macOS and Linux; Windows restricts them, so they are tested there only where
// the OS allows them for every user.
TEST_CASE_METHOD(Folders, "Symbolic links cannot lead a request out of the allowed roots", "[storage]")
{
    const auto secret = outside.getChildFile("secret.wav");
    const auto song = cache.getChildFile("inputs/a1/song.wav");
    write(secret);
    write(song);
    const auto guard = this->guard();

    const auto escape = cache.getChildFile("inputs/a1/escape.wav");
    REQUIRE(secret.createSymbolicLink(escape, true));
    CHECK(errorOf(guard.existingFile(pathOf(escape))) == "path_outside_allowed");
    const auto escapingFolder = cache.getChildFile("inputs/elsewhere");
    REQUIRE(outside.createSymbolicLink(escapingFolder, true));
    CHECK(errorOf(guard.existingFile(pathOf(escapingFolder) + "/secret.wav")) == "path_outside_allowed");

    // A link that stays inside the cache resolves to its target.
    const auto alias = cache.getChildFile("inputs/a1/alias.wav");
    REQUIRE(song.createSymbolicLink(alias, true));
    const auto resolved = guard.existingFile(pathOf(alias));
    REQUIRE(resolved.ok());
    CHECK(resolved.value().file.getFileName() == "song.wav");

    // The roots themselves may be reached through a link (as /var is on macOS).
    const auto linkedCache = temporary.path().getChildFile("linked-cache");
    REQUIRE(cache.createSymbolicLink(linkedCache, true));
    CHECK(errorOf(guard.existingFile(pathOf(linkedCache) + "/inputs/a1/song.wav")) == "ok");

    // Writing through a link (or into a linked folder) that points out is refused.
    REQUIRE(cache.getChildFile("results/job").createDirectory());
    REQUIRE(secret.createSymbolicLink(cache.getChildFile("results/job/take1.wav"), true));
    CHECK(errorOf(guard.outputFile(pathOf(cache.getChildFile("results/job/take1.wav")))) == "path_outside_allowed");
    CHECK(errorOf(guard.outputFile(pathOf(escapingFolder) + "/new.wav")) == "path_outside_allowed");
}
#endif

TEST_CASE("A path lies within a root only component by component", "[storage]")
{
    const auto root = PathGuard::toPath(
        juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("root").getFullPathName());
    CHECK(PathGuard::isWithin(root, root));
    CHECK(PathGuard::isWithin(root / "inputs" / "song.wav", root));
    CHECK_FALSE(PathGuard::isWithin(root.parent_path() / "root-other" / "song.wav", root));
    CHECK_FALSE(PathGuard::isWithin(root.parent_path(), root));
    const auto name = juce::String::fromUTF8("Pesmé ♪");
    CHECK(PathGuard::toFile(PathGuard::toPath(name)).getFileName() == name); // non-ASCII names survive
}

TEST_CASE("Cache entries have fixed places and ids cannot leave them", "[storage]")
{
    const test::TemporaryFolder temporary;
    const CacheStore cache(temporary.path(), {});
    CHECK(cache.inputsFolder() == temporary.path().getChildFile("inputs"));
    CHECK(cache.resultsFolder("job-1") == temporary.path().getChildFile("results/job-1"));
    CHECK(cache.analysisFolder("an-1") == temporary.path().getChildFile("analysis/an-1"));
    CHECK(cache.resultsFolder("../escape").getParentDirectory() == temporary.path().getChildFile("results"));
    CHECK(cache.resultsFolder("..").getParentDirectory() == temporary.path().getChildFile("results"));
    CHECK(cache.analysisFolder("a/b").getParentDirectory() == temporary.path().getChildFile("analysis"));
}

TEST_CASE("The cache drops its least recently used entries down to its limit", "[storage]")
{
    const test::TemporaryFolder temporary;
    const auto root = temporary.path().getChildFile("cache");
    const auto kept = root.getChildFile("results/kept-takes"); // protected, e.g. app data pointed at the cache
    const CacheStore cache(root, {kept});

    const auto oldest = root.getChildFile("inputs/oldest");
    const auto older = root.getChildFile("results/older");
    const auto old = root.getChildFile("analysis/old");
    const auto recent = root.getChildFile("results/recent");
    write(oldest.getChildFile("song.wav"), 1000);
    write(older.getChildFile("take1.wav"), 1000);
    write(old.getChildFile("latents.bin"), 1000);
    write(recent.getChildFile("take1.wav"), 1000);
    write(kept.getChildFile("take.wav"), 1000);
    ageEntry(oldest, hoursAgo(96));
    ageEntry(kept, hoursAgo(120));
    ageEntry(older, hoursAgo(72));
    ageEntry(old, hoursAgo(48));
    ageEntry(recent, hoursAgo(1));
    CHECK(cache.sizeBytes() == 5000);

    CHECK(cache.cleanUp(10'000).removedEntries == 0); // within the limit

    const auto first = cache.cleanUp(3500);
    CHECK(first.removedEntries == 2); // oldest, then older; the protected folder is skipped
    CHECK(first.removedBytes == 2000);
    CHECK(first.remainingBytes == 3000);
    CHECK_FALSE(oldest.exists());
    CHECK_FALSE(older.exists());
    CHECK(old.exists());
    CHECK(kept.exists());

    // Entries used within the last 24 hours stay, even above the limit; touching an entry marks it as used.
    cache.touch(old.getChildFile("latents.bin"));
    const auto second = cache.cleanUp(0);
    CHECK(second.removedEntries == 0);
    CHECK(second.remainingBytes == 3000);
    CHECK(old.exists());
    CHECK(recent.exists());
    CHECK(kept.exists());
}

#if !defined(_WIN32)
TEST_CASE("Cleaning the cache removes links in it but never what they point to", "[storage]")
{
    const test::TemporaryFolder temporary;
    const auto root = temporary.path().getChildFile("cache");
    const auto precious = temporary.path().getChildFile("precious");
    write(precious.getChildFile("project.wav"), 1000);
    REQUIRE(root.getChildFile("inputs").createDirectory());
    const auto link = root.getChildFile("inputs/link");
    REQUIRE(precious.createSymbolicLink(link, true));
    write(root.getChildFile("inputs/stray.wav"), 500); // a file directly in an entry folder is an entry too
    // The link (whose time is its target's) is the older entry, so it is reached before the limit is met.
    ageEntry(precious, hoursAgo(100));
    REQUIRE(root.getChildFile("inputs/stray.wav").setLastModificationTime(hoursAgo(99)));

    const CacheStore cache(root, {});
    CHECK(cache.sizeBytes() == 500); // a link's target does not count
    const auto cleanup = cache.cleanUp(0);
    CHECK(cleanup.removedEntries == 2);
    CHECK_FALSE(link.exists());
    CHECK_FALSE(link.isSymbolicLink());
    CHECK(precious.getChildFile("project.wav").existsAsFile());
}
#endif
