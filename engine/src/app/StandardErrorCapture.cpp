#include "app/StandardErrorCapture.h"

#include <array>
#include <cstdio>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace sideman::engine
{
namespace
{
constexpr int standardError = 2;

#if defined(_WIN32)
int duplicate(int descriptor)
{
    return ::_dup(descriptor);
}

int replace(int source, int target)
{
    return ::_dup2(source, target);
}

int closeDescriptor(int descriptor)
{
    return ::_close(descriptor);
}

int readDescriptor(int descriptor, char* buffer, unsigned size)
{
    return ::_read(descriptor, buffer, size);
}

bool openPipe(std::array<int, 2>& descriptors)
{
    return ::_pipe(descriptors.data(), 65536, _O_BINARY) == 0;
}

void pointStandardErrorHandle()
{
    // Code that writes through the Windows handle rather than the C runtime finds the pipe too.
    ::SetStdHandle(STD_ERROR_HANDLE, reinterpret_cast<HANDLE>(::_get_osfhandle(standardError)));
}
#else
int duplicate(int descriptor)
{
    return ::dup(descriptor);
}

int replace(int source, int target)
{
    return ::dup2(source, target);
}

int closeDescriptor(int descriptor)
{
    return ::close(descriptor);
}

ssize_t readDescriptor(int descriptor, char* buffer, std::size_t size)
{
    return ::read(descriptor, buffer, size);
}

bool openPipe(std::array<int, 2>& descriptors)
{
    return ::pipe(descriptors.data()) == 0;
}

void pointStandardErrorHandle() {}
#endif
} // namespace

std::string StandardErrorCapture::redacted(std::string_view line)
{
    constexpr std::string_view marker = "caption:";
    const auto at = line.find(marker);
    if (at == std::string_view::npos)
        return std::string(line);
    return std::string(line.substr(0, at + marker.size())) + " (not logged)";
}

StandardErrorCapture::StandardErrorCapture(Log& log)
    : target(log)
{
    std::array<int, 2> pipeEnds{-1, -1};
    if (!openPipe(pipeEnds))
        return;
    static_cast<void>(std::fflush(stderr));
    savedDescriptor = duplicate(standardError);
    if (savedDescriptor < 0 || replace(pipeEnds[1], standardError) < 0)
    {
        if (savedDescriptor >= 0)
            closeDescriptor(savedDescriptor);
        savedDescriptor = -1;
        closeDescriptor(pipeEnds[0]);
        closeDescriptor(pipeEnds[1]);
        return;
    }
    closeDescriptor(pipeEnds[1]); // standard error now holds the writing end
    pointStandardErrorHandle();
    reader = std::thread([this, readEnd = pipeEnds[0]] { readLoop(readEnd); });
}

StandardErrorCapture::~StandardErrorCapture()
{
    if (savedDescriptor < 0)
        return;
    static_cast<void>(std::fflush(stderr));
    // Restoring standard error closes the pipe's last writing end; the reader sees the end and stops.
    replace(savedDescriptor, standardError);
    pointStandardErrorHandle();
    closeDescriptor(savedDescriptor);
    reader.join();
}

void StandardErrorCapture::readLoop(int descriptor)
{
    std::array<char, 4096> buffer{};
    std::string pending;
    for (;;)
    {
        const auto count = readDescriptor(descriptor, buffer.data(), static_cast<unsigned>(buffer.size()));
        if (count <= 0)
            break;
        pending.append(buffer.data(), static_cast<std::size_t>(count));
        std::size_t newline = 0;
        while ((newline = pending.find('\n')) != std::string::npos)
        {
            auto line = std::string_view(pending).substr(0, newline);
            if (!line.empty() && line.back() == '\r')
                line.remove_suffix(1);
            if (!line.empty())
                target.info("compute: " + redacted(line));
            pending.erase(0, newline + 1);
        }
    }
    if (!pending.empty())
        target.info("compute: " + redacted(pending));
    closeDescriptor(descriptor);
}
} // namespace sideman::engine
