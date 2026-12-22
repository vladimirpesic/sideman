#include "models/Downloader.h"

#include "models/Sha256.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace sideman::engine
{
namespace
{
constexpr int connectTimeoutMs = 30'000; // also the time a stalled transfer may take before it counts as failed
constexpr int maxRedirects = 8;          // the pinned URLs redirect to the storage servers
constexpr int maxFailuresInARow = 5;     // attempts without a single received byte
constexpr std::size_t chunkBytes = std::size_t{1} << 20;
constexpr auto pollInterval = std::chrono::milliseconds(100);

Error cancelledError()
{
    return makeError("cancelled", "The download was cancelled.");
}

// Aborts a blocking read of `stream` when the job is cancelled or paused, so both take effect within a moment even
// on a stalled connection.
class StreamWatch
{
public:
    StreamWatch(juce::WebInputStream& watched, const DownloadControl& steering)
        : stream(watched)
        , control(steering)
        , watcher([this] { watch(); })
    {
    }

    ~StreamWatch()
    {
        {
            const std::scoped_lock lock(mutex);
            done = true;
        }
        stopped.notify_all();
        watcher.join();
    }

    StreamWatch(const StreamWatch&) = delete;
    StreamWatch& operator=(const StreamWatch&) = delete;
    StreamWatch(StreamWatch&&) = delete;
    StreamWatch& operator=(StreamWatch&&) = delete;

    [[nodiscard]] bool interrupted() const noexcept { return fired.load(); }

private:
    void watch()
    {
        std::unique_lock lock(mutex);
        while (!stopped.wait_for(lock, pollInterval, [this] { return done; }))
        {
            if (control.cancelled() || control.pauseRequested())
            {
                fired = true;
                stream.cancel();
                return;
            }
        }
    }

    juce::WebInputStream& stream;
    const DownloadControl& control;
    std::mutex mutex;
    std::condition_variable stopped;
    bool done = false;
    std::atomic<bool> fired{false};
    std::thread watcher; // last: starts after the members it uses
};

// The outcome of one connection.
struct Attempt
{
    enum class Kind
    {
        progressed,  // bytes arrived (the connection may have ended early; the next attempt resumes)
        interrupted, // the job was paused or cancelled
        failed,      // nothing arrived; worth another attempt after a while
        restart,     // the partial file cannot be continued and was emptied; try again at once
        fatal,       // stop with `error`
    };
    Kind kind = Kind::failed;
    Error error;
};

// The first byte of a "Content-Range: bytes <first>-<last>/<size>" header, or -1.
std::int64_t rangeStart(const juce::String& contentRange)
{
    const auto text = contentRange.trim();
    if (!text.startsWithIgnoreCase("bytes "))
        return -1;
    const auto digits = text.substring(6).upToFirstOccurrenceOf("-", false, false).trim();
    return digits.containsOnly("0123456789") && digits.isNotEmpty() ? digits.getLargeIntValue() : -1;
}

class FileDownload
{
public:
    FileDownload(const ModelFile& model, const juce::File& folder, const DownloadControl& steering)
        : file(model)
        , part(folder.getChildFile(juce::String(model.name + ".part")))
        , target(folder.getChildFile(juce::String(model.name)))
        , control(steering)
    {
    }

    ~FileDownload() = default;
    FileDownload(const FileDownload&) = delete;
    FileDownload& operator=(const FileDownload&) = delete;
    FileDownload(FileDownload&&) = delete;
    FileDownload& operator=(FileDownload&&) = delete;

    Result<std::int64_t> run()
    {
        if (const auto resumed = hashPartialFile(); !resumed.ok())
            return resumed.error();
        int failures = 0;
        Error lastProblem = makeError("download_failed", "The download could not be started.");
        while (have < file.size)
        {
            if (control.cancelled())
                return cancelledError();
            if (control.pauseRequested())
            {
                if (!control.waitWhilePaused())
                    return cancelledError();
                continue;
            }
            const auto attempt = connectOnce();
            switch (attempt.kind)
            {
            case Attempt::Kind::progressed:
                failures = 0;
                break;
            case Attempt::Kind::interrupted:
            case Attempt::Kind::restart:
                break;
            case Attempt::Kind::fatal:
                return attempt.error;
            case Attempt::Kind::failed:
                lastProblem = attempt.error;
                if (++failures >= maxFailuresInARow)
                    return lastProblem;
                if (!waitBeforeRetry(failures))
                    return cancelledError();
                break;
            }
        }
        return finish();
    }

private:
    // Hashes what an earlier, interrupted download left, so that the download continues after it.
    Result<void> hashPartialFile()
    {
        if (!part.existsAsFile())
            return {};
        if (part.getSize() > file.size)
        {
            part.deleteFile();
            return {};
        }
        juce::FileInputStream stream(part);
        if (!stream.openedOk())
            return makeError("write_failed",
                             "Cannot read the partial download " + part.getFullPathName().toStdString());
        std::vector<std::byte> chunk(chunkBytes);
        for (;;)
        {
            if (control.cancelled())
                return cancelledError();
            const int read = stream.read(chunk.data(), static_cast<int>(chunk.size()));
            if (read <= 0)
                break;
            hash.update(std::span(chunk.data(), static_cast<std::size_t>(read)));
            have += read;
        }
        control.progress(have);
        return {};
    }

    void emptyPartialFile()
    {
        part.deleteFile();
        hash = Sha256{};
        have = 0;
        control.progress(have);
    }

    // Waits 2, 4, 8 … seconds; false when the job was cancelled meanwhile. A pause ends the wait early.
    [[nodiscard]] bool waitBeforeRetry(int failures) const
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1LL << failures);
        while (std::chrono::steady_clock::now() < until)
        {
            if (control.cancelled())
                return false;
            if (control.pauseRequested())
                return true;
            std::this_thread::sleep_for(pollInterval);
        }
        return true;
    }

    Attempt connectOnce()
    {
        juce::WebInputStream stream(juce::URL(juce::String(file.url)), false);
        stream.withConnectionTimeout(connectTimeoutMs).withNumRedirectsToFollow(maxRedirects);
        if (have > 0)
            stream.withExtraHeaders("Range: bytes=" + juce::String(have) + "-");
        const StreamWatch watch(stream, control);
        const bool connected = stream.connect(nullptr);
        if (watch.interrupted())
            return {.kind = Attempt::Kind::interrupted, .error = {}};
        if (!connected || stream.isError())
            return {.kind = Attempt::Kind::failed,
                    .error = makeError("download_failed", "The download server could not be reached.")};

        const int status = stream.getStatusCode();
        if (status == 416)
        {
            // The partial file is not a prefix the server can continue (it changed, or it is complete but damaged).
            emptyPartialFile();
            return {.kind = Attempt::Kind::restart, .error = {}};
        }
        if (status == 206 && rangeStart(stream.getResponseHeaders()["Content-Range"]) != have)
        {
            emptyPartialFile();
            return {.kind = Attempt::Kind::restart, .error = {}};
        }
        if (status != 200 && status != 206)
        {
            const bool transient = status >= 500 || status == 408 || status == 429 || status == 0;
            Error error = makeError("download_failed",
                                    "The download server answered with status " + std::to_string(status) + ".");
            return {.kind = transient ? Attempt::Kind::failed : Attempt::Kind::fatal, .error = std::move(error)};
        }
        if (status == 200 && have > 0)
            emptyPartialFile(); // the server sends the whole file instead of the rest

        return receive(stream, watch);
    }

    Attempt receive(juce::WebInputStream& stream, const StreamWatch& watch)
    {
        bool progressed = false;
        {
            juce::FileOutputStream out(part); // appends to what the partial file holds
            if (!out.openedOk())
                return {.kind = Attempt::Kind::fatal,
                        .error = makeError("write_failed", "Cannot write " + part.getFullPathName().toStdString())};
            std::vector<std::byte> chunk(chunkBytes);
            while (have < file.size)
            {
                const int read = stream.read(chunk.data(), static_cast<int>(chunk.size()));
                if (read <= 0)
                    break;
                if (have + read > file.size)
                {
                    out.flush();
                    part.deleteFile();
                    return {.kind = Attempt::Kind::fatal,
                            .error =
                                makeError("download_failed", "The server sent more data than the file should have.")};
                }
                if (!out.write(chunk.data(), static_cast<std::size_t>(read)))
                    return {.kind = Attempt::Kind::fatal, .error = writeFailed(out)};
                hash.update(std::span(chunk.data(), static_cast<std::size_t>(read)));
                have += read;
                received += read;
                progressed = true;
                control.progress(have);
                if (watch.interrupted())
                    break;
            }
            out.flush();
            if (out.getStatus().failed())
                return {.kind = Attempt::Kind::fatal, .error = writeFailed(out)};
        }
        if (progressed)
            return {.kind = Attempt::Kind::progressed, .error = {}};
        if (watch.interrupted())
            return {.kind = Attempt::Kind::interrupted, .error = {}};
        return {.kind = Attempt::Kind::failed,
                .error = makeError("download_failed", "The connection ended before any data arrived.")};
    }

    [[nodiscard]] Error writeFailed(const juce::FileOutputStream& out) const
    {
        return makeError("write_failed", "Cannot write " + part.getFullPathName().toStdString() + ": "
                                             + out.getStatus().getErrorMessage().toStdString());
    }

    Result<std::int64_t> finish()
    {
        if (hash.finishHex() != file.sha256)
        {
            part.deleteFile();
            return makeError("corrupt_download",
                             "The downloaded file " + file.name + " does not match its checksum and was removed.");
        }
        if (!part.moveFileTo(target))
            return makeError("write_failed", "Cannot rename the finished download to " + file.name + ".");
        return received;
    }

    const ModelFile& file;
    juce::File part;
    juce::File target;
    const DownloadControl& control;
    Sha256 hash;
    std::int64_t have = 0;
    std::int64_t received = 0;
};
} // namespace

