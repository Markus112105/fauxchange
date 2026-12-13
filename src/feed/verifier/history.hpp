#pragma once

// A rolling record of how verification has gone: the recent match rates, the recent desync
// events, and lifetime totals. The viewer's status bar is drawn from it.
//
// OWNER-WRITTEN. The bodies in history.cpp are placeholders that throw NotImplemented. The
// behavior is specified by tests/unit/feed/test_verifier_history.cpp.

#include "common/clock.hpp"
#include "feed/verifier/reconcile.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace fauxchange::feed {

/// Why the book stopped being trusted.
enum class DesyncCause : std::uint8_t {
  Gap,
  ConnectionLost,
  ReconcileFailed,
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
  [[nodiscard]] std::uint64_t ghosts_total() const;

 private:
  // The owner adds the data members in Phase V.
};

}  // namespace fauxchange::feed
