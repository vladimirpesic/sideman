#include "app/Log.h"

#include "common/Time.h"

#include <string>
#include <utility>

namespace sideman::engine
{
namespace
{
std::string_view levelName(Log::Level level) noexcept
{
    switch (level)
    {
    case Log::Level::info:
        return "INFO";
    case Log::Level::warning:
        return "WARN";
    case Log::Level::error:
        return "ERROR";
    }
    return "INFO";
}
} // namespace

Log::Log(juce::File directory, std::int64_t maxBytes, int keptFiles)
    : folder(std::move(directory))
    , limit(maxBytes)
    , kept(keptFiles)
{
}

juce::File Log::currentFile() const
{
    return folder.getChildFile("engine.log");
}

juce::File Log::rotatedFile(int index) const
{
    return folder.getChildFile("engine." + juce::String(index) + ".log");
}

Result<void> Log::openStream()
{
    stream = std::make_unique<juce::FileOutputStream>(currentFile());
    if (!stream->openedOk())
    {
        const auto message = stream->getStatus().getErrorMessage().toStdString();
        stream.reset();
        return makeError("io_error", "Cannot open " + currentFile().getFullPathName().toStdString() + ": " + message);
    }
    return {};
}

Result<void> Log::open()
{
    const std::scoped_lock lock(mutex);
    if (const auto created = folder.createDirectory(); created.failed())
        return makeError("io_error", created.getErrorMessage().toStdString());
    if (currentFile().getSize() >= limit)
        rotate();
    return openStream();
}

void Log::rotate()
{
    stream.reset();
    rotatedFile(kept - 1).deleteFile();
    for (int index = kept - 2; index >= 1; --index)
    {
        const auto source = rotatedFile(index);
        if (source.existsAsFile())
            source.moveFileTo(rotatedFile(index + 1));
    }
    if (kept > 1)
        currentFile().moveFileTo(rotatedFile(1));
    else
        currentFile().deleteFile();
}

void Log::write(Level level, std::string_view message)
{
    std::string line = iso8601Utc(std::chrono::system_clock::now());
    line += ' ';
    line += levelName(level);
    line += ' ';
    line += message;
    line += '\n';

    const std::scoped_lock lock(mutex);
    if (stream == nullptr)
        return;
    if (stream->getPosition() + static_cast<std::int64_t>(line.size()) > limit && stream->getPosition() > 0)
    {
        rotate();
        if (!openStream().ok())
            return;
    }
    stream->write(line.data(), line.size());
    stream->flush();
}
} // namespace sideman::engine
