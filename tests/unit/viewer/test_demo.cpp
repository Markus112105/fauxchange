// DEMO mode: the placeholder book and the fixture replay behind it.
//
// These are tests of temporary code (src/viewer/demo). They go when it goes; whether
// DEMO mode moves to BookSync or is removed is open (docs/PLAN.md, Phase V).

#include "common/clock.hpp"
#include "feed/feed_view.hpp"
#include "feed/fixture.hpp"
#include "feed/support/feed_printers.hpp"  // IWYU pragma: keep
#include "feed/sync_state.hpp"
#include "feed/types.hpp"
#include "viewer/demo/demo_replay.hpp"
#include "viewer/demo/placeholder_book.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::feed::BookLevel;
using fauxchange::feed::BookView;
using fauxchange::feed::DepthDiff;
using fauxchange::feed::DepthSnapshot;
using fauxchange::feed::FeedView;
using fauxchange::feed::Fixture;
using fauxchange::feed::SyncState;
using fauxchange::viewer::demo::DemoReplay;
using fauxchange::viewer::demo::PlaceholderBook;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {

using Levels = std::vector<BookLevel>;

BookLevel level(const char* price, const char* quantity) {
  return BookLevel{*Price::parse(price), *Quantity::parse(quantity)};
}

// A four-second recording with one record per second:
//   0 s  a diff, before any snapshot
//   1 s  the snapshot: bid 10.00 x 1, ask 11.00 x 1
//   2 s  a diff whose update IDs do not follow on from anything; it sets the bid to 5
//   3 s  a trade
//   4 s  a second snapshot with a different book (a reference, to be ignored)
Fixture small_recording() {
  const std::string text =
      R"({"kind":"meta","format":1,"exchange":"synthetic","symbol":"TESTUSDT","synthetic":true,"description":"demo replay test"})"
      "\n"
      R"({"kind":"stream","t":1000000,"data":{"e":"depthUpdate","E":1000,"s":"TESTUSDT","U":1,"u":2,"b":[["9.00","7.0"]],"a":[]}})"
      "\n"
      R"({"kind":"snapshot","t":2000000,"limit":5000,"data":{"lastUpdateId":5,"bids":[["10.00","1.0"]],"asks":[["11.00","1.0"]]}})"
      "\n"
      R"({"kind":"stream","t":3000000,"data":{"e":"depthUpdate","E":3000,"s":"TESTUSDT","U":900,"u":901,"b":[["10.00","5.0"]],"a":[]}})"
      "\n"
      R"({"kind":"stream","t":4000000,"data":{"e":"trade","E":4000,"s":"TESTUSDT","t":77,"p":"11.00","q":"0.5","T":4000,"m":false,"M":true}})"
      "\n"
      R"({"kind":"snapshot","t":5000000,"limit":100,"data":{"lastUpdateId":901,"bids":[["1.00","1.0"]],"asks":[["2.00","1.0"]]}})"
      "\n";
  return fauxchange::feed::parse_fixture(text, "small_recording");
}

}  // namespace

// ---------------------------------------------------------------------------------------
// PlaceholderBook
// ---------------------------------------------------------------------------------------

TEST_CASE("placeholder book: holds a snapshot and writes diffs into it", "[viewer][demo]") {
  PlaceholderBook book;
  book.load(DepthSnapshot{
      10, {level("10.00", "1"), level("9.00", "2")}, {level("11.00", "1"), level("12.00", "3")}});

  DepthDiff diff;
  diff.final_update_id = 11;
  diff.bids = {level("9.00", "0"), level("9.50", "4")};  // remove one level, add another
  diff.asks = {level("11.00", "2.5")};                   // replace
  book.apply(diff);

  const BookView view = book.top(10);
  CHECK(view.update_id == 11);
  CHECK(view.bids == Levels{level("10.00", "1"), level("9.50", "4")});     // highest first
  CHECK(view.asks == Levels{level("11.00", "2.5"), level("12.00", "3")});  // lowest first

  CHECK(book.top(1).bids == Levels{level("10.00", "1")});
  CHECK(book.top(1).asks == Levels{level("11.00", "2.5")});

  book.clear();
  CHECK(book.top(10).bids.empty());
  CHECK(book.top(10).asks.empty());
}

TEST_CASE("placeholder book: does no sequencing at all", "[viewer][demo]") {
  // This is the difference between it and BookSync, written down as a test so nobody takes
  // it for more than it is: a diff from any point in the stream is written straight in.
  PlaceholderBook book;
  book.load(DepthSnapshot{1000, {level("10.00", "1")}, {level("11.00", "1")}});

  DepthDiff long_ago;
  long_ago.first_update_id = 3;
  long_ago.final_update_id = 4;
  long_ago.bids = {level("10.00", "9")};
  book.apply(long_ago);

  CHECK(book.top(1).bids == Levels{level("10.00", "9")});
  CHECK(book.top(1).update_id == 4);
}

// ---------------------------------------------------------------------------------------
// DemoReplay
// ---------------------------------------------------------------------------------------

TEST_CASE("demo replay: walks through the recording as time passes", "[viewer][demo]") {
  DemoReplay replay(small_recording(), 40);

  replay.advance_to(seconds(0));
  FeedView view = replay.view(10);
  CHECK(view.exchange == "synthetic");
  CHECK(view.symbol == "TESTUSDT");
  CHECK(view.state == SyncState::Initializing);  // no snapshot yet
  CHECK_FALSE(view.trustworthy);
  CHECK(view.book.bids.empty());

  replay.advance_to(milliseconds(999));
  CHECK(replay.view(10).state == SyncState::Initializing);

  replay.advance_to(seconds(1));
  view = replay.view(10);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.book.bids == Levels{level("10.00", "1")});  // the diff from before is not in it
  CHECK(view.book.asks == Levels{level("11.00", "1")});

  replay.advance_to(seconds(2));
  CHECK(replay.view(10).book.bids == Levels{level("10.00", "5")});

  replay.advance_to(seconds(3));
  view = replay.view(10);
  REQUIRE(view.trades.size() == 1);
  CHECK(view.trades.front().trade_id == 77);
  CHECK(view.as_of == fauxchange::Timestamp::from_micros(4'000'000));  // the recording's time
}

