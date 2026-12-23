#include "app/Backends.h"
#include "app/EngineApp.h"
#include "app/KeyCommand.h"
#include "system/Hardware.h"

#include <juce_core/juce_core.h>
#include <sideman/Product.h>

#include <chrono>
#include <iostream>
#include <optional>
#include <string>

namespace
{
constexpr int minIdleTimeoutSeconds = 1;
constexpr int maxIdleTimeoutSeconds = 24 * 60 * 60;

std::string versionText()
{
    return std::string(sideman::product::engineName) + " " + sideman::product::version + " (protocol "
           + std::to_string(sideman::product::engineProtocol) + ")";
}

std::string helpText()
{
    const std::string name = sideman::product::engineName;
    return versionText() + "\n" + sideman::product::copyright + "\n\n" + "Usage: " + name
           + " [--idle-timeout <seconds>] [--study] | --probe | --estimate-key <wav> [options] | --version | --help\n\n"
             "Runs the Sideman sound engine. Plugin instances start it on demand and find it through the discovery\n"
             "file in the per-user application data folder.\n\n"
             "  --idle-timeout <seconds>  stop after this many seconds without requests or jobs\n"
             "                            (default: the engine's settings, 600 unless changed)\n"
             "  --study                   accept the study settings of audio.generate (generation settings study,\n"
             "                            tools/prompts/evaluate.py); never used by the plugin\n"
             "  --probe                   print what the engine finds on this computer as JSON and exit\n"
             "  --estimate-key <wav>      print the song's key as JSON and exit; options: --notes <json> (MIDI "
             "notes),\n"
             "                            --bpm <n> --time-signature <n/d> (bars for the key timeline); for the key\n"
             "                            evaluation: --profiles <set> --bass-weight <w> --threshold <t>\n"
             "                            --change-penalty <p>\n"
             "  --version                 print the version and exit\n"
             "  --help, -h                print this help and exit\n";
}

// Parses the run options; std::nullopt (after printing the reason) when the arguments are not valid.
std::optional<sideman::engine::EngineOptions> parseOptions(const juce::ArgumentList& arguments)
{
    sideman::engine::EngineOptions options;
    for (int index = 0; index < arguments.size(); ++index)
    {
        const auto argument = arguments[index].text;
        if (argument == "--idle-timeout" && index + 1 < arguments.size())
        {
            const auto value = arguments[++index].text;
            const int seconds = value.getIntValue();
            if (!value.containsOnly("0123456789") || seconds < minIdleTimeoutSeconds || seconds > maxIdleTimeoutSeconds)
            {
                std::cerr << "--idle-timeout must be a whole number of seconds from " << minIdleTimeoutSeconds << " to "
                          << maxIdleTimeoutSeconds << '\n';
                return std::nullopt;
            }
            options.idleTimeout = std::chrono::seconds(seconds);
        }
        else if (argument == "--study")
        {
            options.study = true;
        }
        else
        {
            std::cerr << "Unknown argument: " << argument << "\n\n" << helpText();
            return std::nullopt;
        }
    }
    return options;
}
} // namespace

int main(int argc, char* argv[])
{
    const juce::ArgumentList arguments(argc, argv);
    if (arguments.containsOption("--version"))
    {
        std::cout << versionText() << '\n';
        return sideman::engine::exitSuccess;
    }
    if (arguments.containsOption("--help|-h"))
    {
        std::cout << helpText();
        return sideman::engine::exitSuccess;
    }
    if (arguments.containsOption("--probe"))
    {
        // The compute backends live beside the executable (plan §9.4); their messages go to standard error.
        sideman::engine::loadComputeBackends(
            juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory());
        std::cout << sideman::engine::toJson(sideman::engine::probeHardware()) << '\n';
        return sideman::engine::exitSuccess;
    }
    if (arguments.containsOption("--estimate-key"))
        return sideman::engine::runEstimateKey(arguments);
    const auto options = parseOptions(arguments);
    if (!options.has_value())
        return sideman::engine::exitUsage;
    return sideman::engine::runEngine(*options);
}
