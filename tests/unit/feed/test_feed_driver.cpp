// Tests for FeedDriver (src/feed/feed_driver.hpp), the glue that drives BookSync and the
// verifier from what the feed clients deliver.
//
// The driver cannot do anything without BookSync and the verifier, so most of these tests
// carry the [feedspec] tag too. BookSync and the verifier have tests of their own; these show
// that the pieces work together: no I/O is involved, only fixture files and a clock the test
// moves by hand.

#include "common/clock.hpp"
#include "feed/feed_config.hpp"
#include "feed/feed_driver.hpp"
#include "feed/feed_view.hpp"
#include "feed/fixture.hpp"
#include "feed/parse.hpp"
#include "feed/support/fixture_replay.hpp"
#include "feed/sync_state.hpp"
#include "feed/types.hpp"
#include "feed/verifier/history.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>

using fauxchange::Timestamp;
using fauxchange::feed::DepthDiff;
using fauxchange::feed::DepthSnapshot;
using fauxchange::feed::DesyncCause;
using fauxchange::feed::DriverActions;
using fauxchange::feed::FeedConfig;
using fauxchange::feed::FeedDriver;
using fauxchange::feed::FeedView;
using fauxchange::feed::Fixture;
using fauxchange::feed::FixtureKind;
using fauxchange::feed::PublicTrade;
using fauxchange::feed::SnapshotPurpose;
using fauxchange::feed::SnapshotRequest;
using fauxchange::feed::SyncState;
using fauxchange::feed::test::diff_at;
using fauxchange::feed::test::fixture;
using fauxchange::feed::test::level;
using fauxchange::feed::test::Levels;
using fauxchange::feed::test::price;
using fauxchange::feed::test::snapshot_at;

namespace {

constexpr Timestamp kStart = Timestamp::from_millis(1'797'198'000'000);

Timestamp after(std::chrono::milliseconds elapsed) {
  return kStart + elapsed;
}

// The example config with the settings these tests rely on stated outright.
FeedConfig test_config() {
  FeedConfig config = fauxchange::feed::load_feed_config(
      std::filesystem::path(FAUXCHANGE_SOURCE_DIR) / "config" / "viewer.example.jsonc");
  config.symbols = {"TESTUSDT"};
  config.sync_snapshot_limit = 5000;
  config.reconcile.interval = std::chrono::seconds(10);
  config.reconcile.snapshot_limit = 1000;
  config.reconcile.compare_levels = 1;
  config.reconcile.min_match_percent = 100;
  config.invariants.stall_after = std::chrono::seconds(30);
  config.viewer.trade_tape_size = 3;
  return config;
}

// A trade on the driver's symbol. What it trades is of no interest to the tests that use it:
// it is there as a message on the stream.
PublicTrade a_trade(std::uint64_t id) {
  PublicTrade trade;
  trade.symbol = "TESTUSDT";
  trade.trade_id = id;
  trade.price = price("100.00");
  trade.quantity = *fauxchange::Quantity::parse("1.0");
  return trade;
}

// The only snapshot request in `actions`. Fails the test if there is not exactly one.
SnapshotRequest only_request(const DriverActions& actions) {
  REQUIRE(actions.snapshot_requests.size() == 1);
  return actions.snapshot_requests.front();
}

// A driver that has synced from synthetic/sync_basic.jsonl. Its book is as of update 113:
//   bids 99.50 x 0.7, 98.00 x 5.0, 97.00 x 2.0     asks 100.50 x 0.3, 102.00 x 4.0, 103.00 x 6.0
struct SyncedDriver {
  Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver{test_config(), "TESTUSDT"};
  Timestamp synced_at = after(std::chrono::milliseconds(300));

  SyncedDriver() {
    static_cast<void>(driver.on_connected(kStart));
    const SnapshotRequest request = only_request(driver.on_diff(diff_at(source, 0), kStart));
    static_cast<void>(driver.on_diff(diff_at(source, 1), after(std::chrono::milliseconds(100))));
    static_cast<void>(driver.on_diff(diff_at(source, 2), after(std::chrono::milliseconds(200))));
    static_cast<void>(driver.on_snapshot(request.id, snapshot_at(source, 3), synced_at));
    static_cast<void>(driver.on_diff(diff_at(source, 4), synced_at));
    static_cast<void>(driver.on_diff(diff_at(source, 5), synced_at));
    REQUIRE(driver.view(10, synced_at).trustworthy);
  }

  // The exchange's view of the same book, to be edited by a test and handed back as a
  // reference snapshot.
  DepthSnapshot matching_reference() {
    const FeedView view = driver.view(10, synced_at);
    return DepthSnapshot{view.book.update_id, view.book.bids, view.book.asks};
  }

  // Moves time to when a reconcile is due and returns the request the driver makes.
  SnapshotRequest reference_request() {
    const SnapshotRequest request = only_request(driver.on_tick(reconcile_due()));
    REQUIRE(request.purpose == SnapshotPurpose::Reference);
    return request;
  }

  Timestamp reconcile_due() const { return synced_at + std::chrono::seconds(10); }
};

// A diff made by hand that takes a book from update `id - 1` to `id`.
DepthDiff diff_to(std::uint64_t id, Levels bids, Levels asks) {
  DepthDiff diff;
  diff.symbol = "TESTUSDT";
  diff.first_update_id = id;
  diff.final_update_id = id;
  diff.bids = std::move(bids);
  diff.asks = std::move(asks);
  return diff;
}

}  // namespace

// ---------------------------------------------------------------------------------------
// Syncing
// ---------------------------------------------------------------------------------------

TEST_CASE("driver: a new driver has nothing to show and asks for nothing",
          "[feed_driver][feedspec]") {
  FeedDriver driver(test_config(), "TESTUSDT");

  const FeedView view = driver.view(10, kStart);
  CHECK(view.symbol == "TESTUSDT");
  CHECK(view.state == SyncState::Initializing);
  CHECK_FALSE(view.trustworthy);
  CHECK_FALSE(view.connected);
  CHECK(view.book.bids.empty());
  CHECK(view.book.asks.empty());
  CHECK(view.trades.empty());
  CHECK_FALSE(view.match.has_value());
  CHECK(view.desync_total == 0);
  CHECK(driver.on_tick(kStart).snapshot_requests.empty());
}

TEST_CASE("driver: the first buffered diff triggers one snapshot request",
          "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  CHECK(driver.on_connected(kStart).snapshot_requests.empty());  // step 2 comes first

  const SnapshotRequest request = only_request(driver.on_diff(diff_at(source, 0), kStart));
  CHECK(request.purpose == SnapshotPurpose::Sync);
  CHECK(request.limit == 5000);

  // While that request is in flight, more diffs do not cause more requests.
  CHECK(driver.on_diff(diff_at(source, 1), kStart).snapshot_requests.empty());
  CHECK(driver.on_tick(after(std::chrono::seconds(5))).snapshot_requests.empty());

  const FeedView view = driver.view(10, kStart);
  CHECK(view.state == SyncState::Initializing);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.connected);
}

TEST_CASE("driver: the snapshot answer makes the book trusted", "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const SnapshotRequest request = only_request(driver.on_diff(diff_at(source, 0), kStart));
  static_cast<void>(driver.on_diff(diff_at(source, 1), kStart));
  static_cast<void>(driver.on_diff(diff_at(source, 2), kStart));

  static_cast<void>(driver.on_snapshot(request.id, snapshot_at(source, 3), kStart));

  const FeedView view = driver.view(10, kStart);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.trustworthy);
  CHECK(view.book.update_id == 110);
  CHECK(view.book.bids == Levels{level("98.00", "5.0"), level("97.00", "2.0")});
  CHECK(view.book.asks ==
        Levels{level("101.00", "2.0"), level("102.00", "4.0"), level("103.00", "6.0")});

  SECTION("and later diffs show up in the view") {
    static_cast<void>(driver.on_diff(diff_at(source, 4), kStart));
    CHECK(driver.view(10, kStart).book.update_id == 112);
    CHECK(driver.view(10, kStart).book.bids.front() == level("99.50", "0.7"));
  }
  SECTION("and the view holds no more levels than were asked for") {
    CHECK(driver.view(1, kStart).book.bids == Levels{level("98.00", "5.0")});
    CHECK(driver.view(1, kStart).book.asks == Levels{level("101.00", "2.0")});
  }
}

TEST_CASE("driver: a snapshot that is too old is asked for again after a pause",
          "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/snapshot_too_old.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const SnapshotRequest first = only_request(driver.on_diff(diff_at(source, 0), kStart));
  static_cast<void>(driver.on_diff(diff_at(source, 1), kStart));

  // Not at once: an exchange that has just served a stale snapshot may serve it again.
  CHECK(driver.on_snapshot(first.id, snapshot_at(source, 2), kStart).snapshot_requests.empty());
  CHECK_FALSE(driver.view(10, kStart).trustworthy);
  CHECK(driver.on_tick(after(std::chrono::milliseconds(999))).snapshot_requests.empty());

  const SnapshotRequest second = only_request(driver.on_tick(after(std::chrono::seconds(1))));
  CHECK(second.purpose == SnapshotPurpose::Sync);
  CHECK(second.id != first.id);

  static_cast<void>(
      driver.on_snapshot(second.id, snapshot_at(source, 3), after(std::chrono::seconds(1))));
  CHECK(driver.view(10, kStart).trustworthy);
  CHECK(driver.view(10, kStart).book.update_id == 205);
}

TEST_CASE("driver: a failed snapshot request is retried after a pause", "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const SnapshotRequest first = only_request(driver.on_diff(diff_at(source, 0), kStart));

  static_cast<void>(driver.on_snapshot_failed(first.id, "timed out after 10 s", false,
                                              std::chrono::seconds(0), kStart));

  CHECK(driver.view(10, kStart).notice == "snapshot request failed: timed out after 10 s");
  CHECK(driver.on_tick(after(std::chrono::milliseconds(500))).snapshot_requests.empty());
  CHECK(only_request(driver.on_tick(after(std::chrono::seconds(1)))).purpose ==
        SnapshotPurpose::Sync);
}

