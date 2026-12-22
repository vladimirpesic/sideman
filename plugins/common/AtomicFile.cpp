#include "common/AtomicFile.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace sideman
{
#if defined(_WIN32)
Result<void> writeFileAtomically(const juce::File& file, std::string_view content)
{
    const auto temporary = file.getSiblingFile(file.getFileName() + ".tmp-" + juce::String(GetCurrentProcessId()));
    {
        juce::FileOutputStream stream(temporary);
        if (!stream.openedOk())
            return makeError("io_error", "Cannot create " + temporary.getFullPathName().toStdString());
        stream.setPosition(0);
        stream.truncate();
        if (!stream.write(content.data(), content.size()))
            return makeError("io_error", "Cannot write " + temporary.getFullPathName().toStdString());
        stream.flush();
        if (stream.getStatus().failed())
            return makeError("io_error", stream.getStatus().getErrorMessage().toStdString());
    }
    if (MoveFileExW(temporary.getFullPathName().toWideCharPointer(), file.getFullPathName().toWideCharPointer(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
        == 0)
    {
        temporary.deleteFile();
        return makeError("io_error", "Cannot replace " + file.getFullPathName().toStdString());
    }
    return {};
}
#else
namespace
{
std::string systemError(const std::string& what)
{
    return what + ": " + std::strerror(errno); // NOLINT(concurrency-mt-unsafe): message only, read immediately
}
} // namespace

Result<void> writeFileAtomically(const juce::File& file, std::string_view content)
{
    const auto temporary = file.getSiblingFile(file.getFileName() + ".tmp-" + juce::String(getpid()));
    const auto temporaryPath = temporary.getFullPathName().toStdString();

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
    const int descriptor = ::open(temporaryPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (descriptor < 0)
        return makeError("io_error", systemError("Cannot create " + temporaryPath));

    // A pre-existing temporary file keeps its old mode with O_CREAT; enforce owner-only access either way.
    bool written = ::fchmod(descriptor, S_IRUSR | S_IWUSR) == 0;
    std::size_t offset = 0;
    while (written && offset < content.size())
    {
        const auto count = ::write(descriptor, content.data() + offset, content.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        written = count > 0;
        if (written)
            offset += static_cast<std::size_t>(count);
    }
    written = written && ::fsync(descriptor) == 0;
    const auto failure = systemError("Cannot write " + temporaryPath);
    const bool closed = ::close(descriptor) == 0;
    if (!written || !closed)
    {
        ::unlink(temporaryPath.c_str());
        return makeError("io_error", failure);
    }

    if (::rename(temporaryPath.c_str(), file.getFullPathName().toRawUTF8()) != 0)
    {
        const auto renameFailure = systemError("Cannot replace " + file.getFullPathName().toStdString());
        ::unlink(temporaryPath.c_str());
        return makeError("io_error", renameFailure);
    }
    return {};
}
#endif
} // namespace sideman
