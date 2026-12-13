#pragma once

// Time enters the system through the Clock interface and nowhere else.
//
// The engine never reads the wall clock. In sandbox mode the wiring passes a SystemClock; in
// replay mode and in tests it passes a VirtualClock that only moves when told to. That is what
// makes a replayed run produce the same timestamps every time.

#include <chrono>
#include <compare>
#include <cstdint>

namespace fauxchange {

using Duration = std::chrono::microseconds;

/// A point in time: microseconds since the Unix epoch, UTC.
///
/// Microseconds because the Binance Spot API reports milliseconds by default and microseconds
/// on request, so this resolution can serve both without rounding.
struct Timestamp {
  std::int64_t micros = 0;

  [[nodiscard]] static constexpr Timestamp from_micros(std::int64_t value) noexcept {
    return Timestamp{value};
  }
  [[nodiscard]] static constexpr Timestamp from_millis(std::int64_t value) noexcept {
    return Timestamp{value * 1000};
  }

  /// Whole milliseconds since the epoch, truncated.
  [[nodiscard]] constexpr std::int64_t to_millis() const noexcept { return micros / 1000; }

  constexpr auto operator<=>(const Timestamp&) const noexcept = default;
};

[[nodiscard]] constexpr Timestamp operator+(Timestamp t, Duration d) noexcept {
  return Timestamp{t.micros + d.count()};
}
[[nodiscard]] constexpr Duration operator-(Timestamp a, Timestamp b) noexcept {
  return Duration{a.micros - b.micros};
}

class Clock {
 public:
  virtual ~Clock() = default;

  [[nodiscard]] virtual Timestamp now() const = 0;

 protected:
  Clock() = default;
  Clock(const Clock&) = default;
  Clock& operator=(const Clock&) = default;
};

/// The wall clock. This is the only place in the codebase that reads std::chrono::system_clock.
class SystemClock final : public Clock {
 public:
  [[nodiscard]] Timestamp now() const override;
};

/// A clock that stands still until it is moved. Replay drives it from recorded timestamps and
/// tests set it by hand.
///
/// It never goes backwards: both mutators throw std::invalid_argument rather than rewind.
/// Not synchronized; advance and read it on the same thread.
class VirtualClock final : public Clock {
 public:
  explicit VirtualClock(Timestamp start = {}) noexcept : now_(start) {}

  [[nodiscard]] Timestamp now() const override { return now_; }

  /// Moves the clock forward by `by`, which must not be negative.
  void advance(Duration by);

  /// Moves the clock to `to`, which must not be earlier than now().
  void set(Timestamp to);

 private:
  Timestamp now_;
};

}  // namespace fauxchange
