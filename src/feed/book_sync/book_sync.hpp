#pragma once

// BookSync: a local copy of one symbol's order book, kept in step with the exchange from a
// depth snapshot plus the depth diff stream.
//
// Written by a coding agent at the project owner's request on 2026-12-29. CLAUDE.md reserves
// this directory for the owner, who may rewrite it. The behavior is specified by
// tests/unit/feed/test_book_sync.cpp, which replays the fixture files in tests/fixtures.
//
// ---------------------------------------------------------------------------------------
// The procedure this class implements
// ---------------------------------------------------------------------------------------
// Quoted from "Managing a Local Order Book", https://docs.binance.us, as retrieved on
// 2026-12-13 (U and u are a diff's first and final update IDs):
//
//   1. Open a WebSocket connection to the depth stream.
//   2. Buffer the events you receive from the stream. Note the U of the first event you
//      receive.
//   3. Get a depth snapshot.
//   4. If the snapshot's lastUpdateId is strictly less than the U from step 2, go back to
//      step 3.
//   5. Discard any buffered event where u is <= the snapshot's lastUpdateId. After
//      discarding, the first buffered event should have the snapshot's lastUpdateId within
//      its [U;u] range.
//   6. Set your local order book to the snapshot. Its update ID is lastUpdateId.
//   7. Apply the update procedure below to all buffered events, and then to all subsequent
//      events you receive.
//
//   To apply an event to your local order book:
//   - If the event's last update ID (u) is less than your local order book's update ID,
//     ignore the event.
//   - If the event's first update ID (U) is greater than your local order book's update
//     ID + 1, you have missed some events. Discard your local order book and restart the
//     process from the beginning.
//   - Normally, the U of the next event equals the previous event's u + 1.
//   - For each price level in the bids and asks, set the new quantity in the order book:
//     if the price level does not exist, insert it; if the quantity is zero, remove it.
//   - Set the order book's update ID to the last update ID (u) in the processed event.
//
// ---------------------------------------------------------------------------------------
// How that maps onto this interface
// ---------------------------------------------------------------------------------------
// BookSync does no I/O and reads no clock. The driver (src/feed/feed_driver.cpp, run by
// src/feed/live_feed.cpp, which owns the connections) calls in:
//
//   - on_diff() for every depth diff, in the order received (steps 2 and 7);
//   - on_snapshot() with a REST snapshot whenever wants_snapshot() is true (steps 3 to 7);
//   - reset() when the stream is interrupted, so stale buffered diffs cannot be bridged
//     across the break.
//
// Steps 1 and 3 are the driver's. wants_snapshot() is how BookSync asks for step 3, and
// SnapshotOutcome::TooOld is how it asks for step 4's "go back to step 3".
//
// UNVERIFIED: two things the quoted text leaves open are deliberately NOT pinned down by the
// tests; see docs/DESIGN.md, "Open questions for the feed", and
// docs/COMPATIBILITY.md#unverified:
//   - a diff whose u equals the book's update ID exactly (the text says "less than" in one
//     place and "<=" in another). Here it is Stale: it has nothing the book lacks;
//   - a snapshot whose lastUpdateId is exactly one less than the first buffered U. Here it is
//     TooOld, as step 4 is written, although the diff would follow on from it.
//
// One thing the tests do take a side on: a diff that overlaps the book's update ID and runs
// past it is applied, as the text above says. The copy of these docs on the exchange's
// GitHub (last updated in 2024) has the older, stricter sentence, "each new event's U
// should be equal to the previous event's u+1". Also note that step 5's "should have the
// snapshot's lastUpdateId within its [U;u] range" does not hold in the recorded fixture: the
// first diff applied there starts at lastUpdateId + 1, which the update rule accepts.

#include "feed/types.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace fauxchange::feed {

