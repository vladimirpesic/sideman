#include "EngineChecks.h"

#include "common/EngineLauncher.h"

#include <sideman/Product.h>

#include <iostream>

namespace sideman::testhost
{
namespace
{
constexpr std::chrono::milliseconds pollInterval{100};
constexpr std::chrono::seconds startTimeout{30};
constexpr std::chrono::seconds stopTimeout{10};

// Prints what is known about an engine that did not report ready: the last discovery result and every folder and file
// in the app data folder, with the content of the engine's logs. The folder is temporary and gone when the test host
// exits.
void reportEngineStartFailure(const Error& lastResult, const StorageLocations& storage)
{
    std::cout << "  last discovery result: " << lastResult.code << ": " << lastResult.message << '\n';
    const auto entries = storage.appData.findChildFiles(juce::File::findFilesAndDirectories, true);
    if (entries.isEmpty())
        std::cout << "  " << storage.appData.getFullPathName() << " is empty or missing\n";
    for (const auto& file : entries)
    {
        std::cout << "  " << file.getRelativePathFrom(storage.appData) << (file.isDirectory() ? "/" : "") << '\n';
        if (file.getParentDirectory() == storage.logsDirectory())
        {
            juce::StringArray lines;
            file.readLines(lines);
            for (const auto& line : lines)
                if (line.isNotEmpty())
                    std::cout << "    " << line << '\n';
        }
    }
}
} // namespace

void checkEditorStartsEngine(const juce::File& engine, const StorageLocations& storage, const EditorControl& editor,
                             Checks& checks)
{
    checks.expect(engine.existsAsFile(), "the plugin package contains the engine");
    const EngineLauncher launcher(engine, storage, product::engineProtocol);
    checks.expect(!launcher.discover().ok(), "no engine runs before the editor opens");

    const bool opened = editor.open();
    checks.expect(opened, "the plugin has an editor");
    if (!opened)
        return;

    auto connection = launcher.discover();
    const auto deadline = std::chrono::steady_clock::now() + startTimeout;
    while (!connection.ok() && std::chrono::steady_clock::now() < deadline)
    {
        editor.wait(pollInterval);
        connection = launcher.discover();
    }
    checks.expect(connection.ok(), "opening the editor starts a healthy engine");
    if (!connection.ok())
    {
        reportEngineStartFailure(connection.error(), storage);
        editor.close();
        return;
    }
    checks.expect(connection.value().health.version == product::version, "the engine has the plugin's version");

    editor.close(); // closing the editor tells the plugin it is gone
    checks.expect(connection.value().client.shutdown().ok(), "the engine shuts down on request");
    // The engine stops listening first and removes its discovery file when it has finished shutting down.
    const auto discoveryFile = storage.discoveryFile(product::engineProtocol);
    const auto stopDeadline = std::chrono::steady_clock::now() + stopTimeout;
    while (discoveryFile.existsAsFile() && std::chrono::steady_clock::now() < stopDeadline)
        editor.wait(pollInterval);
    checks.expect(!discoveryFile.existsAsFile(), "the engine removed its discovery file");
}
} // namespace sideman::testhost
