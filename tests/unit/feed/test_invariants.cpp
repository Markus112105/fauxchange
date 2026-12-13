// SPECIFICATION for the invariant checks (src/feed/verifier/invariants.hpp). These tests fail
// until the project owner implements them in Phase V; each one fails with a TODO(phase-V)
// message until then.

#include "common/clock.hpp"
#include "feed/support/fixture_replay.hpp"
#include "feed/verifier/invariants.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <optional>

using fauxchange::Timestamp;
using fauxchange::VirtualClock;
using fauxchange::feed::BookFacts;
using fauxchange::feed::check_book;
using fauxchange::feed::InvariantLimits;
using fauxchange::feed::InvariantViolation;
using fauxchange::feed::is_stalled;
using fauxchange::feed::test::price;

namespace {

const InvariantLimits kLimits{std::chrono::seconds(30), 1000};

BookFacts facts(const char* best_bid, const char* best_ask, std::size_t bid_levels = 10,
                std::size_t ask_levels = 10) {
  return BookFacts{price(best_bid), price(best_ask), bid_levels, ask_levels};
}

}  // namespace

// ---------------------------------------------------------------------------------------
// Crossed book
// ---------------------------------------------------------------------------------------

TEST_CASE("invariants: a book with its best bid below its best ask is fine",
          "[verifier][feedspec]") {
  CHECK(check_book(facts("100.00", "100.01"), kLimits) == std::nullopt);
}

TEST_CASE("invariants: a best bid above the best ask is a crossed book", "[verifier][feedspec]") {
  CHECK(check_book(facts("100.02", "100.01"), kLimits) == InvariantViolation::CrossedBook);
}

TEST_CASE("invariants: a best bid equal to the best ask is a crossed book",
          "[verifier][feedspec]") {
  // Two orders at the same price on opposite sides would have traded. A book that shows them
  // both has missed an update.
  CHECK(check_book(facts("100.01", "100.01"), kLimits) == InvariantViolation::CrossedBook);
}

TEST_CASE("invariants: a book with an empty side cannot be crossed", "[verifier][feedspec]") {
  CHECK(check_book(BookFacts{price("100.00"), std::nullopt, 10, 0}, kLimits) == std::nullopt);
  CHECK(check_book(BookFacts{std::nullopt, price("100.01"), 0, 10}, kLimits) == std::nullopt);
  CHECK(check_book(BookFacts{}, kLimits) == std::nullopt);
}

// ---------------------------------------------------------------------------------------
// Level count growing without bound
// ---------------------------------------------------------------------------------------

TEST_CASE("invariants: a side may hold exactly the maximum number of levels",
          "[verifier][feedspec]") {
  CHECK(check_book(facts("100.00", "100.01", 1000, 1000), kLimits) == std::nullopt);
}

TEST_CASE("invariants: one level over the maximum on either side is a violation",
          "[verifier][feedspec]") {
  CHECK(check_book(facts("100.00", "100.01", 1001, 10), kLimits) ==
        InvariantViolation::TooManyLevels);
  CHECK(check_book(facts("100.00", "100.01", 10, 1001), kLimits) ==
        InvariantViolation::TooManyLevels);
}

TEST_CASE("invariants: the limit is per side, not for the two sides together",
          "[verifier][feedspec]") {
  // 700 + 700 is more than 1000 in total, and still fine.
  CHECK(check_book(facts("100.00", "100.01", 700, 700), kLimits) == std::nullopt);
}

TEST_CASE("invariants: a crossed book is reported ahead of too many levels",
          "[verifier][feedspec]") {
  // Both are wrong here. Crossed is the one that says the prices on screen are false.
  CHECK(check_book(facts("100.02", "100.01", 5000, 5000), kLimits) ==
        InvariantViolation::CrossedBook);
}

// ---------------------------------------------------------------------------------------
// Stalled stream
// ---------------------------------------------------------------------------------------

TEST_CASE("invariants: a stream is stalled after stall_after without a frame",
          "[verifier][feedspec]") {
  // The time comes from a Clock the test controls. Nothing in the verifier reads the wall
  // clock, so this test takes no real time.
  VirtualClock clock(Timestamp::from_millis(1'000'000));
  const Timestamp last_frame_at = clock.now();

  CHECK_FALSE(is_stalled(last_frame_at, clock.now(), kLimits));

  clock.advance(std::chrono::milliseconds(29'999));
  CHECK_FALSE(is_stalled(last_frame_at, clock.now(), kLimits));

  clock.advance(std::chrono::milliseconds(1));  // exactly 30 s of silence
  CHECK(is_stalled(last_frame_at, clock.now(), kLimits));

  clock.advance(std::chrono::minutes(5));
  CHECK(is_stalled(last_frame_at, clock.now(), kLimits));
}

TEST_CASE("invariants: a new frame ends the stall", "[verifier][feedspec]") {
  VirtualClock clock(Timestamp::from_millis(1'000'000));
  Timestamp last_frame_at = clock.now();

  clock.advance(std::chrono::seconds(45));
  REQUIRE(is_stalled(last_frame_at, clock.now(), kLimits));

  last_frame_at = clock.now();  // a frame arrives
  CHECK_FALSE(is_stalled(last_frame_at, clock.now(), kLimits));

  clock.advance(std::chrono::seconds(10));
  CHECK_FALSE(is_stalled(last_frame_at, clock.now(), kLimits));
}

TEST_CASE("invariants: the stall threshold comes from the limits", "[verifier][feedspec]") {
  const Timestamp start = Timestamp::from_millis(1'000'000);
  const Timestamp five_seconds_on = start + std::chrono::seconds(5);

  CHECK(is_stalled(start, five_seconds_on, InvariantLimits{std::chrono::seconds(5), 1000}));
  CHECK_FALSE(is_stalled(start, five_seconds_on, InvariantLimits{std::chrono::seconds(6), 1000}));
}

TEST_CASE("invariants: a frame stamped later than now is not a stall", "[verifier][feedspec]") {
  // The network thread stamps frames and the feed thread reads the clock, so `now` can be a
  // few microseconds behind the newest stamp. That is not silence.
  const Timestamp now = Timestamp::from_millis(1'000'000);
  const Timestamp last_frame_at = now + std::chrono::milliseconds(2);

  CHECK_FALSE(is_stalled(last_frame_at, now, kLimits));
}
