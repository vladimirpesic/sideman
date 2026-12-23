// T1 tests of the model manager (task P2.3, plan §8.6, §8.9): SHA-256, the manifest, and the model manager's file
// conditions, set statuses, verification records and background checks on real files in a temporary folder.

#include "common/Json.h"
#include "common/Sha256.h"
#include "http/Schemas.h"
#include "models/Manifest.h"
#include "models/ModelDownloads.h"
#include "models/ModelManager.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace sideman;
using namespace sideman::engine;

namespace
{
using namespace std::chrono_literals;

std::string sha256Of(std::string_view text)
{
    Sha256 hash;
    hash.update(text);
    return hash.finishHex();
}

constexpr const char* commit = "0123456789abcdef0123456789abcdef01234567";

std::string fileJson(const std::string& name, std::string_view content)
{
    return R"({"name":")" + name + R"(","url":"https://huggingface.co/owner/repo/resolve/)" + commit + "/" + name
           + R"(","size":)" + std::to_string(content.size()) + R"(,"sha256":")" + sha256Of(content) + R"("})";
}

constexpr std::string_view alphaContent = "alpha model bytes, a small real file";
constexpr std::string_view betaContent = "beta model bytes";

// A manifest of two small files: set-a holds alpha, set-ab holds alpha and beta.
Manifest smallManifest()
{
    const std::string text = R"({"format":1,"repository":"owner/repo","commit":")" + std::string(commit)
                             + R"(","sets":[)"
                               R"({"id":"set-a","display_name":"Core","licence":"MIT","used_by":["audio.analyze"],)"
                               R"("files":[)"
                             + fileJson("alpha.bin", alphaContent)
                             + R"(]},{"id":"set-ab","display_name":"Performer","licence":"MIT",)"
                               R"("used_by":["audio.generate"],"files":[)"
                             + fileJson("alpha.bin", alphaContent) + "," + fileJson("beta.bin", betaContent) + "]}]}";
    auto manifest = Manifest::parse(text);
    REQUIRE(manifest.ok());
    return std::move(manifest).value();
}

void write(const juce::File& file, std::string_view content)
{
    REQUIRE(file.getParentDirectory().createDirectory());
    REQUIRE(file.replaceWithData(content.data(), content.size()));
}

// Gives a rewritten file a modification time clearly after its previous one, as a later edit would.
void touchLater(const juce::File& file)
{
    REQUIRE(file.setLastModificationTime(file.getLastModificationTime() + juce::RelativeTime::seconds(5)));
}

const auto neverStop = []
{
    return false;
};

json::Document reportOf(ModelManager& models)
{
    const auto text = models.reportJson();
    auto document = json::Document::parse(text);
    REQUIRE(document.ok());
    const auto schema = embeddedSchema("models.json");
    REQUIRE(schema.ok());
    INFO(text);
    CHECK_FALSE(schema.value()->validate(document.value().root()).has_value());
    return std::move(document).value();
}

// The set entry of a report.
json::Value entryOf(const json::Document& report, std::string_view id)
{
    const auto sets = report.root()["sets"];
    for (std::size_t i = 0; i < sets.size(); ++i)
    {
        if (sets.at(i)["id"].asString() == id)
            return sets.at(i);
    }
    FAIL("no set " << id);
    return {};
}

void checkSet(const Manifest& manifest, const char* id, const char* displayName)
{
    INFO(id);
    const auto* set = manifest.find(id);
    REQUIRE(set != nullptr);
    CHECK(set->displayName == displayName);
    CHECK_FALSE(set->files.empty());
    CHECK(set->totalSize() > 100'000'000);
}

void checkRefused(const std::string& text, const std::string& reason)
{
    INFO(text);
    const auto parsed = Manifest::parse(text);
    REQUIRE_FALSE(parsed.ok());
    CHECK(parsed.error().code == "invalid_manifest");
    CHECK(parsed.error().message.find(reason) != std::string::npos);
}

// A temporary models folder for the small manifest, with its check records beside it.
struct ModelFolder
{
    test::TemporaryFolder temporary;
    juce::File folder = temporary.path().getChildFile("models");
    juce::File checks = temporary.path().getChildFile("model-checks.json");
    Manifest manifest = smallManifest();

    [[nodiscard]] const ModelSet& set(std::string_view id) const { return *manifest.find(id); }

    [[nodiscard]] const ModelFile& alpha() const { return set("set-a").files[0]; }

    [[nodiscard]] juce::File alphaFile() const { return folder.getChildFile("alpha.bin"); }
};