Result<std::int64_t> downloadFile(const ModelFile& file, const juce::File& folder, const DownloadControl& control)
{
    FileDownload download(file, folder, control);
    return download.run();
}

Result<void> checkNetworkAvailable()
{
#if defined(__linux__)
    // The libraries juce_Network_curl.cpp loads (JUCE_LOAD_CURL_SYMBOLS_LAZILY), in its order.
    for (const auto* name :
         {"libcurl.so", "libcurl.so.4", "libcurl.so.3", "libcurl-gnutls.so.4", "libcurl-gnutls.so.3"})
    {
        juce::DynamicLibrary library;
        if (library.open(name) && library.getFunction("curl_easy_init") != nullptr)
            return {};
    }
    return makeError("network_unavailable",
                     "Downloads need libcurl, which is not installed (Ubuntu: sudo apt install libcurl4).");
#else
    return {};
#endif
}

void excludeFromBackup(const juce::File& folder)
{
#if defined(__APPLE__)
    const auto path = folder.getFullPathName().toStdString();
    const CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(path.c_str()), // NOLINT: CoreFoundation takes bytes
        static_cast<CFIndex>(path.size()), true);
    if (url == nullptr)
        return;
    CFURLSetResourcePropertyForKey(url, kCFURLIsExcludedFromBackupKey, kCFBooleanTrue, nullptr);
    CFRelease(url);
#else
    static_cast<void>(folder);
#endif
}
} // namespace sideman::engine
