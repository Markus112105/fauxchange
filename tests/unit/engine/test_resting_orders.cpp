// Engine specification, part 1: orders that do not match, and the read-only views of the book.
//
// Start here. Nothing in this file needs matching logic: an order that does not cross simply
// rests, and best_bid / best_ask / depth report what is resting.

#include "engine/support.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace fauxchange::engine;
using namespace fauxchange::engine::testing;

TEST_CASE("an empty book has no best prices and no depth", "[engine][book]") {
  const OrderBook book;

  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());

  const DepthSnapshot depth = book.depth(10);
  CHECK(depth.bids.empty());
  CHECK(depth.asks.empty());
}

TEST_CASE("a limit order that does not cross rests on the book", "[engine][book]") {
  OrderBook book;

  SECTION("a bid") {
    CHECK(book.add(limit(1, Side::Buy, "100.00", "5")) == Events{accepted(1)});

    CHECK(book.best_bid() == level("100.00", "5"));
    CHECK_FALSE(book.best_ask().has_value());
  }

  SECTION("an ask") {
    CHECK(book.add(limit(1, Side::Sell, "100.00", "5")) == Events{accepted(1)});

    CHECK(book.best_ask() == level("100.00", "5"));
    CHECK_FALSE(book.best_bid().has_value());
  }
}

TEST_CASE("a bid below the best ask and an ask above the best bid both rest", "[engine][book]") {
  OrderBook book;

  CHECK(book.add(limit(1, Side::Buy, "99.00", "1")) == Events{accepted(1)});
  CHECK(book.add(limit(2, Side::Sell, "101.00", "2")) == Events{accepted(2)});
  // One tick away from crossing on each side: still no trade.
  CHECK(book.add(limit(3, Side::Buy, "100.99", "3")) == Events{accepted(3)});
  CHECK(book.add(limit(4, Side::Sell, "101.00", "4")) == Events{accepted(4)});

  CHECK(book.best_bid() == level("100.99", "3"));
  CHECK(book.best_ask() == level("101.00", "6"));
}

TEST_CASE("best bid is the highest bid and best ask is the lowest ask", "[engine][book]") {
  OrderBook book;

  // Deliberately not inserted in price order.
  (void)book.add(limit(1, Side::Buy, "99.00", "1"));
  (void)book.add(limit(2, Side::Buy, "99.50", "2"));
  (void)book.add(limit(3, Side::Buy, "98.00", "3"));

  (void)book.add(limit(4, Side::Sell, "101.00", "4"));
  (void)book.add(limit(5, Side::Sell, "100.50", "5"));
  (void)book.add(limit(6, Side::Sell, "102.00", "6"));

  CHECK(book.best_bid() == level("99.50", "2"));
  CHECK(book.best_ask() == level("100.50", "5"));
}

TEST_CASE("orders at the same price are summed into one level", "[engine][book]") {
  OrderBook book;

  (void)book.add(limit(1, Side::Buy, "100.00", "1.5"));
  (void)book.add(limit(2, Side::Buy, "100.00", "2.5"));
  (void)book.add(limit(3, Side::Buy, "100.00", "0.00000001"));

  CHECK(book.best_bid() == level("100.00", "4.00000001"));

  const DepthSnapshot depth = book.depth(10);
  CHECK(depth.bids == std::vector<PriceLevel>{level("100.00", "4.00000001")});
  CHECK(depth.asks.empty());
}

TEST_CASE("depth lists levels best first and stops at the requested count", "[engine][book]") {
  OrderBook book;

  (void)book.add(limit(1, Side::Buy, "99.00", "1"));
  (void)book.add(limit(2, Side::Buy, "98.00", "2"));
  (void)book.add(limit(3, Side::Buy, "99.00", "3"));
  (void)book.add(limit(4, Side::Buy, "97.00", "4"));

  (void)book.add(limit(5, Side::Sell, "101.00", "5"));
  (void)book.add(limit(6, Side::Sell, "103.00", "6"));
  (void)book.add(limit(7, Side::Sell, "102.00", "7"));

  SECTION("all levels") {
    const DepthSnapshot depth = book.depth(10);
    CHECK(depth.bids ==
          std::vector<PriceLevel>{level("99.00", "4"), level("98.00", "2"), level("97.00", "4")});
    CHECK(depth.asks == std::vector<PriceLevel>{level("101.00", "5"), level("102.00", "7"),
                                                level("103.00", "6")});
  }

  SECTION("limited to the top two levels per side") {
    const DepthSnapshot depth = book.depth(2);
    CHECK(depth.bids == std::vector<PriceLevel>{level("99.00", "4"), level("98.00", "2")});
    CHECK(depth.asks == std::vector<PriceLevel>{level("101.00", "5"), level("102.00", "7")});
  }

  SECTION("zero levels") {
    const DepthSnapshot depth = book.depth(0);
    CHECK(depth.bids.empty());
    CHECK(depth.asks.empty());
  }
}
