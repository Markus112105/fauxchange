#pragma once

// FeedDriver: the glue between the feed clients and the book logic.
//
// It is given what happened (a diff arrived, a snapshot arrived, the connection dropped,
// time passed) and decides what to do next, by calling BookSync and the verifier and acting
// on what they return. It applies no diff and compares no level itself: what a diff does to
// the book, whether the book may be trusted, and how it compares with the exchange are
// answered by functions in src/feed/book_sync and src/feed/verifier.
//
// It is not free of policy, though. When to ask for a snapshot and how often, when ghost
// levels are erased, what counts as one desync, what happens to a reference that never
// lines up, and what counts as a message for the stall check are decided here. See
// docs/DESIGN.md, "Open questions for the feed", item 10.
//
// It does no I/O and reads no clock. Time is passed in with every call, and anything that
// needs the network is returned as a DriverActions for the caller (LiveFeed) to carry out.
// That keeps it runnable from a fixture file in a unit test.
//
// Threading: single-threaded. LiveFeed calls it from the feed thread only.

#include "common/clock.hpp"
#include "feed/book_sync/book_sync.hpp"
#include "feed/feed_config.hpp"
#include "feed/feed_view.hpp"
#include "feed/rate_meter.hpp"
#include "feed/types.hpp"
#include "feed/verifier/history.hpp"
#include "feed/verifier/invariants.hpp"
#include "feed/verifier/reconcile.hpp"
#include "feed/verifier/sync_state_machine.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange::feed {

enum class SnapshotPurpose : std::uint8_t {
  /// The snapshot a (re)sync starts from.
  Sync,
  /// A snapshot to check the synced book against.
  Reference,
};

struct SnapshotRequest {
  /// Echoed back in on_snapshot() or on_snapshot_failed(). An answer to a request the driver
  /// has given up on is recognized by its ID and dropped.
  std::uint64_t id = 0;
  SnapshotPurpose purpose = SnapshotPurpose::Sync;
  std::size_t limit = 0;

  friend constexpr bool operator==(const SnapshotRequest&, const SnapshotRequest&) = default;
};

/// What the caller must do after a call into the driver.
struct DriverActions {
  std::vector<SnapshotRequest> snapshot_requests;
  /// Drop the stream connection and connect again. Empty means leave it alone; otherwise
  /// this is the reason to report.
  std::string reconnect_reason;
};

class FeedDriver {
 public:
  /// How long to wait before asking again after a sync snapshot that failed or could not be
  /// used. Each further failure in a row doubles the wait, up to kSnapshotRetryMax, so a
  /// fault that lasts does not turn into a stream of heavy requests. A sync resets it, unless
  /// the new book breaks an invariant at once: such a snapshot could not be used either.
  static constexpr Duration kSnapshotRetryDelay = std::chrono::seconds(1);
  static constexpr Duration kSnapshotRetryMax = std::chrono::seconds(60);
  /// How long the second resync since the last check that passed waits. The first starts at
  /// once, and each one after the second waits twice as long as the one before, up to
  /// kResyncMax. Only a check that passes sets this back: a sync shows that a snapshot could
  /// be joined to the stream, not that the book is right, and a fault that returns after every
  /// sync would otherwise cost a full snapshot each time.
  static constexpr Duration kResyncDelay = std::chrono::seconds(1);
  static constexpr Duration kResyncMax = std::chrono::seconds(60);
  /// The least time between two resyncs asked for by the user. A resync costs a full
  /// snapshot, and a held-down key asks many times a second.
  static constexpr Duration kRequestedResyncSpacing = std::chrono::seconds(10);
  /// How long to stay away from the REST API after a 429 or 418 without a Retry-After.
  static constexpr Duration kRateLimitPause = std::chrono::seconds(60);
  /// Samples and desync events kept in the rolling history.
  static constexpr std::size_t kHistoryCapacity = 120;
  /// How many states of the book are kept for a reference snapshot to be compared with, the
  /// current one included. By the time the REST answer arrives the book has moved on: by 1 to
  /// 3 diffs on binance.us on 2026-12-29. At one diff per 100 ms, 32 states reach back about
  /// 3 s, enough for an answer ten times slower. Each one is a copy of the whole book, at 16
  /// bytes a level, so the number is kept small.
  static constexpr std::size_t kRecentBooks = 32;
  /// After this many checks in a row that could not be lined up with the book, the book is no
  /// longer trusted. One or two can be bad luck with the timing; a book that is never compared
  /// is unproven, however healthy its stream looks.
  static constexpr int kMaxMisalignedInARow = 3;

  /// What a driver has learned about pacing its REST requests. It concerns the address the
  /// requests come from, not the symbol being followed, so when a driver is replaced (a
  /// symbol switch) its pacing is handed to the new one with inherit().
  struct Pacing {
    /// The exchange asked to be left alone until then. Zero when it has not.
    Timestamp rest_blocked_until;
    /// No sync snapshot is asked for before then: the later of the waits in progress, if any.
    Timestamp next_sync_request_at;
    /// How long the next failed sync snapshot waits before its retry.
    Duration retry_delay = kSnapshotRetryDelay;
    /// How long the next resync after a loss of trust waits. Zero after a check has passed.
    Duration resync_delay{0};
    /// When the user last had a resync carried out, for kRequestedResyncSpacing.
    std::optional<Timestamp> last_requested_resync_at;
  };

