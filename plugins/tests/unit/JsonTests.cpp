#include "common/Json.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>

using sideman::json::Document;
using sideman::json::Writer;

TEST_CASE("Writer output parses back to the same values", "[json]")
{
    const Writer writer;
    auto root = writer.root();
    root.set("text", "quote \" and backslash \\ and ünïcode")
        .set("flag", true)
        .set("count", std::int64_t{-42})
        .set("small", 7)
        .set("ratio", 0.25)
        .setNull("nothing");
    root.setArray("names").append("CPU").append("Vulkan");
    root.setObject("nested").set("inner", "value");

    const auto parsed = Document::parse(writer.toString());
    REQUIRE(parsed.ok());
    const auto value = parsed.value().root();
    CHECK(value["text"].asString() == "quote \" and backslash \\ and ünïcode");
    CHECK(value["flag"].asBool() == true);
    CHECK(value["count"].asInt64() == -42);
    CHECK(value["small"].asInt64() == 7);
    CHECK(value["ratio"].asNumber() == 0.25);
    CHECK(value["nothing"].isNull());
    REQUIRE(value["names"].size() == 2);
    CHECK(value["names"].at(1).asString() == "Vulkan");
    CHECK(value["nested"]["inner"].asString() == "value");
}

TEST_CASE("Absent members and wrong types give empty results", "[json]")
{
    const auto parsed = Document::parse(R"({"number": 1.5, "text": "x", "list": [1]})");
    REQUIRE(parsed.ok());
    const auto root = parsed.value().root();
    CHECK_FALSE(root["missing"].exists());
    CHECK_FALSE(root["missing"].asString().has_value());
    CHECK_FALSE(root["number"].asInt64().has_value());
    CHECK_FALSE(root["text"].asNumber().has_value());
    CHECK_FALSE(root["list"]["key"].exists());
    CHECK_FALSE(root["list"].at(5).exists());
    CHECK(root["text"].size() == 0);
}

TEST_CASE("Integers above the signed 64-bit range are rejected", "[json]")
{
    const auto parsed = Document::parse(R"({"big": 18446744073709551615, "max": 9223372036854775807})");
    REQUIRE(parsed.ok());
    CHECK_FALSE(parsed.value().root()["big"].asInt64().has_value());
    CHECK(parsed.value().root()["max"].asInt64() == std::numeric_limits<std::int64_t>::max());
}

TEST_CASE("Malformed JSON is reported with code invalid_json", "[json]")
{
    for (const auto* text : {"", "{", "{\"a\":}", "[1,]", "{\"a\":1} trailing"})
    {
        const auto parsed = Document::parse(text);
        REQUIRE_FALSE(parsed.ok());
        CHECK(parsed.error().code == "invalid_json");
    }
}

TEST_CASE("Non-finite numbers are written as null", "[json]")
{
    const Writer writer;
    writer.root()
        .set("nan", std::numeric_limits<double>::quiet_NaN())
        .set("infinity", std::numeric_limits<double>::infinity());
    CHECK(writer.toString() == R"({"nan":null,"infinity":null})");
}
