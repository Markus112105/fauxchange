// Engine specification, part 3: market orders.
//
// A market order has no price limit. It takes the best available prices until it is filled
// or the opposite side is empty, and it never rests.
//
// Source for the behavior: Binance's market order FAQ says an order that runs out of
// liquidity "will be partially filled to the extent of available liquidity, and the remaining
// quantity will expire". The engine reports that as OrderCanceled with
// CancelReason::InsufficientLiquidity.

#include "engine/support.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace fauxchange::engine;
using namespace fauxchange::engine::testing;

TEST_CASE("a market buy walks up through several ask levels", "[engine][market]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "101.00", "2"));
  (void)book.add(limit(3, Side::Sell, "102.00", "3"));

  // 4 units: 1 at 100, 2 at 101, 1 at 102. Fully filled, so there is no cancel event.
  CHECK(book.add(market(9, Side::Buy, "4")) ==
        Events{accepted(9), trade(1, 9, "100.00", "1", Side::Buy),
               trade(2, 9, "101.00", "2", Side::Buy), trade(3, 9, "102.00", "1", Side::Buy)});

  CHECK(book.best_ask() == level("102.00", "2"));
  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("a market sell walks down through several bid levels", "[engine][market]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Buy, "100.00", "1"));
  (void)book.add(limit(2, Side::Buy, "99.00", "2"));
  (void)book.add(limit(3, Side::Buy, "98.00", "3"));

  CHECK(book.add(market(9, Side::Sell, "4")) ==
        Events{accepted(9), trade(1, 9, "100.00", "1", Side::Sell),
               trade(2, 9, "99.00", "2", Side::Sell), trade(3, 9, "98.00", "1", Side::Sell)});

  CHECK(book.best_bid() == level("98.00", "2"));
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("a market order respects time priority inside each level", "[engine][market]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "100.00", "1"));
  (void)book.add(limit(3, Side::Sell, "101.00", "1"));

  CHECK(book.add(market(9, Side::Buy, "3")) ==
        Events{accepted(9), trade(1, 9, "100.00", "1", Side::Buy),
               trade(2, 9, "100.00", "1", Side::Buy), trade(3, 9, "101.00", "1", Side::Buy)});
}

TEST_CASE("a market order that exhausts the book has its remainder canceled", "[engine][market]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "101.00", "1"));

  CHECK(book.add(market(9, Side::Buy, "5")) ==
        Events{accepted(9), trade(1, 9, "100.00", "1", Side::Buy),
               trade(2, 9, "101.00", "1", Side::Buy),
               canceled(9, "3", CancelReason::InsufficientLiquidity)});

  // The asks are gone, and the unfilled part of the market order did not become a bid.
  CHECK_FALSE(book.best_ask().has_value());
  CHECK_FALSE(book.best_bid().has_value());
}

// UNVERIFIED against the real exchange: Binance's docs define error -1112 "No orders on book
// for symbol." but do not say which requests return it, so it is not known whether the real
// API answers this case with EXPIRED or with that error. The engine treats it as the general
// rule with nothing to match (accepted, then canceled in full). How the REST layer presents
// it is a Phase 2 decision; see docs/COMPATIBILITY.md.
TEST_CASE("a market order on an empty book is accepted and then canceled in full",
          "[engine][market]") {
  OrderBook book;

  SECTION("buy") {
    CHECK(book.add(market(1, Side::Buy, "2")) ==
          Events{accepted(1), canceled(1, "2", CancelReason::InsufficientLiquidity)});
  }

  SECTION("sell") {
    CHECK(book.add(market(1, Side::Sell, "2")) ==
          Events{accepted(1), canceled(1, "2", CancelReason::InsufficientLiquidity)});
  }

  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("a market order only looks at the opposite side", "[engine][market]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Buy, "100.00", "5"));

  // There are bids but no asks, so a market buy has nothing to trade with.
  CHECK(book.add(market(2, Side::Buy, "1")) ==
        Events{accepted(2), canceled(2, "1", CancelReason::InsufficientLiquidity)});

  CHECK(book.best_bid() == level("100.00", "5"));
  CHECK_FALSE(book.best_ask().has_value());
}
