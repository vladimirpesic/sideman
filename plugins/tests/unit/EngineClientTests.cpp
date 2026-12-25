#include "common/EngineClient.h"
#include "common/Time.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <csignal>
#include <memory>
#include <string>
#include <thread>

TEST_CASE("Health responses are parsed into EngineHealth", "[client]")
{
    const auto health = sideman::healthFromJson(
        R"({"version":"1.0.0","protocol":1,"pid":99,"uptime_s":12.5,"backends":["Vulkan","CPU"],"active_device":null})");
    REQUIRE(health.ok());
    CHECK(health.value().version == "1.0.0");
    CHECK(health.value().protocol == 1);
    CHECK(health.value().pid == 99);
    CHECK(health.value().uptimeSeconds == 12.5);
    CHECK(health.value().backends == std::vector<std::string>{"Vulkan", "CPU"});
    CHECK_FALSE(health.value().activeDevice.has_value());

    const auto withDevice = sideman::healthFromJson(
        R"({"version":"1.0.0","protocol":1,"pid":99,"uptime_s":0,"backends":[],"active_device":"Vulkan0"})");
    REQUIRE(withDevice.ok());
    CHECK(withDevice.value().activeDevice == "Vulkan0");
}

TEST_CASE("Malformed health responses are rejected", "[client]")
{
    for (const auto* text : {
             R"({"protocol":1,"pid":99,"uptime_s":1,"backends":[],"active_device":null})",
             R"({"version":"1","protocol":"1","pid":99,"uptime_s":1,"backends":[],"active_device":null})",
             R"({"version":"1","protocol":1,"pid":-1,"uptime_s":1,"backends":[],"active_device":null})",
             R"({"version":"1","protocol":1,"pid":99,"uptime_s":-1,"backends":[],"active_device":null})",
             R"({"version":"1","protocol":1,"pid":99,"uptime_s":1,"backends":"CPU","active_device":null})",
             R"({"version":"1","protocol":1,"pid":99,"uptime_s":1,"backends":[1],"active_device":null})",
             R"({"version":"1","protocol":1,"pid":99,"uptime_s":1,"backends":[]})",
             "<html>",
         })
    {
        const auto health = sideman::healthFromJson(text);
        REQUIRE_FALSE(health.ok());
        CHECK(health.error().code == "invalid_response");
    }
}

TEST_CASE("Timestamps are ISO 8601 UTC with milliseconds", "[time]")
{
    const std::chrono::system_clock::time_point epoch{};
    CHECK(sideman::iso8601Utc(epoch) == "1970-01-01T00:00:00.000Z");
    const auto later = epoch + std::chrono::seconds(1797595200) + std::chrono::milliseconds(7);
    CHECK(sideman::iso8601Utc(later) == "2026-12-18T12:00:00.007Z");
}

TEST_CASE("A request to an engine that closes the connection fails without ending the process", "[client]")
{
    // On Linux and macOS a send on a connection the peer has closed raises SIGPIPE, whose default action ends the
    // process: in a DAW, the host. The client sends without it and reports the failure instead. The test runs with
    // SIGPIPE's default action, whatever its parent left it at.
#if !defined(_WIN32)
    const auto previous = std::signal(SIGPIPE, SIG_DFL);
#endif
    juce::StreamingSocket listener;
    REQUIRE(listener.createListener(0, "127.0.0.1"));
    const int port = listener.getBoundPort();
    std::atomic<bool> stopping{false};
    std::thread closer(
        [&]
        {
            while (!stopping)
            {
                // Each connection reads the request's headers, lets the body come (as the engine's server does for
                // a large body) and closes while it arrives.
                const std::unique_ptr<juce::StreamingSocket> connection(listener.waitForNextConnection());
                if (connection == nullptr)
                    return;
                std::string headers;
                char byte = 0;
                while (headers.find("\r\n\r\n") == std::string::npos && connection->read(&byte, 1, true) == 1)
                    headers.push_back(byte);
                const std::string goOn = "HTTP/1.1 100 Continue\r\n\r\n";
                static_cast<void>(connection->write(goOn.data(), static_cast<int>(goOn.size())));
            }
        });
    const sideman::EngineClient client(port, std::string(64, 'a'));
    const std::string body(std::size_t{16} << 20, 'x'); // more than the socket buffers hold
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        const auto answer = client.post("/v1/jobs", body);
        CHECK_FALSE(answer.ok());
    }
    stopping = true;
    listener.close();
    closer.join();
#if !defined(_WIN32)
    static_cast<void>(std::signal(SIGPIPE, previous));
#endif
}
