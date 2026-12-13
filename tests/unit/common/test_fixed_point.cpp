#include "common/fixed_point.hpp"

#include "support/printers.hpp"  // IWYU pragma: keep

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <limits>
#include <string_view>
#include <type_traits>

using fauxchange::DecimalError;
using fauxchange::format_decimal;
using fauxchange::parse_decimal;
using fauxchange::Price;
using fauxchange::Quantity;

namespace {

constexpr std::int64_t kInt64Max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t kInt64Min = std::numeric_limits<std::int64_t>::min();

template <class A, class B>
concept Addable = requires(A a, B b) { a + b; };
template <class A, class B>
concept Comparable = requires(A a, B b) { a < b; };

// Price and Quantity are different types on purpose: mixing them must not compile.
static_assert(!std::is_same_v<Price, Quantity>);
static_assert(Addable<Price, Price>);
static_assert(!Addable<Price, Quantity>);
static_assert(!Comparable<Price, Quantity>);
static_assert(!std::is_convertible_v<std::int64_t, Price>);

// The arithmetic is usable in constant expressions.
static_assert(Price::from_raw(5) + Price::from_raw(7) == Price::from_raw(12));
static_assert(Price::from_raw(5) - Price::from_raw(7) == Price::from_raw(-2));
static_assert(Price::from_raw(5) < Price::from_raw(7));
static_assert(Price{}.is_zero());

Price px(std::string_view text) {
  const auto parsed = Price::parse(text);
  REQUIRE(parsed.has_value());
  return *parsed;
}

}  // namespace

TEST_CASE("parse_decimal accepts plain non-negative decimals", "[common][fixed_point]") {
  struct Case {
    std::string_view text;
    std::int64_t raw;
  };
  const Case cases[] = {
      {"0", 0},
      {"1", 100'000'000},
      {"0.00000001", 1},
      {"0.01", 1'000'000},
      {"0.5", 50'000'000},
      {"123.456", 12'345'600'000},
      {"42000.50", 4'200'050'000'000},
      {"000.5", 50'000'000},
      {"0.00000000", 0},
      // Digits past the eighth decimal are fine as long as they are zeros.
      {"1.000000000", 100'000'000},
      {"0.123456780000", 12'345'678},
      // The largest representable value.
      {"92233720368.54775807", kInt64Max},
  };

  for (const Case& c : cases) {
    CAPTURE(c.text);
    const auto parsed = parse_decimal(c.text);
    CHECK(parsed.error == DecimalError::None);
    CHECK(parsed.ok());
    CHECK(parsed.raw == c.raw);
  }
}

TEST_CASE("parse_decimal rejects everything else and says why", "[common][fixed_point]") {
  struct Case {
    std::string_view text;
    DecimalError error;
  };
  const Case cases[] = {
      {"", DecimalError::Empty},
      {" 1", DecimalError::InvalidCharacter},
      {"1 ", DecimalError::InvalidCharacter},
      {"-1", DecimalError::InvalidCharacter},
      {"+1", DecimalError::InvalidCharacter},
      {"1e5", DecimalError::InvalidCharacter},
      {"1E-5", DecimalError::InvalidCharacter},
      {".5", DecimalError::InvalidCharacter},
      {"5.", DecimalError::InvalidCharacter},
      {".", DecimalError::InvalidCharacter},
      {"1.2.3", DecimalError::InvalidCharacter},
      {"1,5", DecimalError::InvalidCharacter},
      {"abc", DecimalError::InvalidCharacter},
      {"0x10", DecimalError::InvalidCharacter},
      {"0.123456789", DecimalError::TooManyDecimals},
      {"0.000000001", DecimalError::TooManyDecimals},
      // One raw unit past the maximum.
      {"92233720368.54775808", DecimalError::Overflow},
      {"92233720369", DecimalError::Overflow},
      {"99999999999999999999999999", DecimalError::Overflow},
  };

  for (const Case& c : cases) {
    CAPTURE(c.text);
    const auto parsed = parse_decimal(c.text);
    CHECK(parsed.error == c.error);
    CHECK_FALSE(parsed.ok());
    CHECK(parsed.raw == 0);
  }
}

TEST_CASE("format_decimal always prints eight decimals", "[common][fixed_point]") {
  CHECK(format_decimal(0) == "0.00000000");
  CHECK(format_decimal(1) == "0.00000001");
  CHECK(format_decimal(240'000) == "0.00240000");
  CHECK(format_decimal(100'000'000) == "1.00000000");
  CHECK(format_decimal(12'345'600'000) == "123.45600000");
  CHECK(format_decimal(kInt64Max) == "92233720368.54775807");
}

TEST_CASE("format_decimal handles negative values", "[common][fixed_point]") {
  // Prices and quantities are never negative, but differences between them can be.
  CHECK(format_decimal(-1) == "-0.00000001");
  CHECK(format_decimal(-150'000'000) == "-1.50000000");
  CHECK(format_decimal(kInt64Min) == "-92233720368.54775808");
}

TEST_CASE("formatting then parsing returns the same value", "[common][fixed_point]") {
  const std::int64_t values[] = {
      0, 1, 9, 10, 99'999'999, 100'000'000, 100'000'001, 123'456'789'012, kInt64Max - 1, kInt64Max,
  };
  for (const std::int64_t raw : values) {
    CAPTURE(raw);
    const auto parsed = parse_decimal(format_decimal(raw));
    CHECK(parsed.ok());
    CHECK(parsed.raw == raw);
  }
}

TEST_CASE("Price and Quantity parse from and print to decimal strings", "[common][fixed_point]") {
  const auto price = Price::parse("42000.50");
  REQUIRE(price.has_value());
  CHECK(price->raw() == 4'200'050'000'000);
  CHECK(price->to_string() == "42000.50000000");

  const auto quantity = Quantity::parse("0.00001");
  REQUIRE(quantity.has_value());
  CHECK(quantity->raw() == 1'000);
  CHECK(quantity->to_string() == "0.00001000");

  CHECK_FALSE(Price::parse("").has_value());
  CHECK_FALSE(Price::parse("-1").has_value());
  CHECK_FALSE(Quantity::parse("1.234567891").has_value());
}

TEST_CASE("fixed-point values order and add exactly", "[common][fixed_point]") {
  CHECK(px("100.01") > px("100.00"));
  CHECK(px("99.99999999") < px("100"));
  CHECK(px("100.0") == px("100"));

  // The classic floating-point failure, 0.1 + 0.2 != 0.3, does not happen here.
  CHECK(px("0.1") + px("0.2") == px("0.3"));
  CHECK(px("0.3") - px("0.1") == px("0.2"));

  Price total = px("1.5");
  total += px("2.25");
  CHECK(total == px("3.75"));
  total -= px("3.75");
  CHECK(total.is_zero());
}

TEST_CASE("is_multiple_of checks tick and step sizes", "[common][fixed_point]") {
  const Price tick = px("0.01");

  CHECK(px("100.05").is_multiple_of(tick));
  CHECK(px("0.01").is_multiple_of(tick));
  CHECK(px("0").is_multiple_of(tick));
  CHECK_FALSE(px("100.055").is_multiple_of(tick));
  CHECK_FALSE(px("0.001").is_multiple_of(tick));

  // A zero tick can never be satisfied; this also keeps the check free of division by zero.
  CHECK_FALSE(px("100").is_multiple_of(Price{}));
}
