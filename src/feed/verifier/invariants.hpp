#pragma once

// Invariant checks: cheap tests that run between reconciliations and catch a book or a
// stream that has plainly gone wrong.
//
// Written by a coding agent at the project owner's request on 2026-12-29. The owner may
// rewrite it. The behavior is specified by tests/unit/feed/test_invariants.cpp.
//
// The functions are pure. Time is passed in; nothing here reads a clock.

#include "common/clock.hpp"
#include "common/fixed_point.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace fauxchange::feed {

enum class InvariantViolation : std::uint8_t {
  /// The best bid is at or above the best ask.
  CrossedBook,
  /// No market data has arrived from the stream for `stall_after`.
  StalledStream,
  /// One side holds more than `max_levels_per_side` levels.
  TooManyLevels,
};

[[nodiscard]] constexpr std::string_view to_string(InvariantViolation violation) noexcept {
  switch (violation) {
    case InvariantViolation::CrossedBook:
      return "crossed book";
    case InvariantViolation::StalledStream:
      return "stalled stream";
    case InvariantViolation::TooManyLevels:
      return "too many levels";
  }
  return "unknown";
}

struct InvariantLimits {
  Duration stall_after = std::chrono::seconds(30);
  std::size_t max_levels_per_side = 20000;
};

/// What the book checks need to know. Cheap to gather after every applied diff.
struct BookFacts {
  std::optional<Price> best_bid;
  std::optional<Price> best_ask;
  std::size_t bid_levels = 0;
  std::size_t ask_levels = 0;
};

/// Checks the book itself: crossed, or grown past the limit. Nothing when it is fine.
[[nodiscard]] std::optional<InvariantViolation> check_book(const BookFacts& facts,
                                                           const InvariantLimits& limits);

/// True when the stream has been silent for `limits.stall_after` or longer. `last_frame_at`
/// is when the stream last showed it was alive, and `now` comes from the Clock. What counts
/// as a sign of life is the caller's choice: the driver passes the time of the last depth
/// diff or trade, and does not count pings.
[[nodiscard]] bool is_stalled(Timestamp last_frame_at, Timestamp now,
                              const InvariantLimits& limits);

}  // namespace fauxchange::feed
