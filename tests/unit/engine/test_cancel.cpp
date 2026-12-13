// Engine specification, part 5: canceling orders.
//
// Only an order that is resting on the book can be canceled. Every other id (never seen,
// already filled, already canceled) is rejected and leaves the book unchanged.

#include "engine/support.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace fauxchange::engine;
using namespace fauxchange::engine::testing;

TEST_CASE("canceling a resting order removes it and reports its quantity", "[engine][cancel]") {
  OrderBook book;

  SECTION("a bid") {
    (void)book.add(limit(1, Side::Buy, "100.00", "5"));
    CHECK(book.cancel(1) == Events{canceled(1, "5", CancelReason::UserRequested)});
  }

  SECTION("an ask") {
    (void)book.add(limit(1, Side::Sell, "100.00", "5"));
    CHECK(book.cancel(1) == Events{canceled(1, "5", CancelReason::UserRequested)});
  }

  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());
  CHECK(book.depth(10) == DepthSnapshot{});
}

TEST_CASE("canceling one order leaves the others at its price alone", "[engine][cancel]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "100.00", "2"));
  (void)book.add(limit(3, Side::Sell, "100.00", "4"));

  CHECK(book.cancel(2) == Events{canceled(2, "2", CancelReason::UserRequested)});
  CHECK(book.best_ask() == level("100.00", "5"));

  // The survivors keep their arrival order: 1 before 3.
  CHECK(book.add(limit(4, Side::Buy, "100.00", "2")) ==
        Events{accepted(4), trade(1, 4, "100.00", "1", Side::Buy),
               trade(3, 4, "100.00", "1", Side::Buy)});
}

TEST_CASE("canceling the best level exposes the next one", "[engine][cancel]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Buy, "100.00", "1"));
  (void)book.add(limit(2, Side::Buy, "99.00", "2"));

  CHECK(book.cancel(1) == Events{canceled(1, "1", CancelReason::UserRequested)});
  CHECK(book.best_bid() == level("99.00", "2"));
}

TEST_CASE("canceling a partially filled order reports only the unfilled part", "[engine][cancel]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "5"));
  (void)book.add(limit(2, Side::Buy, "100.00", "2"));  // fills 2 of order 1

  CHECK(book.cancel(1) == Events{canceled(1, "3", CancelReason::UserRequested)});
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("a canceled order can no longer trade", "[engine][cancel]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "5"));
  (void)book.cancel(1);

  // With the ask gone this buy has nothing to match, so it rests.
  CHECK(book.add(limit(2, Side::Buy, "100.00", "5")) == Events{accepted(2)});
  CHECK(book.best_bid() == level("100.00", "5"));
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("canceling an unknown order is rejected", "[engine][cancel]") {
  OrderBook book;

  SECTION("on an empty book") {
    CHECK(book.cancel(42) == Events{cancel_rejected(42)});
  }

  SECTION("an id that was never used") {
    (void)book.add(limit(1, Side::Buy, "100.00", "5"));

    CHECK(book.cancel(42) == Events{cancel_rejected(42)});
    // The rejected cancel changed nothing.
    CHECK(book.best_bid() == level("100.00", "5"));
  }
}

TEST_CASE("an order can be canceled only once", "[engine][cancel]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Buy, "100.00", "5"));

  CHECK(book.cancel(1) == Events{canceled(1, "5", CancelReason::UserRequested)});
  CHECK(book.cancel(1) == Events{cancel_rejected(1)});
}

TEST_CASE("an order that is no longer on the book cannot be canceled", "[engine][cancel]") {
  OrderBook book;

  SECTION("a fully filled resting order") {
    (void)book.add(limit(1, Side::Sell, "100.00", "5"));
    (void)book.add(limit(2, Side::Buy, "100.00", "5"));

    CHECK(book.cancel(1) == Events{cancel_rejected(1)});
  }

  SECTION("a fully filled incoming order") {
    (void)book.add(limit(1, Side::Sell, "100.00", "5"));
    (void)book.add(limit(2, Side::Buy, "100.00", "5"));

    CHECK(book.cancel(2) == Events{cancel_rejected(2)});
  }

  SECTION("an IOC order whose remainder was already canceled") {
    (void)book.add(limit(1, Side::Buy, "100.00", "5", TimeInForce::IOC));

    CHECK(book.cancel(1) == Events{cancel_rejected(1)});
  }

  SECTION("a market order") {
    (void)book.add(limit(1, Side::Sell, "100.00", "1"));
    (void)book.add(market(2, Side::Buy, "5"));

    CHECK(book.cancel(2) == Events{cancel_rejected(2)});
  }
}