TEST_CASE("driver: a rate-limited answer keeps it away from the REST API",
          "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const SnapshotRequest first = only_request(driver.on_diff(diff_at(source, 0), kStart));

  // The stream keeps delivering all the while (a message at least every 30 s), so that it is
  // the rate limit holding the requests back and not the stall check ending the tick early.
  SECTION("for as long as Retry-After says") {
    static_cast<void>(
        driver.on_snapshot_failed(first.id, "HTTP 429", true, std::chrono::seconds(45), kStart));

    CHECK(driver.on_tick(after(std::chrono::seconds(1))).snapshot_requests.empty());
    driver.on_trade(a_trade(1), after(std::chrono::seconds(20)));
    CHECK(driver.on_diff(diff_at(source, 1), after(std::chrono::seconds(44)))
              .snapshot_requests.empty());
    const DriverActions just_before = driver.on_tick(after(std::chrono::milliseconds(44'999)));
    CHECK(just_before.snapshot_requests.empty());
    CHECK(just_before.reconnect_reason.empty());
    CHECK(only_request(driver.on_tick(after(std::chrono::seconds(45)))).purpose ==
          SnapshotPurpose::Sync);
  }
  SECTION("for a minute when there is no Retry-After") {
    static_cast<void>(
        driver.on_snapshot_failed(first.id, "HTTP 418", true, std::chrono::seconds(0), kStart));

    driver.on_trade(a_trade(1), after(std::chrono::seconds(25)));
    driver.on_trade(a_trade(2), after(std::chrono::seconds(50)));
    const DriverActions just_before = driver.on_tick(after(std::chrono::seconds(59)));
    CHECK(just_before.snapshot_requests.empty());
    CHECK(just_before.reconnect_reason.empty());
    CHECK(driver.on_tick(after(std::chrono::seconds(60))).snapshot_requests.size() == 1);
  }
}

TEST_CASE("driver pacing: handing it on needs neither book sync nor the verifier", "[pacing]") {
  // pacing(), inherit() and block_rest_until() touch only the driver's own bookkeeping, so
  // this test is not tagged [feedspec].
  FeedDriver first(test_config(), "TESTUSDT");
  CHECK(first.pacing().rest_blocked_until == Timestamp{});
  CHECK(first.pacing().next_sync_request_at == Timestamp{});
  CHECK(first.pacing().retry_delay == FeedDriver::kSnapshotRetryDelay);
  CHECK_FALSE(first.pacing().last_requested_resync_at.has_value());

  // A later limit is never shortened by an earlier one.
  first.block_rest_until(after(std::chrono::seconds(90)));
  first.block_rest_until(after(std::chrono::seconds(60)));
  CHECK(first.pacing().rest_blocked_until == after(std::chrono::seconds(90)));

  FeedDriver::Pacing learned = first.pacing();
  learned.next_sync_request_at = after(std::chrono::seconds(32));
  learned.retry_delay = std::chrono::seconds(16);
  learned.last_requested_resync_at = after(std::chrono::seconds(4));

  FeedDriver second(test_config(), "OTHERUSDT");
  second.inherit(learned);
  const FeedDriver::Pacing handed_on = second.pacing();
  CHECK(handed_on.rest_blocked_until == after(std::chrono::seconds(90)));
  CHECK(handed_on.next_sync_request_at == after(std::chrono::seconds(32)));
  CHECK(handed_on.retry_delay == std::chrono::seconds(16));
  CHECK(handed_on.last_requested_resync_at == after(std::chrono::seconds(4)));

  // Inheriting never loosens a limit either, whichever one it is.
  second.inherit(FeedDriver::Pacing{});
  CHECK(second.pacing().rest_blocked_until == after(std::chrono::seconds(90)));
  CHECK(second.pacing().next_sync_request_at == after(std::chrono::seconds(32)));
  CHECK(second.pacing().retry_delay == std::chrono::seconds(16));
  CHECK(second.pacing().last_requested_resync_at == after(std::chrono::seconds(4)));

  FeedDriver::Pacing earlier = learned;
  earlier.rest_blocked_until = after(std::chrono::seconds(10));
  earlier.next_sync_request_at = after(std::chrono::seconds(10));
  earlier.retry_delay = std::chrono::seconds(2);
  earlier.last_requested_resync_at = after(std::chrono::seconds(1));
  second.inherit(earlier);
  CHECK(second.pacing().rest_blocked_until == after(std::chrono::seconds(90)));
  CHECK(second.pacing().next_sync_request_at == after(std::chrono::seconds(32)));
  CHECK(second.pacing().retry_delay == std::chrono::seconds(16));
  CHECK(second.pacing().last_requested_resync_at == after(std::chrono::seconds(4)));

  // And a stricter limit replaces the driver's own, for each of the four.
  FeedDriver::Pacing stricter;
  stricter.rest_blocked_until = after(std::chrono::seconds(120));
  stricter.next_sync_request_at = after(std::chrono::seconds(40));
  stricter.retry_delay = std::chrono::seconds(32);
  stricter.last_requested_resync_at = after(std::chrono::seconds(9));
  second.inherit(stricter);
  CHECK(second.pacing().rest_blocked_until == after(std::chrono::seconds(120)));
  CHECK(second.pacing().next_sync_request_at == after(std::chrono::seconds(40)));
  CHECK(second.pacing().retry_delay == std::chrono::seconds(32));
  CHECK(second.pacing().last_requested_resync_at == after(std::chrono::seconds(9)));
}

TEST_CASE("driver: what one driver learned about pacing is handed to the next",
          "[feed_driver][feedspec]") {
  // A symbol switch replaces the driver. The exchange's rate limit is on the address the
  // requests come from, not on the symbol, so a pause must not end because the symbol
  // changed, and neither may a retry wait that has grown.
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver first(test_config(), "TESTUSDT");
  static_cast<void>(first.on_connected(kStart));
  const SnapshotRequest refused = only_request(first.on_diff(diff_at(source, 0), kStart));
  static_cast<void>(
      first.on_snapshot_failed(refused.id, "HTTP 429", true, std::chrono::seconds(45), kStart));

  CHECK(first.pacing().rest_blocked_until == after(std::chrono::seconds(45)));
  CHECK(first.pacing().retry_delay == std::chrono::seconds(2));  // one failure so far

  FeedDriver second(test_config(), "TESTUSDT");
  second.inherit(first.pacing());
  static_cast<void>(second.on_connected(after(std::chrono::seconds(1))));

  // Its first buffered diff would otherwise be followed by a snapshot request at once.
  CHECK(
      second.on_diff(diff_at(source, 0), after(std::chrono::seconds(1))).snapshot_requests.empty());
  second.on_trade(a_trade(1), after(std::chrono::seconds(25)));
  CHECK(second.on_diff(diff_at(source, 1), after(std::chrono::seconds(44)))
            .snapshot_requests.empty());
  CHECK(second.on_tick(after(std::chrono::milliseconds(44'999))).snapshot_requests.empty());
  const SnapshotRequest retry = only_request(second.on_tick(after(std::chrono::seconds(45))));
  CHECK(retry.purpose == SnapshotPurpose::Sync);

  // The inherited wait is 2 s, not the 1 s a driver starts with.
  static_cast<void>(second.on_snapshot_failed(retry.id, "timed out", false, std::chrono::seconds(0),
                                              after(std::chrono::seconds(45))));
  CHECK(second.on_tick(after(std::chrono::milliseconds(46'999))).snapshot_requests.empty());
  CHECK(second.on_tick(after(std::chrono::seconds(47))).snapshot_requests.size() == 1);

  SECTION("a later limit is never shortened by an earlier one") {
    second.block_rest_until(after(std::chrono::seconds(90)));
    second.block_rest_until(after(std::chrono::seconds(60)));
    CHECK(second.pacing().rest_blocked_until == after(std::chrono::seconds(90)));
  }
}

TEST_CASE("driver: a retry wait and the spacing of resyncs are handed on too",
          "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver::Pacing learned;
  learned.next_sync_request_at = after(std::chrono::seconds(20));  // a retry wait in progress
  learned.last_requested_resync_at = after(std::chrono::seconds(4));
  // A switch closes the old stream before the new one opens, and both events reach the new
  // driver: "disconnected", then "connected". Nothing handed over may be lost on the way.

  SECTION("the wait the old driver was in is served out, and the screen says why") {
    FeedDriver driver(test_config(), "TESTUSDT");
    driver.inherit(learned);
    static_cast<void>(driver.on_disconnected(after(std::chrono::seconds(5)), "switching streams"));
    static_cast<void>(driver.on_connected(after(std::chrono::seconds(5))));
    CHECK(driver.pacing().next_sync_request_at == after(std::chrono::seconds(20)));

    CHECK(driver.on_diff(diff_at(source, 0), after(std::chrono::seconds(5)))
              .snapshot_requests.empty());
    CHECK(driver.view(10, after(std::chrono::seconds(5))).notice ==
          "waiting before asking for a snapshot again");
    CHECK(driver.on_tick(after(std::chrono::milliseconds(19'999))).snapshot_requests.empty());
    const SnapshotRequest request = only_request(driver.on_tick(after(std::chrono::seconds(20))));

    const Timestamp at = after(std::chrono::seconds(20));
    static_cast<void>(driver.on_diff(diff_at(source, 1), at));
    static_cast<void>(driver.on_diff(diff_at(source, 2), at));
    static_cast<void>(driver.on_snapshot(request.id, snapshot_at(source, 3), at));
    REQUIRE(driver.view(10, at).trustworthy);
    CHECK(driver.view(10, at).notice.empty());
  }
  SECTION("a resync is not carried out too soon after one another driver carried out") {
    learned.next_sync_request_at = Timestamp{};  // no retry wait in progress this time
    FeedDriver driver(test_config(), "TESTUSDT");
    driver.inherit(learned);
    const Timestamp start = after(std::chrono::seconds(5));
    static_cast<void>(driver.on_disconnected(start, "switching streams"));
    static_cast<void>(driver.on_connected(start));
    CHECK(driver.pacing().last_requested_resync_at == after(std::chrono::seconds(4)));
    const SnapshotRequest request = only_request(driver.on_diff(diff_at(source, 0), start));
    static_cast<void>(driver.on_diff(diff_at(source, 1), start));
    static_cast<void>(driver.on_diff(diff_at(source, 2), start));
    static_cast<void>(driver.on_snapshot(request.id, snapshot_at(source, 3), start));
    REQUIRE(driver.view(10, start).trustworthy);

    // The last one was at 4 s, under the old driver. Asked again at 13.999 s: ignored.
    const Timestamp too_soon = after(std::chrono::milliseconds(13'999));
    CHECK(driver.request_resync(too_soon).snapshot_requests.empty());
    CHECK(driver.view(10, too_soon).trustworthy);

    // At 14 s it is carried out.
    const Timestamp later = after(std::chrono::seconds(14));
    static_cast<void>(driver.request_resync(later));
    CHECK_FALSE(driver.view(10, later).trustworthy);
    CHECK(driver.view(10, later).state == SyncState::Resyncing);
  }
}

TEST_CASE("driver: sync snapshots that keep failing are asked for less and less often",
          "[feed_driver][feedspec]") {
  // A snapshot of 5000 levels is the heaviest request the feed makes. Retrying one every
  // second for as long as a fault lasts would by itself exceed the exchange's request
  // budget, so each failure in a row doubles the wait: 1 s, 2 s, 4 s, ... up to a minute.
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  SnapshotRequest request = only_request(driver.on_diff(diff_at(source, 0), kStart));

  Timestamp now = kStart;
  std::uint64_t trade_id = 0;
  const auto fail_and_expect_retry_after = [&](std::chrono::seconds wait) {
    CAPTURE(wait.count());
    static_cast<void>(
        driver.on_snapshot_failed(request.id, "timed out", false, std::chrono::seconds(0), now));
    driver.on_trade(a_trade(++trade_id), now);  // the stream itself is healthy
    CHECK(driver.on_tick(now + (wait - std::chrono::milliseconds(1))).snapshot_requests.empty());
    now = now + wait;
    request = only_request(driver.on_tick(now));
    CHECK(request.purpose == SnapshotPurpose::Sync);
  };

  fail_and_expect_retry_after(std::chrono::seconds(1));
  fail_and_expect_retry_after(std::chrono::seconds(2));
  fail_and_expect_retry_after(std::chrono::seconds(4));
  fail_and_expect_retry_after(std::chrono::seconds(8));
  fail_and_expect_retry_after(std::chrono::seconds(16));

  // The next wait is 32 s. That is longer than the 30 s stall limit, so from here on the
  // stream has to say something in between for the tick to get as far as the retry.
  SECTION("a snapshot that cannot be used counts the same as one that failed") {
    // As of update 50, while the buffered diff starts at 101: updates 51 to 100 are missing.
    DepthSnapshot too_old = snapshot_at(source, 3);
    too_old.last_update_id = 50;
    static_cast<void>(driver.on_snapshot(request.id, too_old, now));
    driver.on_trade(a_trade(++trade_id), now);
    driver.on_trade(a_trade(++trade_id), now + std::chrono::seconds(20));
    CHECK(driver.on_tick(now + std::chrono::milliseconds(31'999)).snapshot_requests.empty());
    CHECK(only_request(driver.on_tick(now + std::chrono::seconds(32))).purpose ==
          SnapshotPurpose::Sync);
  }
  SECTION("the wait never grows beyond a minute") {
    // 32 s and 64 s would be next; the second is capped at 60 s.
    static_cast<void>(
        driver.on_snapshot_failed(request.id, "timed out", false, std::chrono::seconds(0), now));
    driver.on_trade(a_trade(++trade_id), now);
    driver.on_trade(a_trade(++trade_id), now + std::chrono::seconds(20));
    now = now + std::chrono::seconds(32);
    request = only_request(driver.on_tick(now));

    static_cast<void>(
        driver.on_snapshot_failed(request.id, "timed out", false, std::chrono::seconds(0), now));
    driver.on_trade(a_trade(++trade_id), now);
    driver.on_trade(a_trade(++trade_id), now + std::chrono::seconds(25));
    driver.on_trade(a_trade(++trade_id), now + std::chrono::seconds(50));
    CHECK(driver.on_tick(now + std::chrono::milliseconds(59'999)).snapshot_requests.empty());
    CHECK(driver.on_tick(now + std::chrono::seconds(60)).snapshot_requests.size() == 1);
  }
  SECTION("a sync starts the count again") {
    // The rest of the fixture's buffered diffs, then its snapshot (record 3): a book at 110.
    static_cast<void>(driver.on_diff(diff_at(source, 1), now));
    static_cast<void>(driver.on_diff(diff_at(source, 2), now));
    static_cast<void>(driver.on_snapshot(request.id, snapshot_at(source, 3), now));
    REQUIRE(driver.view(10, now).trustworthy);

    // A later gap, and a resync whose first snapshot request fails: back to a 1 s wait.
    const Fixture later = fixture("synthetic/gap.jsonl");
    const SnapshotRequest resync = only_request(driver.on_diff(diff_at(later, 3), now));
    static_cast<void>(
        driver.on_snapshot_failed(resync.id, "timed out", false, std::chrono::seconds(0), now));
    CHECK(driver.on_tick(now + std::chrono::milliseconds(999)).snapshot_requests.empty());
    CHECK(driver.on_tick(now + std::chrono::seconds(1)).snapshot_requests.size() == 1);
  }
}

TEST_CASE("driver: snapshots that break an invariant are asked for less and less often",
          "[feed_driver][feedspec]") {
  // A snapshot can be joined to the stream and still make a book that is plainly wrong. The
  // next one may be no better, so this waits as a failed request does: 1 s, 2 s, 4 s, ...
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  Timestamp now = kStart;
  std::uint64_t id = 500;
  SnapshotRequest request = only_request(driver.on_diff(diff_to(id, {}, {}), now));

  const auto break_and_expect_retry_after = [&](std::chrono::seconds wait) {
    CAPTURE(wait.count());
    const DepthSnapshot crossed{id, {level("101.00", "1.0")}, {level("100.00", "1.0")}};
    CHECK(driver.on_snapshot(request.id, crossed, now).snapshot_requests.empty());
    CHECK_FALSE(driver.view(10, now).trustworthy);
    CHECK(driver.view(10, now).notice == "crossed book");
    // The stream goes on, so there is a diff to join a snapshot to; only the wait holds the
    // request back.
    CHECK(driver.on_diff(diff_to(++id, {}, {}), now).snapshot_requests.empty());
    CHECK(driver.on_tick(now + (wait - std::chrono::milliseconds(1))).snapshot_requests.empty());
    now = now + wait;
    request = only_request(driver.on_tick(now));
    CHECK(request.purpose == SnapshotPurpose::Sync);
  };

  break_and_expect_retry_after(std::chrono::seconds(1));
  break_and_expect_retry_after(std::chrono::seconds(2));
  break_and_expect_retry_after(std::chrono::seconds(4));

  // A snapshot that makes a good book starts the count again.
  const DepthSnapshot good{id, {level("100.00", "1.0")}, {level("101.00", "1.0")}};
  static_cast<void>(driver.on_snapshot(request.id, good, now));
  REQUIRE(driver.view(10, now).trustworthy);
  id += 5;  // a gap
  request = only_request(driver.on_diff(diff_to(id, {}, {}), now));
  break_and_expect_retry_after(std::chrono::seconds(1));
}

namespace {

// A driver on a stream that is healthy except for the gaps a test puts in it.
struct GappyStream {
  FeedDriver driver{test_config(), "TESTUSDT"};
  Timestamp now = kStart;
  std::uint64_t id = 500;

  GappyStream() {
    static_cast<void>(driver.on_connected(now));
    answer(only_request(driver.on_diff(diff_to(id, {}, {}), now)));
  }

  // Answers a request with a snapshot that agrees with the stream.
  void answer(const SnapshotRequest& request) {
    static_cast<void>(driver.on_snapshot(
        request.id, {id, {level("100.00", "1.0")}, {level("101.00", "1.0")}}, now));
    REQUIRE(driver.view(10, now).trustworthy);
  }

  DriverActions gap() {
    id += 5;
    return driver.on_diff(diff_to(id, {}, {}), now);
  }

  void pass_a_check() {
    now = now + std::chrono::seconds(10);
    answer(only_request(driver.on_tick(now)));
    REQUIRE(driver.view(10, now).match->passed);
  }

  // Ticks until `wait` is over and answers the request that must come then, not before.
  void expect_resync_after(std::chrono::seconds wait) {
    CAPTURE(wait.count());
    CHECK_FALSE(driver.view(10, now).trustworthy);
    CHECK(driver.on_tick(now + (wait - std::chrono::milliseconds(1))).snapshot_requests.empty());
    now = now + wait;
    answer(only_request(driver.on_tick(now)));
  }
};

}  // namespace

TEST_CASE("driver: a fault that returns after every sync is resynced less and less often",
          "[feed_driver][feedspec]") {
  // Each sync works, so the retry wait for failed snapshots never grows. What is missing is a
  // check that passed: until there is one, each resync waits longer than the one before.
  GappyStream stream;
  FeedDriver& driver = stream.driver;

  stream.answer(only_request(stream.gap()));  // the first is free
  CHECK(stream.gap().snapshot_requests.empty());
  stream.expect_resync_after(std::chrono::seconds(1));
  CHECK(stream.gap().snapshot_requests.empty());
  stream.expect_resync_after(std::chrono::seconds(2));

  SECTION("whatever the fault is") {
    // Now a diff that crosses the book.
    ++stream.id;
    CHECK(driver.on_diff(diff_to(stream.id, {level("105.00", "1.0")}, {}), stream.now)
              .snapshot_requests.empty());
    static_cast<void>(driver.on_diff(diff_to(++stream.id, {}, {}), stream.now));
    stream.expect_resync_after(std::chrono::seconds(4));

    // And a check that fails.
    stream.now = stream.now + std::chrono::seconds(10);
    const SnapshotRequest check = only_request(driver.on_tick(stream.now));
    static_cast<void>(driver.on_snapshot(
        check.id, {stream.id, {level("100.00", "9.0")}, {level("101.00", "1.0")}}, stream.now));
    CHECK(driver.on_diff(diff_to(++stream.id, {}, {}), stream.now).snapshot_requests.empty());
    stream.expect_resync_after(std::chrono::seconds(8));
  }
  SECTION("up to a minute") {
    for (const int wait : {4, 8, 16, 32, 60, 60}) {
      static_cast<void>(stream.gap());
      driver.on_trade(a_trade(1), stream.now + std::chrono::seconds(wait / 2));
      driver.on_trade(a_trade(2), stream.now + std::chrono::seconds(wait - 1));
      stream.expect_resync_after(std::chrono::seconds(wait));
    }
  }
  SECTION("until a check has passed") {
    stream.pass_a_check();
    stream.answer(only_request(stream.gap()));
    CHECK(stream.gap().snapshot_requests.empty());
    stream.expect_resync_after(std::chrono::seconds(1));
  }
  SECTION("a new connection neither ends the wait nor starts the count again") {
    static_cast<void>(stream.gap());  // the next request is 4 s from now
    static_cast<void>(driver.on_disconnected(stream.now, "reset"));
    static_cast<void>(driver.on_connected(stream.now));
    CHECK(driver.on_diff(diff_to(++stream.id, {}, {}), stream.now).snapshot_requests.empty());
    stream.expect_resync_after(std::chrono::seconds(4));
    CHECK(stream.gap().snapshot_requests.empty());
    stream.expect_resync_after(std::chrono::seconds(8));
  }
  SECTION("a resync asked for by the user starts at once and leaves the count alone") {
    static_cast<void>(driver.request_resync(stream.now));
    stream.answer(only_request(driver.on_diff(diff_to(++stream.id, {}, {}), stream.now)));
    CHECK(stream.gap().snapshot_requests.empty());
    stream.expect_resync_after(std::chrono::seconds(4));
  }
}

TEST_CASE("driver: a book lost over its checks waits its turn after the reconnect too",
          "[feed_driver][feedspec]") {
  GappyStream stream;
  FeedDriver& driver = stream.driver;
  stream.answer(only_request(stream.gap()));  // the free one

  stream.now = stream.now + std::chrono::seconds(10);
  const SnapshotRequest check = only_request(driver.on_tick(stream.now));
  static_cast<void>(driver.on_snapshot(check.id, {stream.id + 50, {}, {}}, stream.now));
  stream.now = stream.now + std::chrono::seconds(10);
  REQUIRE(driver.on_tick(stream.now).reconnect_reason == "depth updates stopped");

  static_cast<void>(driver.on_disconnected(stream.now, "depth updates stopped"));
  static_cast<void>(driver.on_connected(stream.now));
  CHECK(driver.on_diff(diff_to(++stream.id, {}, {}), stream.now).snapshot_requests.empty());
  stream.expect_resync_after(std::chrono::seconds(1));
}

TEST_CASE("driver: of the waits before a sync snapshot the longest counts",
          "[feed_driver][feedspec]") {
  GappyStream stream;
  FeedDriver& driver = stream.driver;
  stream.answer(only_request(stream.gap()));
  for (const int wait : {1, 2, 4}) {
    static_cast<void>(stream.gap());
    stream.expect_resync_after(std::chrono::seconds(wait));
  }

  SECTION("a failed snapshot does not shorten a resync wait") {
    // The wait is taken over while a request is out, and then that request fails.
    static_cast<void>(stream.gap());
    FeedDriver::Pacing pacing = driver.pacing();
    REQUIRE(pacing.next_sync_request_at == stream.now + std::chrono::seconds(8));
    FeedDriver next(test_config(), "TESTUSDT");
    static_cast<void>(next.on_connected(stream.now));
    const SnapshotRequest out = only_request(next.on_diff(diff_to(1, {}, {}), stream.now));
    next.inherit(pacing);
    static_cast<void>(
        next.on_snapshot_failed(out.id, "timed out", false, std::chrono::seconds(0), stream.now));
    CHECK(next.pacing().next_sync_request_at == stream.now + std::chrono::seconds(8));
  }
  SECTION("a resync wait does not shorten a pause the exchange asked for") {
    driver.block_rest_until(stream.now + std::chrono::seconds(20));
    CHECK(stream.gap().snapshot_requests.empty());
    CHECK(driver.on_tick(stream.now + std::chrono::seconds(19)).snapshot_requests.empty());
    CHECK(driver.on_tick(stream.now + std::chrono::seconds(20)).snapshot_requests.size() == 1);
  }
}

TEST_CASE("driver pacing: the wait between resyncs is handed on, and never loosened", "[pacing]") {
  FeedDriver first(test_config(), "TESTUSDT");
  CHECK(first.pacing().resync_delay == std::chrono::seconds(0));

  FeedDriver::Pacing learned;
  learned.resync_delay = std::chrono::seconds(8);
  first.inherit(learned);
  FeedDriver second(test_config(), "OTHERUSDT");
  second.inherit(first.pacing());
  CHECK(second.pacing().resync_delay == std::chrono::seconds(8));

  second.inherit(FeedDriver::Pacing{});
  CHECK(second.pacing().resync_delay == std::chrono::seconds(8));
  learned.resync_delay = std::chrono::seconds(32);
  second.inherit(learned);
  CHECK(second.pacing().resync_delay == std::chrono::seconds(32));
}

TEST_CASE("driver: a switch of symbol does not start the count of resyncs again",
          "[feed_driver][feedspec]") {
  GappyStream old_symbol;
  old_symbol.answer(only_request(old_symbol.gap()));
  static_cast<void>(old_symbol.gap());
  old_symbol.expect_resync_after(std::chrono::seconds(1));

  GappyStream new_symbol;
  new_symbol.now = old_symbol.now;
  new_symbol.driver.inherit(old_symbol.driver.pacing());
  CHECK(new_symbol.gap().snapshot_requests.empty());
  new_symbol.expect_resync_after(std::chrono::seconds(2));
}

// ---------------------------------------------------------------------------------------
// Losing trust and getting it back
// ---------------------------------------------------------------------------------------

TEST_CASE("driver: a gap stops the book being trusted and starts a resync",
          "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/gap.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const SnapshotRequest first = only_request(driver.on_diff(diff_at(source, 0), kStart));
  static_cast<void>(driver.on_snapshot(first.id, snapshot_at(source, 1), kStart));
  static_cast<void>(driver.on_diff(diff_at(source, 2), kStart));
  REQUIRE(driver.view(10, kStart).trustworthy);

  const Timestamp gap_at = after(std::chrono::seconds(2));
  const DriverActions actions = driver.on_diff(diff_at(source, 3), gap_at);  // [407,408]

  // The resync is under way in the same step: the diff that revealed the gap is already
  // buffered, so the snapshot can be asked for at once.
  const SnapshotRequest resync = only_request(actions);
  CHECK(resync.purpose == SnapshotPurpose::Sync);
  CHECK(resync.id != first.id);

  FeedView view = driver.view(10, gap_at);
  CHECK(view.state == SyncState::Resyncing);
  CHECK_FALSE(view.trustworthy);
  REQUIRE(view.last_desync.has_value());
  CHECK(view.last_desync->cause == DesyncCause::Gap);
  CHECK(view.last_desync->at == gap_at);
  CHECK(view.desync_total == 1);
  // The last trusted book is still there for the viewer to show marked as stale.
  CHECK(view.book.update_id == 404);
  CHECK(view.book.bids == Levels{level("20.00", "1.0"), level("19.00", "1.0")});
  CHECK(view.book.asks == Levels{level("21.00", "2.0")});

  static_cast<void>(driver.on_diff(diff_at(source, 4), gap_at));
  static_cast<void>(driver.on_snapshot(resync.id, snapshot_at(source, 5), gap_at));

  view = driver.view(10, gap_at);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.trustworthy);
  CHECK(view.book.update_id == 410);
  CHECK(view.book.bids ==
        Levels{level("20.50", "1.0"), level("20.00", "1.0"), level("19.00", "1.0")});
  CHECK(view.desync_total == 1);  // the history keeps what happened
}

TEST_CASE("driver: a diff that crosses the book stops it being trusted",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;  // best bid 99.50, best ask 100.50
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.synced_at;

  static_cast<void>(driver.on_diff(diff_to(114, {level("100.40", "1.0")}, {}), at));
  CHECK(driver.view(10, at).trustworthy);
  static_cast<void>(driver.on_diff(diff_to(115, {level("100.60", "1.0")}, {}), at));

  const FeedView view = driver.view(10, at);
  CHECK(view.state == SyncState::Resyncing);
  CHECK_FALSE(view.trustworthy);
  REQUIRE(view.last_desync.has_value());
  CHECK(view.last_desync->cause == DesyncCause::CrossedBook);
  CHECK(view.desync_total == 1);
}

TEST_CASE("driver: a lost connection stops the book being trusted until it has resynced",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp lost_at = after(std::chrono::seconds(3));

  static_cast<void>(driver.on_disconnected(lost_at, "closed by the server"));

  FeedView view = driver.view(10, lost_at);
  CHECK(view.state == SyncState::OutOfSync);
  CHECK_FALSE(view.trustworthy);
  CHECK_FALSE(view.connected);
  CHECK(view.last_desync->cause == DesyncCause::ConnectionLost);
  CHECK(view.notice == "no connection: closed by the server");
  CHECK(view.book.update_id == 113);  // the stale book, for display only
  // Nothing is asked of the REST API while there is no stream to join a snapshot to.
  CHECK(driver.on_tick(after(std::chrono::seconds(20))).snapshot_requests.empty());

  const Timestamp back_at = after(std::chrono::seconds(21));
  static_cast<void>(driver.on_connected(back_at));
  CHECK(driver.view(10, back_at).state == SyncState::Resyncing);
  CHECK_FALSE(driver.view(10, back_at).trustworthy);

  // The stream after the break is a different one: sync from scratch.
  const Fixture later = fixture("synthetic/gap.jsonl");
  const SnapshotRequest request = only_request(driver.on_diff(diff_at(later, 3), back_at));
  static_cast<void>(driver.on_diff(diff_at(later, 4), back_at));
  static_cast<void>(driver.on_snapshot(request.id, snapshot_at(later, 5), back_at));

  view = driver.view(10, back_at);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.trustworthy);
  CHECK(view.book.update_id == 410);
  CHECK(view.desync_total == 1);
}

TEST_CASE("driver: a failed attempt to connect before the first sync is not a desync",
          "[feed_driver][feedspec]") {
  FeedDriver driver(test_config(), "TESTUSDT");

  static_cast<void>(driver.on_disconnected(kStart, "connection refused"));

  const FeedView view = driver.view(10, kStart);
  CHECK(view.state == SyncState::Initializing);
  CHECK(view.desync_total == 0);
  CHECK(view.notice == "no connection: connection refused");
}

TEST_CASE("driver: an answer to a request from before a disconnect is ignored",
          "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const SnapshotRequest before = only_request(driver.on_diff(diff_at(source, 0), kStart));
  static_cast<void>(driver.on_diff(diff_at(source, 1), kStart));

  static_cast<void>(driver.on_disconnected(kStart, "reset"));
  static_cast<void>(driver.on_connected(kStart));
  // The diffs that snapshot belonged with are gone. Joining it to the new stream would
  // build a book out of two unrelated halves.
  static_cast<void>(driver.on_snapshot(before.id, snapshot_at(source, 3), kStart));

  CHECK_FALSE(driver.view(10, kStart).trustworthy);
  CHECK(driver.view(10, kStart).book.bids.empty());

  const SnapshotRequest fresh = only_request(driver.on_diff(diff_at(source, 1), kStart));
  CHECK(fresh.id != before.id);
}

TEST_CASE("driver: a requested resync marks the book untrusted at once",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = after(std::chrono::seconds(4));

  // Nothing is buffered yet, so there is nothing to ask a snapshot for.
  CHECK(driver.request_resync(at).snapshot_requests.empty());

  FeedView view = driver.view(10, at);
  CHECK(view.state == SyncState::Resyncing);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.last_desync->cause == DesyncCause::Requested);
  CHECK(view.book.update_id == 113);

  const Fixture later = fixture("synthetic/gap.jsonl");
  const SnapshotRequest request = only_request(driver.on_diff(diff_at(later, 3), at));
  static_cast<void>(driver.on_snapshot(request.id, snapshot_at(later, 5), at));
  CHECK(driver.view(10, at).trustworthy);
}

TEST_CASE("driver: resyncs asked for in quick succession are done once",
          "[feed_driver][feedspec]") {
  // A key held down asks many times a second, and each resync costs a full snapshot. Only
  // the first request in any ten seconds is acted on.
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = after(std::chrono::seconds(4));
  const Fixture later = fixture("synthetic/gap.jsonl");

  static_cast<void>(driver.request_resync(at));
  const SnapshotRequest request = only_request(driver.on_diff(diff_at(later, 3), at));
  static_cast<void>(driver.on_snapshot(request.id, snapshot_at(later, 5), at));
  REQUIRE(driver.view(10, at).trustworthy);
  REQUIRE(driver.view(10, at).desync_total == 1);

  // Asked again 9.999 s later: nothing happens, and the book stays trusted.
  const Timestamp too_soon = at + std::chrono::milliseconds(9'999);
  CHECK(driver.request_resync(too_soon).snapshot_requests.empty());
  FeedView view = driver.view(10, too_soon);
  CHECK(view.trustworthy);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.desync_total == 1);

  // Ten seconds after the first one it is acted on again.
  const Timestamp later_on = at + std::chrono::seconds(10);
  static_cast<void>(driver.request_resync(later_on));
  view = driver.view(10, later_on);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.state == SyncState::Resyncing);
  CHECK(view.desync_total == 2);
}

TEST_CASE("driver: a stalled stream is reported and the connection is replaced",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp last_frame = synced.synced_at;

  CHECK(driver.on_tick(last_frame + std::chrono::milliseconds(29'999)).reconnect_reason.empty());
  CHECK(driver.view(10, last_frame).trustworthy);

  const Timestamp stalled_at = last_frame + std::chrono::seconds(30);
  const DriverActions actions = driver.on_tick(stalled_at);

  CHECK(actions.reconnect_reason == "stream stalled");
  CHECK(actions.snapshot_requests.empty());
  const FeedView view = driver.view(10, stalled_at);
  CHECK(view.state == SyncState::OutOfSync);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.last_desync->cause == DesyncCause::StalledStream);

  // One stall is one reconnect, however many ticks pass before the connection is replaced.
  CHECK(driver.on_tick(stalled_at + std::chrono::seconds(1)).reconnect_reason.empty());
  // The disconnect that follows is the same incident, not a second desync.
  static_cast<void>(driver.on_disconnected(stalled_at + std::chrono::seconds(1), "stream stalled"));
  CHECK(driver.view(10, stalled_at).desync_total == 1);
}

TEST_CASE("driver: a trade shows the stream is alive, as a diff does", "[feed_driver][feedspec]") {
  // "No messages for T seconds" counts market-data messages: depth diffs and trades. Pings
  // are not passed to the driver at all, so a connection that answers pings and has stopped
  // sending data is a stalled stream, not a live one.
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp start = synced.synced_at;

  // A book that is not changing, on a stream that still reports trades.
  driver.on_trade(a_trade(1), start + std::chrono::seconds(20));
  CHECK(driver.on_tick(start + std::chrono::seconds(35)).reconnect_reason.empty());
  driver.on_trade(a_trade(2), start + std::chrono::seconds(40));
  CHECK(driver.on_tick(start + std::chrono::seconds(60)).reconnect_reason.empty());

  CHECK(driver.view(10, start).trustworthy);
  CHECK(driver.view(10, start).desync_total == 0);

  // Thirty seconds after the last of them, with nothing since, the stream has stalled.
  CHECK(driver.on_tick(start + std::chrono::milliseconds(69'999)).reconnect_reason.empty());
  CHECK(driver.on_tick(start + std::chrono::seconds(70)).reconnect_reason == "stream stalled");
  CHECK_FALSE(driver.view(10, start).trustworthy);
}

// ---------------------------------------------------------------------------------------
// Reconciling
// ---------------------------------------------------------------------------------------

TEST_CASE("driver: a reconcile is requested once per interval while the book is trusted",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  // Keep the stream alive so the stall check stays out of this test.
  driver.on_trade(a_trade(1), synced.reconcile_due());

  CHECK(driver.on_tick(synced.synced_at + std::chrono::milliseconds(9'999))
            .snapshot_requests.empty());

  const SnapshotRequest request = only_request(driver.on_tick(synced.reconcile_due()));
  CHECK(request.purpose == SnapshotPurpose::Reference);
  CHECK(request.limit == 1000);
  // Not again while that one is in flight.
  CHECK(
      driver.on_tick(synced.reconcile_due() + std::chrono::seconds(15)).snapshot_requests.empty());
}

TEST_CASE("driver: a matching reference is recorded as the match rate", "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const SnapshotRequest request = synced.reference_request();

  static_cast<void>(
      driver.on_snapshot(request.id, synced.matching_reference(), synced.reconcile_due()));

  const FeedView view = driver.view(10, synced.reconcile_due());
  REQUIRE(view.match.has_value());
  CHECK(view.match->bid_percent == 100);
  CHECK(view.match->ask_percent == 100);
  CHECK(view.match->compare_levels == 1);
  CHECK(view.match->at == synced.reconcile_due());
  CHECK(view.match->passed);
  CHECK(view.match->of_current_book);
  CHECK(view.reconciles_compared == 1);
  CHECK(view.trustworthy);
  CHECK(view.desync_total == 0);
}

TEST_CASE("driver: a reference that disagrees stops the book being trusted and resyncs",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const SnapshotRequest request = synced.reference_request();
  DepthSnapshot reference = synced.matching_reference();
  reference.bids.front().quantity = *fauxchange::Quantity::parse("9.9");  // the best bid differs

  static_cast<void>(driver.on_snapshot(request.id, reference, synced.reconcile_due()));

  const FeedView view = driver.view(10, synced.reconcile_due());
  CHECK(view.state == SyncState::Resyncing);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.last_desync->cause == DesyncCause::ReconcileFailed);
  REQUIRE(view.match.has_value());
  CHECK(view.match->bid_percent == 0);
  CHECK(view.match->ask_percent == 100);
  CHECK_FALSE(view.match->passed);
  CHECK(view.match->of_current_book);  // it is the reason this book is not trusted

  // Once the book has been rebuilt, that rate describes a book that no longer exists. It is
  // still reported, flagged, until the new book has been compared.
  const Timestamp at = synced.reconcile_due();
  const Fixture later = fixture("synthetic/gap.jsonl");
  const SnapshotRequest resync = only_request(driver.on_diff(diff_at(later, 3), at));
  static_cast<void>(driver.on_snapshot(resync.id, snapshot_at(later, 5), at));

  const FeedView rebuilt = driver.view(10, at);
  REQUIRE(rebuilt.trustworthy);
  REQUIRE(rebuilt.match.has_value());
  CHECK(rebuilt.match->bid_percent == 0);
  CHECK_FALSE(rebuilt.match->of_current_book);
}

TEST_CASE("driver: ghost levels found by a passing reconcile are pruned",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const SnapshotRequest request = synced.reference_request();
  // The exchange's book no longer has the bid at 98.00, though it reports 97.00 below it.
  // With one compared level per side the match rate is unaffected.
  DepthSnapshot reference = synced.matching_reference();
  reference.bids.erase(reference.bids.begin() + 1);
  REQUIRE(reference.bids == Levels{level("99.50", "0.7"), level("97.00", "2.0")});

  static_cast<void>(driver.on_snapshot(request.id, reference, synced.reconcile_due()));

  const FeedView view = driver.view(10, synced.reconcile_due());
  CHECK(view.trustworthy);
  CHECK(view.match->passed);
  CHECK(view.book.bids == Levels{level("99.50", "0.7"), level("97.00", "2.0")});
  CHECK(view.book.update_id == 113);
}

TEST_CASE("driver: a reference at another update ID is not a verdict on the book",
          "[feed_driver][feedspec]") {
  // Whatever align() decides to do with it (wait, discard, or try), a snapshot from a
  // different moment must never count against the book.
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const SnapshotRequest request = synced.reference_request();
  DepthSnapshot reference = synced.matching_reference();
  reference.last_update_id += 7;
  reference.bids.front().quantity = *fauxchange::Quantity::parse("9.9");

  static_cast<void>(driver.on_snapshot(request.id, reference, synced.reconcile_due()));

  const FeedView view = driver.view(10, synced.reconcile_due());
  CHECK(view.trustworthy);
  CHECK(view.state == SyncState::Synced);
  CHECK_FALSE(view.match.has_value());
  CHECK(view.reconciles_compared == 0);
  CHECK(view.desync_total == 0);
}

TEST_CASE("driver: a reference the book has moved past is compared with the book as it was",
          "[feed_driver][feedspec]") {
  // By the time the REST answer arrives the stream has usually delivered a few more diffs.
  // Each of these changes the best bid, so the reference matches the book at 113 and no
  // later state of it.
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.reconcile_due();
  const SnapshotRequest request = synced.reference_request();
  DepthSnapshot reference = synced.matching_reference();
  REQUIRE(reference.last_update_id == 113);

  const std::uint64_t behind = GENERATE(std::uint64_t{1}, std::uint64_t{3});
  CAPTURE(behind);
  const std::uint64_t book_at = 113 + behind;
  for (std::uint64_t id = 114; id <= book_at; ++id) {
    const char* quantity = id % 2 == 0 ? "0.8" : "0.9";
    static_cast<void>(driver.on_diff(diff_to(id, {level("99.50", quantity)}, {}), at));
  }

  SECTION("when it matches, the check passes") {
    static_cast<void>(driver.on_snapshot(request.id, reference, at));

    const FeedView view = driver.view(10, at);
    REQUIRE(view.match.has_value());
    CHECK(view.match->passed);
    CHECK(view.match->bid_percent == 100);
    CHECK(view.match->ask_percent == 100);
    CHECK(view.match->update_id == 113);  // what was compared, not what is on screen
    CHECK(view.match->of_current_book);
    CHECK(view.reconciles_compared == 1);
    CHECK(view.reconciles_misaligned == 0);
    CHECK(view.trustworthy);
    CHECK(view.book.update_id == book_at);
    CHECK(view.book.bids.front() == level("99.50", "0.8"));
  }
  SECTION("when it disagrees, the current book is wrong as well") {
    reference.bids.front().quantity = *fauxchange::Quantity::parse("9.9");

    static_cast<void>(driver.on_snapshot(request.id, reference, at));

    const FeedView view = driver.view(10, at);
    CHECK(view.state == SyncState::Resyncing);
    CHECK_FALSE(view.trustworthy);
    CHECK(view.desync_total == 1);
    REQUIRE(view.last_desync.has_value());
    CHECK(view.last_desync->cause == DesyncCause::ReconcileFailed);
    REQUIRE(view.match.has_value());
    CHECK_FALSE(view.match->passed);
    CHECK(view.match->update_id == 113);
    // The resync is real: the next diff asks for a new snapshot.
    CHECK(only_request(driver.on_diff(diff_to(book_at + 1, {}, {}), at)).purpose ==
          SnapshotPurpose::Sync);
  }
}

TEST_CASE("driver: a reference older than the states kept is misaligned",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.reconcile_due();
  const SnapshotRequest request = synced.reference_request();
  const DepthSnapshot reference = synced.matching_reference();

  // The current state is one of those kept, so 113 is the oldest of them after this.
  std::uint64_t id = reference.last_update_id;
  for (std::size_t i = 1; i < FeedDriver::kRecentBooks; ++i)
    static_cast<void>(driver.on_diff(diff_to(++id, {level("99.50", "0.8")}, {}), at));

  SECTION("the oldest state kept is still compared") {
    static_cast<void>(driver.on_snapshot(request.id, reference, at));
    CHECK(driver.view(10, at).reconciles_compared == 1);
    CHECK(driver.view(10, at).reconciles_misaligned == 0);
  }
  SECTION("one diff more and it is gone") {
    static_cast<void>(driver.on_diff(diff_to(++id, {level("99.50", "0.8")}, {}), at));
    static_cast<void>(driver.on_snapshot(request.id, reference, at));
    const FeedView view = driver.view(10, at);
    CHECK(view.reconciles_compared == 0);
    CHECK(view.reconciles_misaligned == 1);
    CHECK_FALSE(view.match.has_value());
    CHECK(view.trustworthy);
  }
}

TEST_CASE("driver: a reference is never compared with a book from before a resync",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const DepthSnapshot old_reference = synced.matching_reference();  // at 113
  const Fixture later = fixture("synthetic/gap.jsonl");
  const Timestamp at = synced.synced_at;

  SECTION("after a gap") {}
  SECTION("after a requested resync") {
    static_cast<void>(driver.request_resync(at));
  }
  SECTION("after a lost connection") {
    static_cast<void>(driver.on_disconnected(at, "reset"));
    static_cast<void>(driver.on_connected(at));
  }
  // [407,408]: a gap for a book still at 113, the first buffered diff for the other two.
  const SnapshotRequest resync = only_request(driver.on_diff(diff_at(later, 3), at));
  static_cast<void>(driver.on_diff(diff_at(later, 4), at));
  static_cast<void>(driver.on_snapshot(resync.id, snapshot_at(later, 5), at));
  REQUIRE(driver.view(10, at).trustworthy);
  const DepthSnapshot new_reference = synced.matching_reference();
  REQUIRE(new_reference.last_update_id == 410);

  // The old book at 113 would match this one in full.
  const Timestamp first_check = synced.reconcile_due();
  const SnapshotRequest first = only_request(driver.on_tick(first_check));
  static_cast<void>(driver.on_snapshot(first.id, old_reference, first_check));
  FeedView view = driver.view(10, first_check);
  CHECK(view.reconciles_compared == 0);
  CHECK(view.reconciles_misaligned == 1);
  CHECK_FALSE(view.match.has_value());
  CHECK(view.trustworthy);

  // The states kept since the resync are used as usual.
  const Timestamp second_check = first_check + std::chrono::seconds(10);
  static_cast<void>(driver.on_diff(diff_to(411, {level("20.50", "7.0")}, {}), second_check));
  const SnapshotRequest second = only_request(driver.on_tick(second_check));
  static_cast<void>(driver.on_snapshot(second.id, new_reference, second_check));
  view = driver.view(10, second_check);
  CHECK(view.reconciles_compared == 1);
  REQUIRE(view.match.has_value());
  CHECK(view.match->update_id == 410);
  CHECK(view.match->passed);
}

TEST_CASE("driver: a ghost found in a past state is pruned from the current book",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.reconcile_due();
  const SnapshotRequest request = synced.reference_request();
  // At 113 the exchange no longer had the bid at 98.00 or the ask at 102.00.
  DepthSnapshot reference = synced.matching_reference();
  reference.bids.erase(reference.bids.begin() + 1);
  reference.asks.erase(reference.asks.begin() + 1);
  REQUIRE(reference.bids == Levels{level("99.50", "0.7"), level("97.00", "2.0")});
  REQUIRE(reference.asks == Levels{level("100.50", "0.3"), level("103.00", "6.0")});

  // Neither ghost is named by the diffs since. The delete of an ask at 98.00 is about the
  // other side of the book, and the best bid goes away.
  static_cast<void>(driver.on_diff(diff_to(114, {level("99.50", "0")}, {level("98.00", "0")}), at));
  static_cast<void>(driver.on_diff(diff_to(115, {level("96.00", "1.0")}, {}), at));
  static_cast<void>(driver.on_snapshot(request.id, reference, at));

  FeedView view = driver.view(10, at);
  REQUIRE(view.match.has_value());
  CHECK(view.match->passed);
  CHECK(view.trustworthy);
  CHECK(view.book.update_id == 115);
  CHECK(view.book.bids == Levels{level("97.00", "2.0"), level("96.00", "1.0")});
  CHECK(view.book.asks == Levels{level("100.50", "0.3"), level("103.00", "6.0")});

  // The states in between were cleaned too. At 114 the ghost at 98.00 would have been the
  // best bid, inside the compared window, and would have failed this comparison.
  const Timestamp next_check = at + std::chrono::seconds(10);
  const SnapshotRequest next = only_request(driver.on_tick(next_check));
  const DepthSnapshot at_114{114, {level("97.00", "2.0")}, reference.asks};
  static_cast<void>(driver.on_snapshot(next.id, at_114, next_check));
  view = driver.view(10, next_check);
  CHECK(view.reconciles_compared == 2);
  CHECK(view.match->update_id == 114);
  CHECK(view.match->passed);
  CHECK(view.trustworthy);
}

TEST_CASE("driver: a ghost the exchange has set again since is kept", "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.reconcile_due();
  const SnapshotRequest request = synced.reference_request();
  DepthSnapshot reference = synced.matching_reference();
  reference.bids.erase(reference.bids.begin() + 1);  // no bid at 98.00 at update 113

  // Any diff that names the level is newer than the reference, whatever quantity it sets.
  const char* quantity = "";
  SECTION("to another quantity") {
    quantity = "4.0";
  }
  SECTION("to the quantity the ghost had") {
    quantity = "5.0";
  }
  static_cast<void>(driver.on_diff(diff_to(114, {level("98.00", quantity)}, {}), at));
  static_cast<void>(driver.on_diff(diff_to(115, {}, {level("104.00", "1.0")}), at));
  static_cast<void>(driver.on_snapshot(request.id, reference, at));

  const FeedView view = driver.view(10, at);
  REQUIRE(view.match.has_value());
  CHECK(view.match->passed);
  CHECK(view.match->update_id == 113);
  CHECK(view.trustworthy);
  CHECK(view.book.bids ==
        Levels{level("99.50", "0.7"), level("98.00", quantity), level("97.00", "2.0")});
}

TEST_CASE("driver: a waiting reference is compared once the book reaches its update ID",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.reconcile_due();
  const SnapshotRequest request = synced.reference_request();
  // As of 115, two updates ahead of the book, which only the second of them makes match.
  DepthSnapshot reference = synced.matching_reference();
  reference.last_update_id = 115;
  reference.bids.front() = level("99.50", "0.9");
  static_cast<void>(driver.on_snapshot(request.id, reference, at));
  static_cast<void>(driver.on_diff(diff_to(114, {level("99.50", "0.8")}, {}), at));
  CHECK(driver.view(10, at).reconciles_compared == 0);

  SECTION("and passes if the book matches it there") {
    static_cast<void>(driver.on_diff(diff_to(115, {level("99.50", "0.9")}, {}), at));
    const FeedView view = driver.view(10, at);
    CHECK(view.reconciles_compared == 1);
    CHECK(view.reconciles_misaligned == 0);
    REQUIRE(view.match.has_value());
    CHECK(view.match->passed);
    CHECK(view.match->update_id == 115);
    CHECK(view.trustworthy);
  }
  SECTION("and fails if the book differs from it there") {
    static_cast<void>(driver.on_diff(diff_to(115, {level("99.50", "0.5")}, {}), at));
    const FeedView view = driver.view(10, at);
    CHECK(view.reconciles_compared == 1);
    CHECK_FALSE(view.trustworthy);
    REQUIRE(view.last_desync.has_value());
    CHECK(view.last_desync->cause == DesyncCause::ReconcileFailed);
  }
}

TEST_CASE("driver: a reference asked for before a resync is dropped", "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const Timestamp at = synced.reconcile_due();
  const SnapshotRequest request = synced.reference_request();
  // It is as of 411, which the book reaches only after the resync, and would fail there.
  const DepthSnapshot old_reference{411, {level("1.00", "1.0")}, {level("2.00", "1.0")}};

  const bool arrived_before = GENERATE(true, false);
  CAPTURE(arrived_before);
  if (arrived_before) static_cast<void>(driver.on_snapshot(request.id, old_reference, at));

  const Fixture later = fixture("synthetic/gap.jsonl");
  const SnapshotRequest resync = only_request(driver.on_diff(diff_at(later, 3), at));
  static_cast<void>(driver.on_diff(diff_at(later, 4), at));
  static_cast<void>(driver.on_snapshot(resync.id, snapshot_at(later, 5), at));
  static_cast<void>(driver.on_diff(diff_to(411, {level("20.50", "7.0")}, {}), at));
  if (!arrived_before) static_cast<void>(driver.on_snapshot(request.id, old_reference, at));

  const FeedView view = driver.view(10, at);
  CHECK(view.book.update_id == 411);
  CHECK(view.trustworthy);
  CHECK(view.reconciles_compared == 0);
  CHECK(view.desync_total == 1);  // the gap
}

TEST_CASE("driver: a reference the stream never reaches ends trust and the connection",
          "[feed_driver][feedspec]") {
  // Depth updates have stopped and trades go on, so the stall check sees a live stream. The
  // reference shows that the exchange's book has moved and the local one has not.
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const SnapshotRequest request = synced.reference_request();
  DepthSnapshot reference = synced.matching_reference();
  reference.last_update_id += 50;
  // The answer is slow. The stream still gets a whole interval to catch up, from here.
  const Timestamp arrived = synced.reconcile_due() + std::chrono::seconds(9);
  static_cast<void>(driver.on_snapshot(request.id, reference, arrived));

  const Timestamp just_before = arrived + std::chrono::milliseconds(9'999);
  driver.on_trade(a_trade(1), just_before);
  DriverActions actions = driver.on_tick(just_before);
  CHECK(actions.reconnect_reason.empty());
  CHECK(actions.snapshot_requests.empty());
  CHECK(driver.view(10, just_before).trustworthy);

  const Timestamp due = arrived + std::chrono::seconds(10);
  actions = driver.on_tick(due);
  CHECK(actions.reconnect_reason == "depth updates stopped");
  CHECK(actions.snapshot_requests.empty());
  const FeedView view = driver.view(10, due);
  CHECK(view.state == SyncState::OutOfSync);
  CHECK_FALSE(view.trustworthy);
  REQUIRE(view.last_desync.has_value());
  CHECK(view.last_desync->cause == DesyncCause::StalledStream);
  CHECK(view.reconciles_misaligned == 1);

  // One incident: one reconnect and one desync.
  CHECK(driver.on_tick(due + std::chrono::seconds(1)).reconnect_reason.empty());
  static_cast<void>(driver.on_disconnected(due + std::chrono::seconds(1), "depth updates stopped"));
  CHECK(driver.view(10, due).desync_total == 1);
}

TEST_CASE("driver: checks that keep missing the book end trust and the connection",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  Timestamp now = synced.synced_at;
  std::uint64_t id = 113;
  // Asks for the next check when it is due and answers it with a snapshot of the book as of
  // `update_id`.
  const auto check_at = [&](std::uint64_t update_id) {
    now = now + std::chrono::seconds(10);
    driver.on_trade(a_trade(1), now);
    const SnapshotRequest request = only_request(driver.on_tick(now));
    DepthSnapshot reference = synced.matching_reference();
    reference.last_update_id = update_id;
    static_cast<void>(driver.on_snapshot(request.id, reference, now));
  };

  check_at(50);  // behind every state kept: misaligned
  check_at(50);
  CHECK(driver.on_tick(now).reconnect_reason.empty());
  CHECK(driver.view(10, now).trustworthy);

  SECTION("the third in a row is one too many") {
    check_at(50);
    CHECK(driver.on_tick(now).reconnect_reason == "checks not aligned with the book");
    const FeedView view = driver.view(10, now);
    CHECK(view.state == SyncState::OutOfSync);
    REQUIRE(view.last_desync.has_value());
    CHECK(view.last_desync->cause == DesyncCause::ChecksMisaligned);
    CHECK(view.notice == "checks not aligned with the book");
    CHECK(view.desync_total == 1);
    CHECK(driver.on_tick(now).reconnect_reason.empty());
  }
  SECTION("a comparison starts the count again") {
    check_at(113);
    REQUIRE(driver.view(10, now).reconciles_compared == 1);
    check_at(50);
    check_at(50);
    CHECK(driver.on_tick(now).reconnect_reason.empty());
    CHECK(driver.view(10, now).trustworthy);
  }
  SECTION("so does a new sync") {
    id = 500;  // a gap
    const SnapshotRequest resync = only_request(driver.on_diff(diff_to(id, {}, {}), now));
    static_cast<void>(driver.on_snapshot(
        resync.id, {id, {level("100.00", "1.0")}, {level("101.00", "1.0")}}, now));
    REQUIRE(driver.view(10, now).trustworthy);
    check_at(50);
    check_at(50);
    CHECK(driver.on_tick(now).reconnect_reason.empty());
    CHECK(driver.view(10, now).trustworthy);
  }
}

TEST_CASE("driver: a book that stands still and cannot be checked is not trusted for long",
          "[feed_driver][feedspec]") {
  // Trades go on throughout, so the plain stall check sees a live stream.
  SyncedDriver synced;  // the last diff arrived at synced_at
  FeedDriver& driver = synced.driver;
  const Timestamp start = synced.synced_at;
  std::uint64_t id = 113;

  // Runs from `from` to `to` seconds after the sync, one trade and one tick a second. Every
  // check is given to `answer`. Returns the second at which a reconnect was asked for, or -1.
  const auto run = [&](int from, int to, bool diffs, const auto& answer) {
    for (int second = from; second <= to; ++second) {
      CAPTURE(second);
      const Timestamp now = start + std::chrono::seconds(second);
      driver.on_trade(a_trade(1), now);
      if (diffs) static_cast<void>(driver.on_diff(diff_to(++id, {}, {}), now));
      const DriverActions actions = driver.on_tick(now);
      if (!actions.reconnect_reason.empty()) {
        CHECK(actions.reconnect_reason == "no depth updates and no answer to checks");
        CHECK(actions.snapshot_requests.empty());
        return second;
      }
      for (const SnapshotRequest& request : actions.snapshot_requests)
        answer(request, now);
    }
    return -1;
  };
  const auto time_out = [&](const SnapshotRequest& request, Timestamp now) {
    static_cast<void>(
        driver.on_snapshot_failed(request.id, "timed out", false, std::chrono::seconds(0), now));
  };
  const auto agree = [&](const SnapshotRequest& request, Timestamp now) {
    static_cast<void>(driver.on_snapshot(request.id, synced.matching_reference(), now));
  };
  const auto check_distrusted = [&](int second) {
    const FeedView view = driver.view(10, start + std::chrono::seconds(second));
    CHECK(view.state == SyncState::OutOfSync);
    CHECK_FALSE(view.trustworthy);
    REQUIRE(view.last_desync.has_value());
    CHECK(view.last_desync->cause == DesyncCause::StalledStream);
    CHECK(view.desync_total == 1);
  };

  SECTION("no diffs and no answers: a stalled stream after stall_after") {
    CHECK(run(1, 100, false, time_out) == 30);
    check_distrusted(30);
    // One incident is one reconnect, and nothing is asked of the REST API meanwhile.
    CHECK(run(31, 100, false, time_out) == -1);
    check_distrusted(100);
  }
  SECTION("no answers while diffs flow: only the REST API is down") {
    CHECK(run(1, 300, true, time_out) == -1);
    CHECK(driver.view(10, start + std::chrono::seconds(300)).trustworthy);
    // The time without a diff is counted from the last one.
    CHECK(run(301, 400, false, time_out) == 330);
  }
  SECTION("no diffs while checks are answered: a quiet symbol") {
    CHECK(run(1, 300, false, agree) == -1);
    CHECK(driver.view(10, start + std::chrono::seconds(300)).trustworthy);
    CHECK(driver.view(10, start + std::chrono::seconds(300)).desync_total == 0);
  }
  SECTION("an answer makes up for an earlier failure") {
    CHECK(run(1, 15, false, time_out) == -1);
    CHECK(run(16, 300, false, agree) == -1);
    CHECK(driver.view(10, start + std::chrono::seconds(300)).trustworthy);
  }
  SECTION("so does a new sync") {
    CHECK(run(1, 25, false, time_out) == -1);
    const Timestamp now = start + std::chrono::seconds(25);
    const SnapshotRequest resync = only_request(driver.on_diff(diff_to(500, {}, {}), now));
    static_cast<void>(driver.on_snapshot(
        resync.id, {500, {level("100.00", "1.0")}, {level("101.00", "1.0")}}, now));
    // Without an answer to its own checks the new book gets its own full stall_after.
    CHECK(run(26, 34, false, time_out) == -1);
    CHECK(driver.view(10, now).trustworthy);
    CHECK(run(35, 100, false, time_out) == 55);
  }
  SECTION("no diffs and a check held back by a pause the exchange asked for") {
    // No request has failed, but none may be sent, so the book is just as unproven.
    CHECK(run(1, 5, false, agree) == -1);
    driver.block_rest_until(start + std::chrono::seconds(120));
    CHECK(run(6, 100, false, agree) == 30);
    check_distrusted(30);
  }
  SECTION("a pause does not matter while diffs flow") {
    driver.block_rest_until(start + std::chrono::seconds(120));
    CHECK(run(1, 119, true, agree) == -1);
    CHECK(driver.view(10, start + std::chrono::seconds(119)).trustworthy);
  }
}

TEST_CASE("driver: a check that failed before a sync says nothing about the new book",
          "[feed_driver][feedspec]") {
  // Checks further apart than the stall limit: the new book stands still for that long before
  // its own first check is due, and nothing about it has gone unanswered.
  FeedConfig config = test_config();
  config.reconcile.interval = std::chrono::seconds(60);
  FeedDriver driver(config, "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  const auto sync = [&](std::uint64_t id, Timestamp at) {
    const SnapshotRequest request = only_request(driver.on_diff(diff_to(id, {}, {}), at));
    static_cast<void>(driver.on_snapshot(
        request.id, {id, {level("100.00", "1.0")}, {level("101.00", "1.0")}}, at));
    REQUIRE(driver.view(10, at).trustworthy);
  };
  sync(500, kStart);

  const Timestamp due = after(std::chrono::seconds(60));
  static_cast<void>(driver.on_diff(diff_to(501, {}, {}), due));
  const SnapshotRequest check = only_request(driver.on_tick(due));
  static_cast<void>(
      driver.on_snapshot_failed(check.id, "timed out", false, std::chrono::seconds(0), due));
  sync(600, due);

  const Timestamp later = due + std::chrono::seconds(45);
  driver.on_trade(a_trade(1), later);
  CHECK(driver.on_tick(later).reconnect_reason.empty());
  CHECK(driver.view(10, later).trustworthy);
}

TEST_CASE("driver: a failed reconcile request is no longer reported once a check has passed",
          "[feed_driver][feedspec]") {
  SyncedDriver synced;
  FeedDriver& driver = synced.driver;
  const SnapshotRequest failed = synced.reference_request();
  static_cast<void>(driver.on_snapshot_failed(failed.id, "timed out", false,
                                              std::chrono::seconds(0), synced.reconcile_due()));
  CHECK(driver.view(10, synced.reconcile_due()).notice == "reconcile request failed: timed out");

  const Timestamp next = synced.reconcile_due() + std::chrono::seconds(10);
  const SnapshotRequest request = only_request(driver.on_tick(next));
  static_cast<void>(driver.on_snapshot(request.id, synced.matching_reference(), next));

  REQUIRE(driver.view(10, next).match.has_value());
  CHECK(driver.view(10, next).notice.empty());
}

// ---------------------------------------------------------------------------------------
// Trades and counters
// ---------------------------------------------------------------------------------------

TEST_CASE("driver: trades fill the tape newest first, up to its size", "[feed_driver][feedspec]") {
  FeedDriver driver(test_config(), "TESTUSDT");  // tape size 3
  const auto trade = [](std::uint64_t id, const char* symbol = "TESTUSDT") {
    PublicTrade result;
    result.symbol = symbol;
    result.trade_id = id;
    result.price = price("100.00");
    result.quantity = *fauxchange::Quantity::parse("1.0");
    return result;
  };

  for (std::uint64_t id = 1; id <= 5; ++id)
    driver.on_trade(trade(id), kStart);
  driver.on_trade(trade(99, "OTHERUSDT"), kStart);  // left over from another symbol

  const FeedView view = driver.view(10, kStart);
  REQUIRE(view.trades.size() == 3);
  CHECK(view.trades[0].trade_id == 5);
  CHECK(view.trades[1].trade_id == 4);
  CHECK(view.trades[2].trade_id == 3);
}

TEST_CASE("driver: a diff for another symbol is not applied", "[feed_driver][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  FeedDriver driver(test_config(), "TESTUSDT");
  static_cast<void>(driver.on_connected(kStart));
  DepthDiff other = diff_at(source, 0);
  other.symbol = "OTHERUSDT";

  // Nothing was buffered for our symbol, so there is nothing to ask a snapshot for.
  CHECK(driver.on_diff(other, kStart).snapshot_requests.empty());
}

// ---------------------------------------------------------------------------------------
// A real recording, end to end
// ---------------------------------------------------------------------------------------

TEST_CASE("driver: the recorded session syncs once and is never distrusted",
          "[feed_driver][feedspec]") {
  // The recording is replayed at its own timestamps. Snapshot requests are answered from the
  // file: the first snapshot record answers the sync request, and each later one answers a
  // reconcile request if one is outstanding when the replay reaches it.
  const Fixture source = fixture("binance_us_btcusdt_2026-12-13.jsonl");
  FeedConfig config = test_config();
  config.symbols = {"BTCUSDT"};
  config.reconcile.compare_levels = 20;
  FeedDriver driver(config, "BTCUSDT");

  std::optional<SnapshotRequest> sync_request;
  std::optional<SnapshotRequest> reference_request;
  const auto note = [&](const DriverActions& actions) {
    CHECK(actions.reconnect_reason.empty());
    for (const SnapshotRequest& request : actions.snapshot_requests) {
      (request.purpose == SnapshotPurpose::Sync ? sync_request : reference_request) = request;
    }
  };

  note(driver.on_connected(source.records.front().received_at));
  bool synced = false;
  std::size_t references_answered = 0;
  for (std::size_t i = 0; i < source.records.size(); ++i) {
    CAPTURE(i);
    const Timestamp at = source.records[i].received_at;
    note(driver.on_tick(at));

    if (source.records[i].kind == FixtureKind::Snapshot) {
      if (!synced) {
        REQUIRE(sync_request.has_value());
        note(driver.on_snapshot(sync_request->id, snapshot_at(source, i), at));
        synced = true;
      } else if (reference_request) {
        note(driver.on_snapshot(reference_request->id, snapshot_at(source, i), at));
        reference_request.reset();
        ++references_answered;
      }
    } else {
      const auto message = fauxchange::feed::parse_stream_message(source.records[i].payload);
      if (const auto* diff = std::get_if<DepthDiff>(&message)) note(driver.on_diff(*diff, at));
      if (const auto* trade = std::get_if<PublicTrade>(&message)) driver.on_trade(*trade, at);
    }
    if (synced) REQUIRE(driver.view(1, at).trustworthy);
  }

  const Timestamp end = source.records.back().received_at;
  const FeedView view = driver.view(20, end);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.book.update_id == 3604888535);
  CHECK(view.book.bids.size() == 20);
  CHECK(view.book.bids.front().price == price("47929.18"));
  CHECK(view.book.asks.front().price == price("47929.57"));
  CHECK(view.trades.size() == 3);  // 11 were recorded; the tape keeps the newest three
  CHECK(view.desync_total == 0);
  CHECK(view.messages_per_second > 0.0);

  // Every reference snapshot in the recording was taken at the update ID the stream had
  // reached by then (the file shows this: each one's lastUpdateId equals the u of the last
  // depth diff recorded before it). So each reference that is answered arrives at the
  // book's own update ID, where
  // align() has no decision to make, and each one is compared. The recording has no gaps,
  // so every comparison matches in full.
  CHECK(references_answered >= 9);
  CHECK(view.reconciles_compared == references_answered);
  CHECK(view.reconciles_misaligned == 0);
  REQUIRE(view.match.has_value());
  CHECK(view.match->bid_percent == 100);
  CHECK(view.match->ask_percent == 100);
  CHECK(view.match->passed);
  CHECK(view.match->of_current_book);
}
