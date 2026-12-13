#pragma once

// Text formatting for the viewer. Pure functions, integer math only: prices and quantities
// stay fixed-point all the way to the screen.

#include "common/clock.hpp"

#include <cstdint>
#include <string>

namespace fauxchange::viewer {

/// How many digits after the decimal point are needed to show `raw` exactly, 0 to 8. `raw`
/// is a fixed-point value in units of 1e-8, as Price::raw() and Quantity::raw() return.
[[nodiscard]] int needed_decimals(std::int64_t raw) noexcept;

/// `raw` with exactly `decimals` digits after the point (0 to 8). Digits beyond that are
/// cut off, never rounded: a displayed number is never larger than the real one.
[[nodiscard]] std::string format_fixed(std::int64_t raw, int decimals);

/// The time of day in UTC, "16:40:38".
[[nodiscard]] std::string format_clock(Timestamp time);
/// The time of day in UTC with milliseconds, "16:40:38.523".
[[nodiscard]] std::string format_clock_millis(Timestamp time);

/// A length of time for a status line: "0s", "42s", "3m 07s", "2h 05m". Negative lengths
/// read as "0s".
[[nodiscard]] std::string format_age(Duration age);

/// A message rate: one decimal below ten ("3.2"), whole numbers from there ("312").
[[nodiscard]] std::string format_rate(double per_second);

/// `text` padded with spaces on the left to `width` columns. Longer text is returned as is.
[[nodiscard]] std::string pad_left(std::string text, std::size_t width);
/// `text` padded with spaces on the right to `width` columns.
[[nodiscard]] std::string pad_right(std::string text, std::size_t width);

}  // namespace fauxchange::viewer