TEST_CASE("demo replay: later snapshots in the recording are not used", "[viewer][demo]") {
  DemoReplay replay(small_recording(), 40);

  replay.advance_to(seconds(4));

  // The second snapshot is the kind a verifier compares against. The placeholder has no
  // verifier, and must not quietly replace its book with it either.
  CHECK(replay.view(10).book.bids == Levels{level("10.00", "5")});
}

TEST_CASE("demo replay: never reports a match rate or a desync", "[viewer][demo]") {
  // Nothing is measured in DEMO mode, so no number may be shown as if it had been.
  DemoReplay replay(small_recording(), 40);

  for (int tenth = 0; tenth <= 150; ++tenth) {
    replay.advance_to(milliseconds(tenth * 100));
    const FeedView view = replay.view(10);
    CAPTURE(tenth);
    REQUIRE_FALSE(view.match.has_value());
    REQUIRE(view.reconciles_compared == 0);
    REQUIRE_FALSE(view.last_desync.has_value());
    REQUIRE(view.reconnects == 0);
  }
}

TEST_CASE("demo replay: the end of the recording is shown as stale, then it starts over",
          "[viewer][demo]") {
  DemoReplay replay(small_recording(), 40);

  replay.advance_to(seconds(4));
  FeedView view = replay.view(10);
  CHECK(view.state == SyncState::OutOfSync);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.book.bids == Levels{level("10.00", "5")});  // still there, to be drawn dimmed
  CHECK(view.notice == "demo: the recording has ended and will start over");

  replay.advance_to(seconds(4) + DemoReplay::kEndPause - milliseconds(1));
  CHECK(replay.view(10).state == SyncState::OutOfSync);

  replay.advance_to(seconds(4) + DemoReplay::kEndPause);
  view = replay.view(10);
  CHECK(view.state == SyncState::Initializing);
  CHECK(view.book.bids.empty());
  CHECK(view.trades.empty());
  CHECK(view.notice == "demo: replay 2");

  replay.advance_to(seconds(4) + DemoReplay::kEndPause + seconds(1));
  CHECK(replay.view(10).state == SyncState::Synced);
}

TEST_CASE("demo replay: a requested resync shows RESYNCING, then starts over", "[viewer][demo]") {
  DemoReplay replay(small_recording(), 40);
  replay.advance_to(milliseconds(2500));
  REQUIRE(replay.view(10).state == SyncState::Synced);

  replay.request_resync();

  FeedView view = replay.view(10);
  CHECK(view.state == SyncState::Resyncing);
  CHECK_FALSE(view.trustworthy);
  CHECK(view.book.bids == Levels{level("10.00", "5")});

  replay.advance_to(milliseconds(2500) + DemoReplay::kResyncPause - milliseconds(1));
  CHECK(replay.view(10).state == SyncState::Resyncing);

  replay.advance_to(milliseconds(2500) + DemoReplay::kResyncPause);
  CHECK(replay.view(10).state == SyncState::Initializing);
  CHECK(replay.view(10).book.bids.empty());

  replay.advance_to(milliseconds(2500) + DemoReplay::kResyncPause + seconds(1));
  CHECK(replay.view(10).state == SyncState::Synced);
  CHECK(replay.view(10).book.bids == Levels{level("10.00", "1")});
}

TEST_CASE("demo replay: a long jump in time lands in the right loop", "[viewer][demo]") {
  DemoReplay replay(small_recording(), 40);

  // One loop is the 4 s recording plus the 3 s pause. 16 s is 2 s into the third loop.
  replay.advance_to(seconds(16));

  const FeedView view = replay.view(10);
  CHECK(view.state == SyncState::Synced);
  CHECK(view.notice == "demo: replay 3");
  CHECK(view.book.bids == Levels{level("10.00", "5")});
}

TEST_CASE("demo replay: the tape keeps only as many trades as it is given room for",
          "[viewer][demo]") {
  DemoReplay replay(small_recording(), 0);

  replay.advance_to(seconds(3));

  CHECK(replay.view(10).trades.empty());
}

TEST_CASE("demo replay: an empty recording is refused", "[viewer][demo]") {
  Fixture empty = small_recording();
  empty.records.clear();

  CHECK_THROWS_AS(DemoReplay(empty, 40), fauxchange::feed::FixtureError);
}

TEST_CASE("demo replay: plays the recorded session", "[viewer][demo]") {
  DemoReplay replay(
      fauxchange::feed::load_fixture(std::filesystem::path(FAUXCHANGE_SOURCE_DIR) / "tests" /
                                     "fixtures" / "binance_us_btcusdt_2026-12-13.jsonl"),
      40);

  replay.advance_to(seconds(60));

  const FeedView view = replay.view(15);
  CHECK(view.symbol == "BTCUSDT");
  CHECK(view.exchange == "binance.us");
  CHECK(view.state == SyncState::Synced);
  CHECK(view.book.bids.size() == 15);
  CHECK(view.book.asks.size() == 15);
  CHECK_FALSE(view.trades.empty());
  CHECK(view.messages_per_second > 0.0);
  CHECK_FALSE(view.match.has_value());
}
