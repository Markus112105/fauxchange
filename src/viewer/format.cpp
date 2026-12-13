#include "viewer/format.hpp"

#include "common/fixed_point.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fauxchange::viewer {

namespace {

std::uint64_t magnitude_of(std::int64_t raw) noexcept {
  // Negating in unsigned arithmetic is defined for every value, including INT64_MIN.
  return raw < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(raw)
                 : static_cast<std::uint64_t>(raw);
}

std::string two_digits(std::int64_t value) {
  std::string text = std::to_string(value);
  return text.size() < 2 ? "0" + text : text;
}

// Seconds since midnight UTC, and the milliseconds within that second.
struct TimeOfDay {
  std::int64_t hours = 0;
  std::int64_t minutes = 0;
  std::int64_t seconds = 0;
  std::int64_t millis = 0;
};

TimeOfDay time_of_day(Timestamp time) noexcept {
  constexpr std::int64_t kMicrosPerDay = 86'400'000'000;
  std::int64_t in_day = time.micros % kMicrosPerDay;
  if (in_day < 0) in_day += kMicrosPerDay;
  const std::int64_t total_seconds = in_day / 1'000'000;
  return TimeOfDay{total_seconds / 3600, (total_seconds / 60) % 60, total_seconds % 60,
                   (in_day / 1000) % 1000};
}

}  // namespace

int needed_decimals(std::int64_t raw) noexcept {
  std::uint64_t fraction = magnitude_of(raw) % static_cast<std::uint64_t>(kFixedScale);
  if (fraction == 0) return 0;
  int decimals = kFixedDecimals;
  while (fraction % 10 == 0) {
    fraction /= 10;
    --decimals;
  }
  return decimals;
}

std::string format_fixed(std::int64_t raw, int decimals) {
  decimals = std::clamp(decimals, 0, kFixedDecimals);
  const std::uint64_t magnitude = magnitude_of(raw);
  const auto scale = static_cast<std::uint64_t>(kFixedScale);

  std::string text = raw < 0 ? "-" : "";
  text += std::to_string(magnitude / scale);
  if (decimals == 0) return text;

  std::string fraction = std::to_string(magnitude % scale);
  fraction.insert(0, static_cast<std::size_t>(kFixedDecimals) - fraction.size(), '0');
  text += '.';
  text += fraction.substr(0, static_cast<std::size_t>(decimals));
  return text;
}

std::string format_clock(Timestamp time) {
  const TimeOfDay t = time_of_day(time);
  return two_digits(t.hours) + ":" + two_digits(t.minutes) + ":" + two_digits(t.seconds);
}

std::string format_clock_millis(Timestamp time) {
  const TimeOfDay t = time_of_day(time);
  std::string millis = std::to_string(t.millis);
  millis.insert(0, 3 - millis.size(), '0');
  return format_clock(time) + "." + millis;
}

std::string format_age(Duration age) {
  const std::int64_t seconds =
      std::max<std::int64_t>(0, std::chrono::duration_cast<std::chrono::seconds>(age).count());
  if (seconds < 60) return std::to_string(seconds) + "s";
  if (seconds < 3600) {
    return std::to_string(seconds / 60) + "m " + two_digits(seconds % 60) + "s";
  }
  return std::to_string(seconds / 3600) + "h " + two_digits((seconds / 60) % 60) + "m";
}

std::string format_rate(double per_second) {
  if (!(per_second > 0.0)) return "0";
  if (per_second >= 10.0) return std::to_string(std::llround(per_second));
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%.1f", per_second);
  return buffer;
}

std::string pad_left(std::string text, std::size_t width) {
  if (text.size() < width) text.insert(0, width - text.size(), ' ');
  return text;
}

std::string pad_right(std::string text, std::size_t width) {
  if (text.size() < width) text.append(width - text.size(), ' ');
  return text;
}

}  // namespace fauxchange::viewer