  FeedDriver(const FeedConfig& config, std::string symbol);

  [[nodiscard]] Pacing pacing() const noexcept {
    return {rest_blocked_until_, next_sync_request_at_, retry_delay_, resync_delay_,
            last_requested_resync_at_};
  }
  /// Takes over another driver's pacing. Meant to be called before the first event. Each
  /// limit ends up the stricter of this driver's own and the one handed over.
  void inherit(const Pacing& previous) noexcept;
  /// Stays away from the REST API until `until`, or until its own limit if that is later.
  void block_rest_until(Timestamp until) noexcept;

  // --- What happened -----------------------------------------------------------------

  DriverActions on_connected(Timestamp at);
  DriverActions on_disconnected(Timestamp at, std::string_view reason);
  DriverActions on_diff(const DepthDiff& diff, Timestamp received_at);
  void on_trade(const PublicTrade& trade, Timestamp received_at);
  DriverActions on_snapshot(std::uint64_t request_id, const DepthSnapshot& snapshot, Timestamp at);
  /// The request failed. `rate_limited` is true for HTTP 429 and 418; `retry_after` is the
  /// Retry-After header, or zero when there was none.
  DriverActions on_snapshot_failed(std::uint64_t request_id, std::string_view error,
                                   bool rate_limited, Duration retry_after, Timestamp at);
  /// Time has passed. Call a few times a second; this is where the periodic work happens:
  /// the stall check, the reconcile schedule, and snapshot retries.
  DriverActions on_tick(Timestamp now);
  /// The user asked for a resync. Ignored within kRequestedResyncSpacing of the last one
  /// that was acted on.
  DriverActions request_resync(Timestamp now);

  // --- What a reader sees ------------------------------------------------------------

  /// The current state, with at most `max_levels` book levels per side. `reconnects` and
  /// `stopped` are the caller's to fill in.
  [[nodiscard]] FeedView view(std::size_t max_levels, Timestamp now);

  [[nodiscard]] const std::string& symbol() const noexcept { return symbol_; }

 private:
  // The most levels per side kept for display.
  static constexpr std::size_t kDisplayLevels = 100;

  // The book as it was at one update ID.
  struct PastBook {
    BookView book;
    // The diff that led to this state from the one before it. Empty for the first state after
    // a sync. It says which levels the exchange has reported on since the state before.
    DepthDiff diff;
  };
  using PastBooks = std::deque<PastBook>;

  void lose_trust(SyncEvent event, DesyncCause cause, Timestamp at);
  void distrust_stream(DesyncCause cause, Timestamp at);
  [[nodiscard]] bool frozen_and_unproven(Timestamp now) const;
  void start_over();
  void forget_old_book();
  void remember_book();
  void record_state(const DepthDiff& diff);
  void maybe_request_sync(Timestamp at, DriverActions& actions);
  void hold_sync_until(Timestamp until);
  void retry_sync_later(Timestamp at);
  void resync_later(Timestamp at);
  bool breaks_invariant(Timestamp at);
  void consider_reference(const DepthSnapshot& reference, Timestamp at);
  void compare(PastBooks::iterator state, const DepthSnapshot& reference, Timestamp at);
  void prune_ghost(PastBooks::iterator state, const GhostLevel& ghost);
  void count_misaligned(std::uint64_t reference_update_id, Timestamp at);

  const FeedConfig config_;
  const std::string symbol_;
  const ReconcileOptions reconcile_options_;
  const InvariantLimits invariant_limits_;

  // The book logic: src/feed/book_sync and src/feed/verifier.
  BookSync book_;
  SyncStateMachine machine_;
  VerifierHistory history_;

  bool connected_ = false;
  // When the last depth diff or trade arrived (or the connection was made). Pings and
  // messages the feed does not read are not counted: a stream that is connected and has
  // stopped sending market data is the case the stall check exists for.
  Timestamp last_message_at_;
  bool stall_reported_ = false;
  Duration retry_delay_ = kSnapshotRetryDelay;
  Duration resync_delay_{0};
  // Whether the latest comparison was of the book now being followed, not of one that a resync
  // has replaced since. The state compared may be some diffs old; the sample's update ID says
  // which one it was.
  bool match_is_current_ = false;
  std::optional<Timestamp> last_requested_resync_at_;

  std::uint64_t next_request_id_ = 1;
  std::optional<std::uint64_t> sync_request_;
  std::optional<std::uint64_t> reference_request_;
  Timestamp next_sync_request_at_;
  Timestamp next_reconcile_at_;
  Timestamp rest_blocked_until_;
  /// A reference snapshot that align() said to hold on to. The next check is put off until one
  /// interval after it arrived, so the stream always has that long to catch up with it.
  std::optional<DepthSnapshot> waiting_reference_;
  /// When a diff last changed the book, or the book was built. Unlike last_message_at_, trades
  /// do not count.
  Timestamp last_applied_at_;
  /// The latest reference request failed. An answer clears it, whatever it says about the book.
  bool check_unanswered_ = false;
  /// Checks since the last comparison, or since the last sync, that could not be lined up.
  int misaligned_in_a_row_ = 0;

  /// The last kRecentBooks states of the book, oldest first. While the book is synced the
  /// newest is the book as it is now; otherwise there are none.
  PastBooks recent_books_;

  BookView shown_book_;
  std::deque<PublicTrade> trades_;
  RateMeter rate_;
  std::string notice_;
};

}  // namespace fauxchange::feed
