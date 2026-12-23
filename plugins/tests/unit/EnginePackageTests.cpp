#include "common/EngineLauncher.h"

#include "TestStorage.h"

#include <catch2/catch_test_macros.hpp>
#include <sideman/Product.h>

namespace
{
juce::File engineUnder(const juce::File& resourcesParent)
{
    return resourcesParent.getChildFile("Resources")
        .getChildFile("engine")
        .getChildFile(sideman::product::enginePlatformFolder)
        .getChildFile(sideman::product::engineExecutableName);
}
} // namespace

TEST_CASE("Bundles keep the engine in Contents/Resources", "[package]")
{
    const sideman::test::TemporaryFolder folder;
    const auto& root = folder.path();

    // VST3 on Linux and Windows, and VST3, AU and CLAP bundles on macOS.
    for (const auto* binary : {"Sideman.vst3/Contents/x86_64-linux/Sideman.so",
                               "Sideman.vst3/Contents/x86_64-win/Sideman.vst3", "Sideman.vst3/Contents/MacOS/Sideman",
                               "Sideman.component/Contents/MacOS/Sideman", "Sideman.clap/Contents/MacOS/Sideman"})
    {
        const auto pluginBinary = root.getChildFile(binary);
        CHECK(sideman::engineInPluginPackage(pluginBinary)
              == engineUnder(pluginBinary.getParentDirectory().getParentDirectory()));
    }
}

TEST_CASE("A single-file CLAP keeps the engine in Resources beside it", "[package]")
{
    const sideman::test::TemporaryFolder folder;
    const auto clapFolder = folder.path().getChildFile("CLAP").getChildFile("Sideman");
    CHECK(sideman::engineInPluginPackage(clapFolder.getChildFile("Sideman.clap")) == engineUnder(clapFolder));
}

TEST_CASE("The licence notices and the user documents sit in Resources beside the engine", "[package]")
{
    const sideman::test::TemporaryFolder folder;
    const auto bundle = folder.path().getChildFile("Sideman.vst3/Contents/x86_64-linux/Sideman.so");
    const auto resources = folder.path().getChildFile("Sideman.vst3/Contents/Resources");
    CHECK(sideman::noticesInPluginPackage(bundle) == resources.getChildFile("licenses/THIRD_PARTY_NOTICES.md"));
    CHECK(sideman::documentInPluginPackage(bundle, "USER_GUIDE.md") == resources.getChildFile("docs/USER_GUIDE.md"));
    const auto clapFolder = folder.path().getChildFile("CLAP").getChildFile("Sideman");
    CHECK(sideman::documentInPluginPackage(clapFolder.getChildFile("Sideman.clap"), "DAW_SETUP.md")
          == clapFolder.getChildFile("Resources/docs/DAW_SETUP.md"));
}
