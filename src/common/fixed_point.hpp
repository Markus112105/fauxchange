#pragma once

// Fixed-point decimal types.
//
// Prices and quantities are 64-bit integers counting units of 1e-8. There is no floating point
// anywhere between the API layer and the engine, so arithmetic is exact and identical on every
// platform. Eight decimals matches the precision the Binance Spot API uses in its decimal
// strings (for example "0.00240000").
//
// Range: 0 to 92233720368.54775807. Arithmetic is unchecked; signed overflow is caught by the
// UBSan build. Note that price * quantity does not fit in 64 bits (1e8-scaled times 1e8-scaled),
// so notional values need a 128-bit intermediate.

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace fauxchange {

/// Fractional decimal digits carried by every fixed-point value.
inline constexpr int kFixedDecimals = 8;
/// Raw units per whole unit: 10^kFixedDecimals.
inline constexpr std::int64_t kFixedScale = 100'000'000;

enum class DecimalError {
  None,
  Empty,             // ""
  InvalidCharacter,  // anything outside digits and one '.', including signs and exponents
  TooManyDecimals,   // a non-zero digit past the 8th decimal place
  Overflow,          // does not fit in int64 raw units
};

[[nodiscard]] std::string_view to_string(DecimalError error) noexcept;

struct DecimalParse {
  std::int64_t raw = 0;
  DecimalError error = DecimalError::None;

  [[nodiscard]] constexpr bool ok() const noexcept { return error == DecimalError::None; }
};

/// Parses a non-negative plain decimal such as "123" or "0.00100000" into raw 1e-8 units.
///
/// Grammar: one or more digits, optionally followed by '.' and one or more digits. Signs,
/// whitespace, exponents, ".5" and "5." are rejected. Digits past the 8th decimal place are
/// accepted only if they are zeros, so no input is ever rounded.
///
/// UNVERIFIED: Binance's docs do not say how the real API treats ".5", "5." or a leading "+".
/// Rejecting them is the strict choice; revisit if a client library is found to send them.
[[nodiscard]] DecimalParse parse_decimal(std::string_view text) noexcept;

/// Formats raw 1e-8 units with exactly eight decimals, for example 240000 -> "0.00240000".
[[nodiscard]] std::string format_decimal(std::int64_t raw);

/// A fixed-point value. `Tag` only makes Price and Quantity distinct types, so they cannot be
/// mixed up in a function call or added to each other.
template <class Tag>
class Fixed {
 public:
  constexpr Fixed() noexcept = default;

  [[nodiscard]] static constexpr Fixed from_raw(std::int64_t raw) noexcept { return Fixed{raw}; }

  /// Returns nullopt if `text` is not a valid decimal; see parse_decimal for the rules and for
  /// the reason when one is needed.
  [[nodiscard]] static std::optional<Fixed> parse(std::string_view text) noexcept {
    const DecimalParse parsed = parse_decimal(text);
    if (!parsed.ok()) return std::nullopt;
    return Fixed{parsed.raw};
  }

  [[nodiscard]] constexpr std::int64_t raw() const noexcept { return raw_; }
  [[nodiscard]] std::string to_string() const { return format_decimal(raw_); }

  [[nodiscard]] constexpr bool is_zero() const noexcept { return raw_ == 0; }

  /// True if this value is a whole number of `unit`s. Used for tick-size and step-size checks.
  /// A zero or negative unit is never satisfied.
  [[nodiscard]] constexpr bool is_multiple_of(Fixed unit) const noexcept {
    return unit.raw_ > 0 && raw_ % unit.raw_ == 0;
  }

  constexpr auto operator<=>(const Fixed&) const noexcept = default;

  constexpr Fixed& operator+=(Fixed other) noexcept {
    raw_ += other.raw_;
    return *this;
  }
  constexpr Fixed& operator-=(Fixed other) noexcept {
    raw_ -= other.raw_;
    return *this;
  }
  [[nodiscard]] friend constexpr Fixed operator+(Fixed a, Fixed b) noexcept { return a += b; }
  [[nodiscard]] friend constexpr Fixed operator-(Fixed a, Fixed b) noexcept { return a -= b; }

 private:
  explicit constexpr Fixed(std::int64_t raw) noexcept : raw_(raw) {}

  std::int64_t raw_ = 0;
};

struct PriceTag;
struct QuantityTag;

/// A price in quote asset per unit of base asset.
using Price = Fixed<PriceTag>;
/// An amount of an asset: order quantities and account balances.
using Quantity = Fixed<QuantityTag>;

}  // namespace fauxchange
