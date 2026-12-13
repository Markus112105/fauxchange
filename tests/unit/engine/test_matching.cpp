// Engine specification, part 2: matching limit orders.
//
// Covers the trade price, price-time priority within a level, price priority across levels,
// and partial fills.

#include "engine/support.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace fauxchange::engine;
using namespace fauxchange::engine::testing;

TEST_CASE("a crossing limit order trades at the resting order's price", "[engine][matching]") {
  OrderBook book;

  SECTION("incoming buy above a resting sell") {
    (void)book.add(limit(1, Side::Sell, "100.00", "5"));

    // The buyer was willing to pay 101 but gets the resting price, 100.
    CHECK(book.add(limit(2, Side::Buy, "101.00", "5")) ==
          Events{accepted(2), trade(1, 2, "100.00", "5", Side::Buy)});
  }

  SECTION("incoming sell below a resting buy") {
    (void)book.add(limit(1, Side::Buy, "100.00", "5"));

    // The seller was willing to take 99 but gets the resting price, 100.
    CHECK(book.add(limit(2, Side::Sell, "99.00", "5")) ==
          Events{accepted(2), trade(1, 2, "100.00", "5", Side::Sell)});
  }

  // Both orders are fully filled, so nothing is left on either side.
  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("orders at exactly the same price cross", "[engine][matching]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));

  CHECK(book.add(limit(2, Side::Buy, "100.00", "1")) ==
        Events{accepted(2), trade(1, 2, "100.00", "1", Side::Buy)});
}

TEST_CASE("orders at one price fill in arrival order", "[engine][matching][priority]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "100.00", "2"));
  (void)book.add(limit(3, Side::Sell, "100.00", "3"));

  // 4 units: all of order 1, all of order 2, then 1 unit of order 3.
  CHECK(book.add(limit(4, Side::Buy, "100.00", "4")) ==
        Events{accepted(4), trade(1, 4, "100.00", "1", Side::Buy),
               trade(2, 4, "100.00", "2", Side::Buy), trade(3, 4, "100.00", "1", Side::Buy)});

  CHECK(book.best_ask() == level("100.00", "2"));
  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("time priority is arrival order and has nothing to do with order ids",
          "[engine][matching][priority]") {
  OrderBook book;
  (void)book.add(limit(30, Side::Buy, "100.00", "1"));
  (void)book.add(limit(10, Side::Buy, "100.00", "1"));
  (void)book.add(limit(20, Side::Buy, "100.00", "1"));

  CHECK(book.add(limit(99, Side::Sell, "100.00", "3")) ==
        Events{accepted(99), trade(30, 99, "100.00", "1", Side::Sell),
               trade(10, 99, "100.00", "1", Side::Sell), trade(20, 99, "100.00", "1", Side::Sell)});
}

TEST_CASE("a larger order does not jump the queue", "[engine][matching][priority]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "100.00", "50"));

  CHECK(book.add(limit(3, Side::Buy, "100.00", "1")) ==
        Events{accepted(3), trade(1, 3, "100.00", "1", Side::Buy)});
}

TEST_CASE("a better price beats an earlier time", "[engine][matching][priority]") {
  OrderBook book;

  SECTION("asks: the lowest price fills first") {
    (void)book.add(limit(1, Side::Sell, "101.00", "1"));  // earlier, worse price
    (void)book.add(limit(2, Side::Sell, "100.00", "1"));  // later, better price

    CHECK(book.add(limit(3, Side::Buy, "101.00", "2")) ==
          Events{accepted(3), trade(2, 3, "100.00", "1", Side::Buy),
                 trade(1, 3, "101.00", "1", Side::Buy)});
  }

  SECTION("bids: the highest price fills first") {
    (void)book.add(limit(1, Side::Buy, "99.00", "1"));   // earlier, worse price
    (void)book.add(limit(2, Side::Buy, "100.00", "1"));  // later, better price

    CHECK(book.add(limit(3, Side::Sell, "99.00", "2")) ==
          Events{accepted(3), trade(2, 3, "100.00", "1", Side::Sell),
                 trade(1, 3, "99.00", "1", Side::Sell)});
  }
}

TEST_CASE("price first and then time across several levels", "[engine][matching][priority]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "101.00", "1"));
  (void)book.add(limit(2, Side::Sell, "100.00", "1"));
  (void)book.add(limit(3, Side::Sell, "101.00", "1"));
  (void)book.add(limit(4, Side::Sell, "100.00", "1"));

  // Level 100 in arrival order (2, 4), then level 101 in arrival order (1, 3).
  CHECK(book.add(limit(5, Side::Buy, "101.00", "4")) ==
        Events{accepted(5), trade(2, 5, "100.00", "1", Side::Buy),
               trade(4, 5, "100.00", "1", Side::Buy), trade(1, 5, "101.00", "1", Side::Buy),
               trade(3, 5, "101.00", "1", Side::Buy)});
}

TEST_CASE("an incoming order larger than the book rests its remainder",
          "[engine][matching][partial]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "3"));

  CHECK(book.add(limit(2, Side::Buy, "100.00", "5")) ==
        Events{accepted(2), trade(1, 2, "100.00", "3", Side::Buy)});

  // The 2 unfilled units become the best bid, at the order's own limit price.
  CHECK(book.best_bid() == level("100.00", "2"));
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("a resting order larger than the incoming order keeps its remainder",
          "[engine][matching][partial]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "5"));

  CHECK(book.add(limit(2, Side::Buy, "100.00", "2")) ==
        Events{accepted(2), trade(1, 2, "100.00", "2", Side::Buy)});

  CHECK(book.best_ask() == level("100.00", "3"));
  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("a partially filled resting order keeps its place in the queue",
          "[engine][matching][partial]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "5"));
  (void)book.add(limit(2, Side::Sell, "100.00", "5"));

  CHECK(book.add(limit(3, Side::Buy, "100.00", "3")) ==
        Events{accepted(3), trade(1, 3, "100.00", "3", Side::Buy)});

  // Order 1 still has 2 units and is still ahead of order 2.
  CHECK(book.add(limit(4, Side::Buy, "100.00", "4")) ==
        Events{accepted(4), trade(1, 4, "100.00", "2", Side::Buy),
               trade(2, 4, "100.00", "2", Side::Buy)});

  CHECK(book.best_ask() == level("100.00", "3"));
}

TEST_CASE("a limit order stops matching at its limit price", "[engine][matching][partial]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "101.00", "1"));
  (void)book.add(limit(3, Side::Sell, "102.00", "1"));

  // Willing to pay up to 101: takes levels 100 and 101, never 102.
  CHECK(book.add(limit(4, Side::Buy, "101.00", "3")) ==
        Events{accepted(4), trade(1, 4, "100.00", "1", Side::Buy),
               trade(2, 4, "101.00", "1", Side::Buy)});

  CHECK(book.best_bid() == level("101.00", "1"));
  CHECK(book.best_ask() == level("102.00", "1"));
}

TEST_CASE("fills are exact down to the smallest unit", "[engine][matching][partial]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "0.00000100", "0.00000003"));

  CHECK(book.add(limit(2, Side::Buy, "0.00000100", "0.00000001")) ==
        Events{accepted(2), trade(1, 2, "0.00000100", "0.00000001", Side::Buy)});

  CHECK(book.best_ask() == level("0.00000100", "0.00000002"));
}
