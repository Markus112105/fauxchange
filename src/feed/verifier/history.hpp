#pragma once

// A rolling record of how verification has gone: the recent match rates, the recent desync
// events, and lifetime totals. The viewer's status bar is drawn from it.
//
// Written by a coding agent at the project owner's request on 2026-12-29. The owner may
// rewrite it. The behavior is specified by tests/unit/feed/test_verifier_history.cpp.

#include "common/clock.hpp"
#include "feed/verifier/reconcile.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>
#include <vector>

namespace fauxchange::feed {

/// Why the book stopped being trusted.
enum class DesyncCause : std::uint8_t {
  Gap,
  ConnectionLost,
  ReconcileFailed,
  /// Several checks in a row could not be lined up with the book, so nothing vouches for it.
  ChecksMisaligned,
  CrossedBook,
  StalledStream,
  TooManyLevels,
  /// A resync was asked for by hand (the viewer's "r" key).
  Requested,
};

[[nodiscard]] constexpr std::string_view to_string(DesyncCause cause) noexcept {
  switch (cause) {
    case DesyncCause::Gap:
      return "gap in update IDs";
    case DesyncCause::ConnectionLost:
      return "connection lost";
    case DesyncCause::ReconcileFailed:
      return "reconcile mismatch";
    case DesyncCause::ChecksMisaligned:
      return "checks not aligned with the book";
    case DesyncCause::CrossedBook:
      return "crossed book";
    case DesyncCause::StalledStream:
      return "stalled stream";
    case DesyncCause::TooManyLevels:
      return "too many levels";
    case DesyncCause::Requested:
      return "resync requested";
  }
  return "unknown";
}

/// One completed comparison.
struct MatchSample {
  Timestamp at;
  std::uint64_t update_id = 0;
  SideMatch bids;
  SideMatch asks;
  bool passed = false;

  friend constexpr bool operator==(const MatchSample&, const MatchSample&) noexcept = default;
};

struct DesyncEvent {
  Timestamp at;
  DesyncCause cause = DesyncCause::Gap;

  friend constexpr bool operator==(const DesyncEvent&, const DesyncEvent&) noexcept = default;
};

class VerifierHistory {
 public:
  /// Keeps the most recent `capacity` samples and the most recent `capacity` desync events.
  explicit VerifierHistory(std::size_t capacity);

  /// Records the outcome of one reconcile() call made at `at`. A Compared report becomes a
  /// sample; a Misaligned one is only counted.
  void record_reconcile(const ReconcileReport& report, Timestamp at);

  void record_desync(DesyncCause cause, Timestamp at);

  /// The retained samples, oldest first.
  [[nodiscard]] std::vector<MatchSample> samples() const;
  /// The most recent sample, if there has been one.
  [[nodiscard]] std::optional<MatchSample> latest() const;
  /// The retained desync events, oldest first.
  [[nodiscard]] std::vector<DesyncEvent> desyncs() const;

  // Totals since construction. These keep counting after old entries have rolled off.
  [[nodiscard]] std::uint64_t compared_total() const;
  [[nodiscard]] std::uint64_t misaligned_total() const;
  [[nodiscard]] std::uint64_t desync_total() const;
  /// Every ghost listed by a comparison, whether or not that comparison passed.
  [[nodiscard]] std::uint64_t ghosts_total() const;

 private:
  std::size_t capacity_;
  // Oldest at the front, so that is where entries roll off.
  std::deque<MatchSample> samples_;
  std::deque<DesyncEvent> desyncs_;
  std::uint64_t compared_total_ = 0;
  std::uint64_t misaligned_total_ = 0;
  std::uint64_t desync_total_ = 0;
  std::uint64_t ghosts_total_ = 0;
};

}  // namespace fauxchange::feed
