#include "app/KeyCommand.h"

#include "app/EngineApp.h"
#include "audio/KeyEstimator.h"
#include "audio/WavFile.h"
#include "jobs/GenerationRequest.h"

#include <iostream>

namespace sideman::engine
{
namespace
{
juce::File fileArgument(const juce::String& path)
{
    return juce::File::getCurrentWorkingDirectory().getChildFile(path);
}

// The value of "--name value" or "--name=value"; empty when absent.
juce::String valueOf(const juce::ArgumentList& arguments, const juce::String& name)
{
    for (int index = 0; index + 1 < arguments.size(); ++index)
    {
        if (arguments[index].text == name)
            return arguments[index + 1].text;
    }
    return arguments.getValueForOption(name);
}
} // namespace

int runEstimateKey(const juce::ArgumentList& arguments)
{
    const auto songPath = valueOf(arguments, "--estimate-key");
    if (songPath.isEmpty())
    {
        std::cerr << "--estimate-key needs a WAV file\n";
        return exitUsage;
    }
    const auto song = readWav(fileArgument(songPath));
    if (!song.ok())
    {
        std::cerr << song.error().message << '\n';
        return exitFailure;
    }
    std::vector<NoteEvent> notes;
    if (arguments.containsOption("--notes"))
    {
        const auto read = readNotesFile(fileArgument(valueOf(arguments, "--notes")));
        if (!read.ok())
        {
            std::cerr << read.error().message << '\n';
            return exitFailure;
        }
        notes = read.value();
    }
    KeyContext context;
    if (arguments.containsOption("--bpm"))
    {
        const auto bpm = valueOf(arguments, "--bpm").getDoubleValue();
        const auto metre = mapTimeSignature(valueOf(arguments, "--time-signature").toStdString());
        if (bpm <= 0.0 || !metre)
        {
            std::cerr << "--bpm needs a positive tempo and --time-signature a metre such as 4/4\n";
            return exitUsage;
        }
        const auto signature = valueOf(arguments, "--time-signature");
        const double numerator = signature.upToFirstOccurrenceOf("/", false, false).getDoubleValue();
        const double denominator = signature.fromFirstOccurrenceOf("/", false, false).getDoubleValue();
        context.bpm = bpm;
        context.quarterNotesPerBar = numerator * 4.0 / denominator;
    }
    KeyEstimatorSettings settings;
    if (arguments.containsOption("--profiles"))
    {
        const auto profiles = valueOf(arguments, "--profiles");
        if (profiles == "krumhansl-kessler")
            settings.profiles = notation::KeyProfileSet::krumhanslKessler;
        else if (profiles == "temperley")
            settings.profiles = notation::KeyProfileSet::temperley;
        else if (profiles == "albrecht-shanahan")
            settings.profiles = notation::KeyProfileSet::albrechtShanahan;
        else
        {
            std::cerr << "--profiles is krumhansl-kessler, temperley or albrecht-shanahan\n";
            return exitUsage;
        }
    }
    if (arguments.containsOption("--bass-weight"))
        settings.bassWeight = valueOf(arguments, "--bass-weight").getDoubleValue();
    if (arguments.containsOption("--threshold"))
        settings.threshold = valueOf(arguments, "--threshold").getDoubleValue();
    if (arguments.containsOption("--change-penalty"))
        settings.changePenalty = valueOf(arguments, "--change-penalty").getDoubleValue();
    std::cout << estimateKey(song.value(), notes, context, settings).toJson() << '\n';
    return exitSuccess;
}
} // namespace sideman::engine
