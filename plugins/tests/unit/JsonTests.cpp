#include "common/Json.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <utility>
#include <vector>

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

TEST_CASE("A writer can build an array", "[json]")
{
    const Writer writer(Writer::Root::array);
    writer.root().appendObject().set("id", "first");
    writer.root().append("second");
    CHECK(writer.toString() == R"([{"id":"first"},"second"])");
    CHECK(Writer().toString() == "{}");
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

namespace
{
// Both ways round, since equality must not depend on the order of its operands.
bool sameContent(const char* left, const char* right)
{
    const auto a = Document::parse(left);
    const auto b = Document::parse(right);
    REQUIRE(a.ok());
    REQUIRE(b.ok());
    return a.value().root().equals(b.value().root()) && b.value().root().equals(a.value().root());
}

using Pairs = std::vector<std::pair<const char*, const char*>>;
} // namespace

TEST_CASE("Values are equal by content: members in any order, numbers by their value", "[json]")
{
    for (const auto& [left, right] : Pairs{{R"({"a":1,"b":[true,null,"x"]})", R"({"b":[true,null,"x"],"a":1})"},
                                           {"4", "4.0"},
                                           {"4", "4e0"},
                                           {"-3", "-3.0"},
                                           {"0", "-0.0"},
                                           {"0.5", "5e-1"},
                                           {"18446744073709551615", "18446744073709551615"},
                                           {"9223372036854775807", "9223372036854775807"},
                                           {R"({"budget":[4]})", R"({"budget":[4.0]})"}})
    {
        INFO(left << " and " << right);
        CHECK(sameContent(left, right));
    }

    const auto parsed = Document::parse(R"({"a":1})");
    REQUIRE(parsed.ok());
    CHECK(parsed.value().root()["missing"].equals(parsed.value().root()["absent"]));
    CHECK_FALSE(parsed.value().root()["missing"].equals(parsed.value().root()["a"]));
}

TEST_CASE("Values with different content are not equal", "[json]")
{
    for (const auto& [left, right] :
         Pairs{{"4", "4.5"},
               {"4", "\"4\""},
               {"-1", "18446744073709551615"},
               {"1e300", "1"},
               {"18446744073709551615", "1.8446744073709552e19"}, // the real is 2^64, one above the integer
               {"-9223372036854775808", "-9.3e18"},
               {"[1,2]", "[2,1]"},
               {"[1,2]", "[1,2,3]"},
               {R"({"a":1})", R"({"a":1,"b":2})"},
               {R"({"a":1})", R"({"b":1})"},
               {"true", "false"},
               {"null", "0"},
               {"[]", "{}"}})
    {
        INFO(left << " and " << right);
        CHECK_FALSE(sameContent(left, right));
    }
}
