#include "common/fixed_point.hpp"

#include <limits>

namespace fauxchange {

namespace {

constexpr bool is_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

constexpr DecimalParse fail(DecimalError error) noexcept {
  return DecimalParse{0, error};
}

}  // namespace

std::string_view to_string(DecimalError error) noexcept {
  switch (error) {
    case DecimalError::None:
      return "none";
    case DecimalError::Empty:
      return "empty";
    case DecimalError::InvalidCharacter:
      return "invalid character";
    case DecimalError::TooManyDecimals:
      return "too many decimals";
    case DecimalError::Overflow:
      return "overflow";
  }
  return "unknown";
}

DecimalParse parse_decimal(std::string_view text) noexcept {
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();

  if (text.empty()) return fail(DecimalError::Empty);

  std::size_t i = 0;

  // Whole part: one or more digits.
  std::int64_t whole = 0;
  const std::size_t whole_begin = i;
  for (; i < text.size() && is_digit(text[i]); ++i) {
    const int digit = text[i] - '0';
    if (whole > (kMax - digit) / 10) return fail(DecimalError::Overflow);
    whole = whole * 10 + digit;
  }
  if (i == whole_begin) return fail(DecimalError::InvalidCharacter);

  // Fractional part: optional '.', then one or more digits.
  std::int64_t fraction = 0;
  if (i < text.size()) {
    if (text[i] != '.') return fail(DecimalError::InvalidCharacter);
    ++i;

    int fraction_digits = 0;
    for (; i < text.size() && is_digit(text[i]); ++i, ++fraction_digits) {
      const int digit = text[i] - '0';
      if (fraction_digits < kFixedDecimals) {
        fraction = fraction * 10 + digit;
      } else if (digit != 0) {
        return fail(DecimalError::TooManyDecimals);
      }
    }
    if (fraction_digits == 0 || i != text.size()) return fail(DecimalError::InvalidCharacter);

    // "0.5" has one digit; scale it up to eight.
    for (int k = fraction_digits; k < kFixedDecimals; ++k) {
      fraction *= 10;
    }
  }

  if (whole > kMax / kFixedScale) return fail(DecimalError::Overflow);
  const std::int64_t scaled = whole * kFixedScale;
  if (scaled > kMax - fraction) return fail(DecimalError::Overflow);

  return DecimalParse{scaled + fraction, DecimalError::None};
}

std::string format_decimal(std::int64_t raw) {
  // Work on the magnitude as unsigned so the most negative int64 does not overflow on negation.
  const bool negative = raw < 0;
  const std::uint64_t magnitude = negative ? std::uint64_t{0} - static_cast<std::uint64_t>(raw)
                                           : static_cast<std::uint64_t>(raw);
  const std::uint64_t scale = static_cast<std::uint64_t>(kFixedScale);

  std::string fraction = std::to_string(magnitude % scale);
  fraction.insert(0, static_cast<std::size_t>(kFixedDecimals) - fraction.size(), '0');

  std::string out;
  if (negative) out.push_back('-');
  out += std::to_string(magnitude / scale);
  out.push_back('.');
  out += fraction;
  return out;
}

}  // namespace fauxchange
