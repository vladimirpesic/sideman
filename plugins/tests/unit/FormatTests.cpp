// T1 tests of the numbers in UI copy (UX_SPEC §1.1, task P7.1).

#include "ui/Format.h"

#include <catch2/catch_test_macros.hpp>

using namespace sideman::ui;

TEST_CASE("Sizes use decimal units with one decimal below 10", "[format]")
{
    CHECK(sizeText(512) == "512 bytes");
    CHECK(sizeText(12'000) == "12 kB");
    CHECK(sizeText(709'000'000) == "709 MB");
    CHECK(sizeText(4'400'000'000) == "4.4 GB");
    CHECK(sizeText(12'300'000'000) == "12 GB");
    CHECK(sizeText(999'960'000) == "1.0 GB"); // rounding reaches the next unit
    CHECK(sizeText(-5) == "0 bytes");
}

TEST_CASE("Speeds use decimal units per second", "[format]")
{
    CHECK(speedText(12'300'000.0) == "12 MB/s");
    CHECK(speedText(4'260'000.0) == "4.3 MB/s");
    CHECK(speedText(800.0) == "800 B/s");
}

TEST_CASE("Estimated times read as the spec writes them", "[format]")
{
    CHECK(etaText(42.0) == "Less than a minute");
    CHECK(etaText(150.0) == "About 3 min");
    CHECK(etaText(3600.0 + (25.0 * 60.0)) == "About 1 h 25 min");
}

TEST_CASE("Song lengths use minutes and seconds", "[format]")
{
    CHECK(minutesAndSeconds(32.4) == "0:32");
    CHECK(minutesAndSeconds(185.0) == "3:05");
    CHECK(minutesAndSeconds(-1.0) == "0:00");
}

TEST_CASE("Percentages are whole and never reach 100 before the end", "[format]")
{
    CHECK(percentText(0.426) == "42%");
    CHECK(percentText(0.999) == "99%");
    CHECK(percentText(1.0) == "100%");
    CHECK(percentText(1.5) == "100%");
}