// alpha's condition and the status of set-a, its only file.
void expectAlpha(ModelManager& models, const ModelFolder& fixture, FileCondition condition, ModelStatus status)
{
    CHECK(models.condition(fixture.alpha()) == condition);
    CHECK(models.status(fixture.set("set-a")) == status);
}
} // namespace

TEST_CASE("SHA-256 matches the FIPS 180-4 and NIST test vectors", "[models]")
{
    CHECK(sha256Of("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Of("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")
          == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(sha256Of("abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrs"
                   "mnopqrstnopqrstu")
          == "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");
    CHECK(sha256Of(std::string(1'000'000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    // Lengths around the padding boundaries (56 and 64 bytes per block), from Python's hashlib.
    const std::vector<std::pair<std::size_t, const char*>> boundaries{
        {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {57, "f13b2d724659eb3bf47f2dd6af1accc87b81f09f59f2b75e5c0bed6589dfe8c6"},
        {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
        {119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb"},
        {120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c"}};
    for (const auto& [length, digest] : boundaries)
    {
        INFO(length);
        CHECK(sha256Of(std::string(length, 'a')) == digest);
    }
}

TEST_CASE("SHA-256 gives the same digest however the input is split", "[models]")
{
    const std::string message = "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopq"
                                "klmnopqrlmnopqrsmnopqrstnopqrstu";
    const auto whole = sha256Of(message);
    for (std::size_t split = 0; split <= message.size(); ++split)
    {
        Sha256 hash;
        hash.update(std::string_view(message).substr(0, split));
        hash.update(std::string_view(message).substr(split));
        CHECK(hash.length() == message.size());
        CHECK(hash.finishHex() == whole);
        CHECK(hash.length() == 0); // finishing starts over
        CHECK(hash.finishHex() == sha256Of(""));
    }
}

TEST_CASE("The embedded manifest is complete and lists every set of plan section 8.7", "[models]")
{
    const auto& manifest = Manifest::embedded();
    REQUIRE(manifest.ok());
    CHECK(manifest.value().repository == "Serveurperso/ACE-Step-1.5-GGUF");
    CHECK(manifest.value().commit.size() == 40);
    const std::vector<std::pair<const char*, const char*>> sets{{"ace-core", "Core"},
                                                                {"ace-lm-0.6B", "Arranger"},
                                                                {"ace-lm-1.7B", "Arranger"},
                                                                {"ace-dit-base-Q4_K_M", "Performer"},
                                                                {"ace-dit-base-Q8_0", "Performer"},
                                                                {"ace-dit-turbo-Q4_K_M", "Sketch performer"},
                                                                {"ace-dit-turbo-Q8_0", "Sketch performer"}};
    for (const auto& [id, displayName] : sets)
        checkSet(manifest.value(), id, displayName);
    const auto& vae = manifest.value().find("ace-core")->files.at(0);
    CHECK(vae.name == "vae-BF16.gguf");
    CHECK(vae.size == 337'420'928);
    CHECK(manifest.value().find("ace-unknown") == nullptr);
}

TEST_CASE("An incomplete manifest is refused with the reason", "[models]")
{
    const std::string file = fileJson("model.gguf", "content");
    const auto manifestWith = [&](const std::string& sets, int format = 1)
    {
        return R"({"format":)" + std::to_string(format) + R"(,"repository":"owner/repo","commit":")" + commit
               + R"(","sets":)" + sets + "}";
    };
    const auto set =
        [](const std::string& files, const std::string& id = "set-x", const std::string& displayName = "Core")
    {
        return R"({"id":")" + id + R"(","display_name":")" + displayName
               + R"(","licence":"MIT","used_by":["audio.analyze"],"files":)" + files + "}";
    };
    REQUIRE(Manifest::parse(manifestWith("[" + set("[" + file + "]") + "]")).ok());

    std::string badUrl = file;
    badUrl.replace(badUrl.find("https://"), 8, "http://");
    std::string otherName = file;
    otherName.replace(otherName.find(R"("name":"model.gguf")"), 19, R"("name":"other.gguf")");
    const std::string traversal = fileJson("../model.gguf", "content");
    std::string emptySize = file;
    emptySize.replace(emptySize.find(R"("size":7)"), 8, R"("size":0)");
    std::string shortHash = file;
    shortHash.erase(shortHash.find(R"("sha256":")") + 10, 2);

    const std::vector<std::pair<std::string, std::string>> cases{
        {"not json", "not valid JSON"},
        {manifestWith("[" + set("[" + file + "]") + "]", 2), "format must be 1"},
        {manifestWith("[]"), "lists no sets"},
        {manifestWith("[" + set("[]") + "]"), "it has no files"},
        {manifestWith("[" + set("[" + badUrl + "]") + "]"), "pinned commit over HTTPS"},
        {manifestWith("[" + set("[" + otherName + "]") + "]"), "pinned commit over HTTPS"},
        {manifestWith("[" + set("[" + traversal + "]") + "]"), "plain file name"},
        {manifestWith("[" + set("[" + emptySize + "]") + "]"), "size must be positive"},
        {manifestWith("[" + set("[" + shortHash + "]") + "]"), "SHA-256 must be 64"},
        {manifestWith("[" + set("[" + file + "]", "") + "]"), "no valid id"},
        {manifestWith("[" + set("[" + file + "]", "set-x", "Diffusion model") + "]"), "display name must be"},
        {manifestWith("[" + set("[" + file + "]", "twice") + "," + set("[" + file + "]", "twice") + "]"),
         "listed twice"},
    };
    for (const auto& [text, reason] : cases)
        checkRefused(text, reason);
}

TEST_CASE_METHOD(ModelFolder, "Absent and partly downloaded files leave their set missing", "[models]")
{
    ModelManager models(manifest, folder, checks);
    expectAlpha(models, *this, FileCondition::absent, ModelStatus::missing);
    CHECK(models.readyFile(alpha(), neverStop).error().code == "model_missing");

    write(folder.getChildFile("alpha.bin.part"), alphaContent.substr(0, 5));
    expectAlpha(models, *this, FileCondition::partial, ModelStatus::missing);
    CHECK(models.bytesOnDisk(set("set-a")) == 5);
    CHECK(models.readyFile(alpha(), neverStop).error().code == "model_missing");
}

TEST_CASE_METHOD(ModelFolder, "A present file is verified once and the result is kept while it is unchanged",
                 "[models]")
{
    write(alphaFile(), alphaContent);
    {
        ModelManager models(manifest, folder, checks);
        expectAlpha(models, *this, FileCondition::unverified, ModelStatus::verifying);
        const auto stopped = models.verify(alpha(), [] { return true; });
        CHECK(stopped.error().code == "cancelled");
        CHECK(models.condition(alpha()) == FileCondition::unverified);

        CHECK(models.verify(alpha(), neverStop).value() == FileCondition::ready);
        expectAlpha(models, *this, FileCondition::ready, ModelStatus::ready);
        CHECK(models.readyFile(alpha(), neverStop).value() == alphaFile());
        CHECK(models.status(set("set-ab")) == ModelStatus::missing); // it also needs beta, which is absent
    }
    // A new manager (a restarted engine) reads the record instead of hashing again.
    ModelManager models(manifest, folder, checks);
    expectAlpha(models, *this, FileCondition::ready, ModelStatus::ready);
}

TEST_CASE_METHOD(ModelFolder, "A damaged or truncated file makes its set corrupt", "[models]")
{
    ModelManager models(manifest, folder, checks);
    write(alphaFile(), alphaContent);
    REQUIRE(models.verify(alpha(), neverStop).value() == FileCondition::ready);

    std::string damaged(alphaContent);
    damaged[3] = 'X';
    write(alphaFile(), damaged);
    touchLater(alphaFile());
    expectAlpha(models, *this, FileCondition::unverified, ModelStatus::verifying);
    CHECK(models.verify(alpha(), neverStop).value() == FileCondition::corrupt);
    expectAlpha(models, *this, FileCondition::corrupt, ModelStatus::corrupt);
    CHECK(models.readyFile(alpha(), neverStop).error().code == "model_corrupt");

    write(alphaFile(), alphaContent.substr(0, 10));
    expectAlpha(models, *this, FileCondition::wrongSize, ModelStatus::corrupt);
    CHECK(models.readyFile(alpha(), neverStop).error().code == "model_corrupt");
}

TEST_CASE("The report lists every set with its status, sizes and the download working on it", "[models]")
{
    const test::TemporaryFolder temporary;
    const auto folder = temporary.path().getChildFile("models");
    const auto manifest = smallManifest();
    ModelManager models(manifest, folder, temporary.path().getChildFile("model-checks.json"));

    auto report = reportOf(models);
    CHECK(report.root()["folder"].asString() == folder.getFullPathName().toStdString());
    CHECK(report.root()["total_on_disk_bytes"].asInt64() == 0);
    CHECK(report.root()["free_bytes"].asInt64() > 0); // measured on the nearest existing parent folder
    CHECK(entryOf(report, "set-a")["status"].asString() == "missing");
    CHECK(entryOf(report, "set-a")["display_name"].asString() == "Core");
    CHECK(entryOf(report, "set-ab")["size_bytes"].asInt64()
          == static_cast<std::int64_t>(alphaContent.size() + betaContent.size()));
    CHECK(entryOf(report, "set-a")["download_job_id"].isNull());

    write(folder.getChildFile("alpha.bin"), alphaContent);
    write(folder.getChildFile("beta.bin.part"), betaContent.substr(0, 4));
    report = reportOf(models);
    // alpha belongs to both sets but is on disk once.
    CHECK(report.root()["total_on_disk_bytes"].asInt64() == static_cast<std::int64_t>(alphaContent.size() + 4));
    CHECK(entryOf(report, "set-ab")["on_disk_bytes"].asInt64() == static_cast<std::int64_t>(alphaContent.size() + 4));

    const std::string job = "0b6c3a52-7f0e-4b8c-9a51-2d3c4e5f6a7b";
    models.setDownloadActivity(job, {"set-ab"}, ModelStatus::paused);
    report = reportOf(models);
    CHECK(entryOf(report, "set-ab")["status"].asString() == "paused");
    CHECK(entryOf(report, "set-ab")["download_job_id"].asString() == job);
    CHECK(entryOf(report, "set-a")["download_job_id"].isNull());
    models.setDownloadActivity(job, {"set-ab"}, ModelStatus::downloading);
    CHECK(models.status(*manifest.find("set-ab")) == ModelStatus::downloading);
    models.endDownloadActivity(job);
    CHECK(models.status(*manifest.find("set-ab")) == ModelStatus::missing);
}

TEST_CASE("Files that appear unverified are checked in the background", "[models]")
{
    const test::TemporaryFolder temporary;
    const auto folder = temporary.path().getChildFile("models");
    const auto manifest = smallManifest();
    write(folder.getChildFile("alpha.bin"), alphaContent);
    write(folder.getChildFile("beta.bin"), betaContent);

    ModelManager models(manifest, folder, temporary.path().getChildFile("model-checks.json"));
    models.startVerifier();
    models.startVerifier(); // once only
    const auto& set = *manifest.find("set-ab");
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (models.status(set) != ModelStatus::ready && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(10ms);
    CHECK(models.status(set) == ModelStatus::ready);

    // A file that changes afterwards is checked again when the status is next asked for.
    std::string damaged(betaContent);
    damaged[0] = 'B';
    write(folder.getChildFile("beta.bin"), damaged);
    touchLater(folder.getChildFile("beta.bin"));
    const auto later = std::chrono::steady_clock::now() + 10s;
    while (models.status(set) != ModelStatus::corrupt && std::chrono::steady_clock::now() < later)
        std::this_thread::sleep_for(10ms);
    CHECK(models.status(set) == ModelStatus::corrupt);
}

TEST_CASE("Download requests name known sets, in order and without repeats", "[models]")
{
    const auto manifest = smallManifest();
    const auto parse = [](const char* text)
    {
        auto document = json::Document::parse(text);
        REQUIRE(document.ok());
        return std::move(document).value();
    };
    const auto ids = parse(R"(["set-ab","set-a","set-ab"])");
    const auto sets = resolveModelSets(manifest, ids.root());
    REQUIRE(sets.ok());
    REQUIRE(sets.value().size() == 2);
    CHECK(sets.value()[0]->id == "set-ab");
    CHECK(sets.value()[1]->id == "set-a");

    const auto unknown = parse(R"(["set-a","nope"])");
    CHECK(resolveModelSets(manifest, unknown.root()).error().code == "unknown_model_set");
    const auto empty = parse("[]");
    CHECK(resolveModelSets(manifest, empty.root()).error().code == "unknown_model_set");
}

TEST_CASE("The download job type runs on the download worker, can be paused and checks its params", "[models]")
{
    const auto manifest = smallManifest();
    const auto parse = [](const char* text)
    {
        auto document = json::Document::parse(text);
        REQUIRE(document.ok());
        return std::move(document).value();
    };

    const test::TemporaryFolder temporary;
    ModelManager models(manifest, temporary.path().getChildFile("models"),
                        temporary.path().getChildFile("model-checks.json"));
    const auto type = modelDownloadJobType(models);
    REQUIRE(type.ok());
    CHECK(type.value().name == "models.download");
    CHECK(type.value().worker == Worker::download);
    CHECK(type.value().pausable);
    const auto params = parse(R"({"sets":["ace-core"]})");
    CHECK_FALSE(type.value().params.validate(params.root()).has_value());
    const auto noSets = parse(R"({"sets":[]})");
    CHECK(type.value().params.validate(noSets.root()).has_value());
}
