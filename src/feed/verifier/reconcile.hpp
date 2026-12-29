#pragma once

// Reconciliation: comparing the local book with a fresh REST snapshot from the exchange.
//
// Written by a coding agent at the project owner's request on 2026-12-29. The owner may
// rewrite it. The behavior is specified by tests/unit/feed/test_reconcile.cpp.
//
// Why this exists: a local book can pass every sequence check and still be wrong. If the
// exchange stops reporting a level without ever sending its zero-quantity delete, the level
// stays in the local book for good. Only a comparison against the exchange's own view can
// show that.
//
// ---------------------------------------------------------------------------------------
// The rules the tests specify (defaults; the owner can change them with the tests)
// ---------------------------------------------------------------------------------------
// Same update ID or no comparison. A snapshot at update ID 1000 and a local book at 1003
// differ by three updates that nobody did anything wrong about. reconcile() compares only
// when the two IDs are equal and otherwise returns Misaligned with no numbers in it. The
// local book need not be the current one: the driver keeps the last few states and passes in
// the one at the snapshot's update ID.
//
// The window. On each side, the comparison covers the prices from the touch down to the
// reference's Nth level, N being `compare_levels` (or its last level, if it has fewer).
// Every price that either book has inside that window is one compared level. It matches
// when both books have it with the same quantity. So a level only the exchange has (a hole)
// and a level only the local book has (a ghost) each count as one mismatch.
//
// Ghosts. A local level that the reference does not contain, at a price the reference
// covers on that side (at or better than its last level), is a ghost: the exchange would
// have reported it if it existed. Ghosts are listed for pruning wherever they are in that
// range, including far beyond the compared window. That is the retention rule: a level is
// kept until an aligned reference snapshot covering its price shows it gone.
//
// UNVERIFIED: whether the exchange ever leaves such a level behind. Its docs do not say, and
// the recorded fixture contains none (docs/COMPATIBILITY.md#unverified).
//
// Out of range. A local level beyond the reference's last price cannot be judged, because
// a snapshot that was cut off at its `limit` looks the same as one that shows the whole
// side. Such levels are neither compared nor listed as ghosts. The level-count invariant
// (invariants.hpp) is what bounds them.
//
// Nothing compared. A side that is empty in both books agrees, and passes. If the reference
// side is empty and the local one is not, no level is compared and none is listed as a
// ghost, but the side does not pass at any `min_match_percent`: nothing has shown the local
// levels to be right. The tests specify only the case where both books are empty.

#include "feed/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace fauxchange::feed {

struct ReconcileOptions {
  /// N: how many reference levels from the top of each side set the compared window.
  std::size_t compare_levels = 20;
  /// A comparison passes when each side matches at least this percentage.
  int min_match_percent = 100;
};

/// The result for one side of the book.
struct SideMatch {
  std::size_t compared = 0;
  std::size_t matched = 0;

  friend constexpr bool operator==(const SideMatch&, const SideMatch&) noexcept = default;
};

enum class ReconcileStatus : std::uint8_t {
  /// The update IDs were equal and the books were compared.
  Compared,
  /// The update IDs differed. Nothing was compared, and nothing may be concluded.
  Misaligned,
};

/// A local level the exchange no longer reports.
struct GhostLevel {
  BookSide side = BookSide::Bid;
  Price price;

  friend constexpr bool operator==(const GhostLevel&, const GhostLevel&) noexcept = default;
};

struct ReconcileReport {
  ReconcileStatus status = ReconcileStatus::Misaligned;
  std::uint64_t local_update_id = 0;
  std::uint64_t reference_update_id = 0;
  SideMatch bids;
  SideMatch asks;
  /// Local levels to prune, bids first, each side best price first.
  std::vector<GhostLevel> ghosts;
  /// True when both sides reached `min_match_percent`. Always false when Misaligned. For a
  /// side with nothing compared, see "Nothing compared" above.
  bool passed = false;
};

/// Compares `local` (a whole local book, not only its top levels) with `reference` by the rules
/// above.
[[nodiscard]] ReconcileReport reconcile(const BookView& local, const DepthSnapshot& reference,
                                        const ReconcileOptions& options);

/// The match rate of one side as a whole percentage, rounded down so that anything short of
/// a full match never reads as 100. Nothing when no level was compared.
[[nodiscard]] std::optional<int> match_percent(const SideMatch& side);

/// What to do with a reference snapshot, given where the local book is.
enum class AlignmentDecision : std::uint8_t {
  /// Compare now.
  CompareNow,
  /// Keep the reference and ask again after the next diff has been applied.
  Wait,
  /// The book will not reach this update ID any more.
  Discard,
};

/// Decides how a reference snapshot at `reference_update_id` is lined up with a local book at
/// `local_update_id`. The driver first looks for the reference's update ID among the recent
/// states it keeps of the book, the current one included, and calls this only when it is not
/// there: when a reference arrives, and again after each applied diff while the answer is Wait.
///
///   - equal IDs: CompareNow;
///   - the reference is ahead of the book: Wait, since the next diffs may bring the book to
///     exactly that ID;
///   - the reference is behind the book: Discard, since the book never goes back.
///
/// The cost: depth diffs arrive in batches, so the local book only ever exists at the update
/// IDs where a batch ends. A reference whose ID falls inside a batch (the book steps over it,
/// and the answer turns from Wait to Discard), or that is older than the states the driver
/// keeps, is counted as misaligned and not compared. The book then goes unchecked until a
/// later reference lines up.
///
/// The tests specify the equal case only. The rest was chosen when this was written; the
/// alternatives are in docs/DESIGN.md, "Open questions for the feed", item 1.
///
/// UNVERIFIED: whether a snapshot's lastUpdateId can in fact fall inside a batch. The
/// exchange's docs do not say. In the recorded fixture it never does.
[[nodiscard]] AlignmentDecision align(std::uint64_t local_update_id,
                                      std::uint64_t reference_update_id);

}  // namespace fauxchange::feed
