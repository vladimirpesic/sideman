#include <juce_core/juce_core.h>
#include <sideman/Product.h>

namespace
{
juce::String versionText()
{
    return juce::String(sideman::product::engineName) + " " + sideman::product::version + " (protocol "
           + juce::String(sideman::product::engineProtocol) + ")";
}

juce::String helpText()
{
    return versionText() + "\n" + sideman::product::copyright + "\n\nUsage: " + sideman::product::engineName
           + " [--version | --help]";
}
} // namespace

int main(int argc, char* argv[])
{
    juce::ConsoleApplication app;
    app.addVersionCommand("--version", versionText());
    app.addHelpCommand("--help|-h", helpText(), true);
    return app.findAndRunCommand(argc, argv);
}
