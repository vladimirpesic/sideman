#include "common/EngineClient.h"
#include "common/Time.h"

#include <catch2/catch_test_macros.hpp>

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
