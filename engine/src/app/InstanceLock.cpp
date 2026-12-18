#include "app/InstanceLock.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace sideman::engine
{
Result<std::unique_ptr<InstanceLock>> InstanceLock::acquire(const juce::File& file)
{
    if (const auto created = file.getParentDirectory().createDirectory(); created.failed())
        return makeError("io_error", created.getErrorMessage().toStdString());

#if defined(_WIN32)
    // No sharing: a second process cannot open the file while this handle is open.
    HANDLE lockHandle = CreateFileW(file.getFullPathName().toWideCharPointer(), GENERIC_READ | GENERIC_WRITE, 0,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lockHandle == INVALID_HANDLE_VALUE)
    {
        const auto error = GetLastError();
        if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION)
            return makeError("already_running", "Another engine holds " + file.getFullPathName().toStdString());
        return makeError("io_error", "Cannot open " + file.getFullPathName().toStdString() + " (error "
                                         + std::to_string(error) + ")");
    }
    return std::unique_ptr<InstanceLock>(new InstanceLock(lockHandle));
#else
    const auto path = file.getFullPathName().toStdString();
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg): POSIX open
    const int descriptor = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (descriptor < 0)
    {
        // NOLINTNEXTLINE(concurrency-mt-unsafe): message only, read immediately
        return makeError("io_error", "Cannot open " + path + ": " + std::strerror(errno));
    }
    if (::flock(descriptor, LOCK_EX | LOCK_NB) != 0)
    {
        const int error = errno;
        ::close(descriptor);
        if (error == EWOULDBLOCK)
            return makeError("already_running", "Another engine holds " + path);
        // NOLINTNEXTLINE(concurrency-mt-unsafe): message only, read immediately
        return makeError("io_error", "Cannot lock " + path + ": " + std::strerror(error));
    }
    return std::unique_ptr<InstanceLock>(new InstanceLock(descriptor));
#endif
}

InstanceLock::~InstanceLock()
{
#if defined(_WIN32)
    CloseHandle(handle);
#else
    ::flock(handle, LOCK_UN);
    ::close(handle);
#endif
}
} // namespace sideman::engine
