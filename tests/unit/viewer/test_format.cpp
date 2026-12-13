// Number and time formatting for the viewer.

#include "common/clock.hpp"
#include "common/fixed_point.hpp"
#include "viewer/format.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <limits>

using fauxchange::Price;
using fauxchange::Timestamp;
using fauxchange::viewer::format_age;
using fauxchange::viewer::format_clock;
using fauxchange::viewer::format_clock_millis;
using fauxchange::viewer::format_fixed;
using fauxchange::viewer::format_rate;
using fauxchange::viewer::needed_decimals;
using fauxchange::viewer::pad_left;
using fauxchange::viewer::pad_right;

namespace {

std::int64_t raw(const char* decimal) {
  return Price::parse(decimal)->raw();
}

}  // namespace

TEST_CASE("format: needed_decimals counts the digits a value really uses", "[viewer][format]") {
  CHECK(needed_decimals(raw("47929")) == 0);
  CHECK(needed_decimals(raw("47929.1")) == 1);
  CHECK(needed_decimals(raw("47929.18")) == 2);
  CHECK(needed_decimals(raw("47929.180")) == 2);  // trailing zeros are not digits in use
  CHECK(needed_decimals(raw("0.00001")) == 5);
  CHECK(needed_decimals(raw("0.00000001")) == 8);
  CHECK(needed_decimals(0) == 0);
  CHECK(needed_decimals(-raw("0.5")) == 1);
}

TEST_CASE("format: format_fixed prints exactly the decimals asked for", "[viewer][format]") {
  CHECK(format_fixed(raw("47929.18"), 2) == "47929.18");
  CHECK(format_fixed(raw("47929.18"), 4) == "47929.1800");
  CHECK(format_fixed(raw("47929"), 0) == "47929");
  CHECK(format_fixed(raw("0.00022"), 5) == "0.00022");
  CHECK(format_fixed(raw("0.00000001"), 8) == "0.00000001");
  CHECK(format_fixed(0, 2) == "0.00");
}

TEST_CASE("format: format_fixed cuts extra digits off and never rounds up", "[viewer][format]") {
  // A displayed price must never be better than the real one because of rounding.
  CHECK(format_fixed(raw("0.999"), 2) == "0.99");
  CHECK(format_fixed(raw("47929.189"), 2) == "47929.18");
  CHECK(format_fixed(raw("1.5"), 0) == "1");
}

TEST_CASE("format: format_fixed handles negative values and odd decimal counts",
          "[viewer][format]") {
  CHECK(format_fixed(-raw("0.39"), 2) == "-0.39");  // the spread of a crossed book
  CHECK(format_fixed(-raw("12.5"), 1) == "-12.5");
  CHECK(format_fixed(raw("1.5"), 99) == "1.50000000");  // clamped to 8
  CHECK(format_fixed(raw("1.5"), -3) == "1");           // clamped to 0
  CHECK(format_fixed(std::numeric_limits<std::int64_t>::min(), 8) == "-92233720368.54775808");
}

TEST_CASE("format: clock times are UTC time of day", "[viewer][format]") {
  // 2026-12-13 21:40:38.523 UTC
  const Timestamp time = Timestamp::from_millis(1'797'198'038'523);

  CHECK(format_clock(time) == "21:40:38");
  CHECK(format_clock_millis(time) == "21:40:38.523");
  CHECK(format_clock(Timestamp::from_micros(0)) == "00:00:00");
  CHECK(format_clock_millis(Timestamp::from_millis(61'007)) == "00:01:01.007");
}

TEST_CASE("format: ages read as a person would say them", "[viewer][format]") {
  using std::chrono::milliseconds;
  using std::chrono::seconds;

  CHECK(format_age(seconds(0)) == "0s");
  CHECK(format_age(milliseconds(999)) == "0s");
  CHECK(format_age(seconds(42)) == "42s");
  CHECK(format_age(seconds(60)) == "1m 00s");
  CHECK(format_age(seconds(187)) == "3m 07s");
  CHECK(format_age(seconds(3600)) == "1h 00m");
  CHECK(format_age(seconds(7500)) == "2h 05m");
  CHECK(format_age(seconds(-5)) == "0s");  // clocks on two threads can disagree by a hair
}

TEST_CASE("format: rates keep one decimal only while they are small", "[viewer][format]") {
  CHECK(format_rate(0.0) == "0");
  CHECK(format_rate(-1.0) == "0");
  CHECK(format_rate(0.2) == "0.2");
  CHECK(format_rate(3.24) == "3.2");
  CHECK(format_rate(9.94) == "9.9");
  CHECK(format_rate(10.0) == "10");
  CHECK(format_rate(311.6) == "312");
}

TEST_CASE("format: padding fills to a width and never cuts", "[viewer][format]") {
  CHECK(pad_left("7.5", 6) == "   7.5");
  CHECK(pad_right("BUY", 5) == "BUY  ");
  CHECK(pad_left("1234567", 4) == "1234567");
  CHECK(pad_right("1234567", 4) == "1234567");
  CHECK(pad_left("", 2) == "  ");
}