/// What on_diff() did with one depth diff.
enum class DiffOutcome : std::uint8_t {
  /// There is no book yet. The diff was kept for when a snapshot arrives. This is the answer
  /// even if updates are missing between it and the diff before; on_snapshot() finds that.
  Buffered,
  /// The diff followed on from the book's update ID and was applied.
  Applied,
  /// The diff ends at or before the book's update ID. It was ignored and nothing changed.
  Stale,
  /// The diff starts after the book's update ID + 1, so events were missed. The book has
  /// been discarded and the procedure has restarted, with this diff as its first buffered
  /// event.
  Gap,
};

/// What on_snapshot() did with one snapshot.
enum class SnapshotOutcome : std::uint8_t {
  /// The snapshot became the book and the buffered diffs were applied on top of it.
  Synced,
  /// The snapshot cannot be joined to the buffered diffs without leaving updates out, so no
  /// book was made and a newer snapshot is needed. Either the snapshot ends before the first
  /// buffered diff begins, or the buffered diffs themselves have a hole after the snapshot:
  /// the update rule's "you have missed some events" applies to buffered events as it does
  /// to live ones.
  TooOld,
};

class BookSync {
 public:
  /// Takes one depth diff. Diffs must be passed in the order they were received.
  DiffOutcome on_diff(const DepthDiff& diff);

  /// Takes one depth snapshot, in answer to wants_snapshot().
  ///
  /// The driver only calls this while wants_snapshot() is true, and calls reset() first when
  /// it wants to rebuild a book that is already synced. What a snapshot does to a synced
  /// book, or to one with nothing buffered, is therefore not specified by the tests. In both
  /// cases nothing is buffered, and this implementation starts afresh: the snapshot replaces
  /// whatever book there was.
  ///
  /// After TooOld there is no book. Diffs that a newer snapshot could still need are kept.
  SnapshotOutcome on_snapshot(const DepthSnapshot& snapshot);

  /// Discards the book and every buffered diff, as if newly constructed. The driver calls
  /// this when the connection drops and when a resync is forced.
  void reset();

  /// Removes one price level without touching the update ID. Returns whether it existed.
  /// This is how levels the verifier has judged to be ghosts are pruned.
  bool erase_level(BookSide side, Price price);

  /// True while the book follows the exchange: a snapshot has been applied and no gap has
  /// been seen since.
  [[nodiscard]] bool synced() const;

  /// True when a snapshot would let the book sync: there is no book, and at least one diff
  /// has been buffered (step 2 comes before step 3).
  [[nodiscard]] bool wants_snapshot() const;

  /// The update ID the book is at. Only meaningful while synced().
  [[nodiscard]] std::uint64_t update_id() const;

  /// The highest bid and the lowest ask, or nothing when that side is empty.
  [[nodiscard]] std::optional<BookLevel> best_bid() const;
  [[nodiscard]] std::optional<BookLevel> best_ask() const;

  [[nodiscard]] std::size_t level_count(BookSide side) const;

  /// A copy of the best `max_levels` levels on each side, best first, with the update ID.
  [[nodiscard]] BookView view(std::size_t max_levels) const;

  /// A copy of the whole book.
  [[nodiscard]] BookView view() const;

 private:
  /// The book already includes everything in `diff`.
  [[nodiscard]] bool already_covered(const DepthDiff& diff) const;
  /// Updates are missing between the book and the start of `diff`.
  [[nodiscard]] bool leaves_hole(const DepthDiff& diff) const;
  /// Writes `diff` into the book. The caller has checked that it follows on.
  void apply(const DepthDiff& diff);
  void set_levels(const std::vector<BookLevel>& bids, const std::vector<BookLevel>& asks);
  /// Forgets the book but not the buffered diffs.
  void discard_book();

  // There is either a book or a buffer, never both: while synced_, buffered_ is empty; while
  // not, the sides are empty and update_id_ is 0.
  bool synced_ = false;
  std::uint64_t update_id_ = 0;
  // Ordered best first, so begin() is the best level of each side.
  std::map<Price, Quantity, std::greater<>> bids_;
  std::map<Price, Quantity> asks_;
  // Diffs waiting for a snapshot, in the order received. Not bounded: it grows until a
  // snapshot arrives or the caller resets.
  std::vector<DepthDiff> buffered_;
};

}  // namespace fauxchange::feed
