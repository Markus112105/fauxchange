// Engine specification, part 4: time in force for limit orders.
//
//   GTC  the unfilled remainder rests (covered in test_matching.cpp)
//   IOC  fill what is possible now, cancel the remainder
//   FOK  fill everything now or nothing at all
//
// Source: Binance enums.md. IOC: "An order will try to fill the order as much as it can
// before the order expires." FOK: "An order will expire if the full order cannot be filled
// upon execution." Both are accepted first and then expire; neither is a rejection.

#include "engine/support.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace fauxchange::engine;
using namespace fauxchange::engine::testing;

TEST_CASE("an IOC order that fills completely produces only trades", "[engine][tif][ioc]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "5"));

  CHECK(book.add(limit(2, Side::Buy, "100.00", "5", TimeInForce::IOC)) ==
        Events{accepted(2), trade(1, 2, "100.00", "5", Side::Buy)});

  CHECK_FALSE(book.best_ask().has_value());
  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("an IOC order fills what it can and cancels the remainder", "[engine][tif][ioc]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "2"));

  CHECK(book.add(limit(2, Side::Buy, "100.00", "5", TimeInForce::IOC)) ==
        Events{accepted(2), trade(1, 2, "100.00", "2", Side::Buy),
               canceled(2, "3", CancelReason::ImmediateOrCancel)});

  // Unlike GTC, the remainder does not rest.
  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("an IOC order with nothing to match is canceled in full", "[engine][tif][ioc]") {
  OrderBook book;

  SECTION("empty book") {
    CHECK(book.add(limit(1, Side::Buy, "100.00", "5", TimeInForce::IOC)) ==
          Events{accepted(1), canceled(1, "5", CancelReason::ImmediateOrCancel)});
    CHECK_FALSE(book.best_ask().has_value());
  }

  SECTION("the book does not cross its price") {
    (void)book.add(limit(1, Side::Sell, "101.00", "5"));

    CHECK(book.add(limit(2, Side::Buy, "100.00", "5", TimeInForce::IOC)) ==
          Events{accepted(2), canceled(2, "5", CancelReason::ImmediateOrCancel)});
    CHECK(book.best_ask() == level("101.00", "5"));
  }

  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("an IOC order does not trade through its limit price", "[engine][tif][ioc]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "1"));
  (void)book.add(limit(2, Side::Sell, "102.00", "5"));

  CHECK(book.add(limit(3, Side::Buy, "101.00", "3", TimeInForce::IOC)) ==
        Events{accepted(3), trade(1, 3, "100.00", "1", Side::Buy),
               canceled(3, "2", CancelReason::ImmediateOrCancel)});

  CHECK(book.best_ask() == level("102.00", "5"));
}

TEST_CASE("a FOK order that can be filled in full is filled", "[engine][tif][fok]") {
  OrderBook book;

  SECTION("from one resting order") {
    (void)book.add(limit(1, Side::Sell, "100.00", "5"));

    CHECK(book.add(limit(2, Side::Buy, "100.00", "5", TimeInForce::FOK)) ==
          Events{accepted(2), trade(1, 2, "100.00", "5", Side::Buy)});
    CHECK_FALSE(book.best_ask().has_value());
  }

  SECTION("across several orders and price levels") {
    (void)book.add(limit(1, Side::Sell, "100.00", "2"));
    (void)book.add(limit(2, Side::Sell, "100.00", "1"));
    (void)book.add(limit(3, Side::Sell, "101.00", "4"));

    CHECK(book.add(limit(4, Side::Buy, "101.00", "5", TimeInForce::FOK)) ==
          Events{accepted(4), trade(1, 4, "100.00", "2", Side::Buy),
                 trade(2, 4, "100.00", "1", Side::Buy), trade(3, 4, "101.00", "2", Side::Buy)});
    CHECK(book.best_ask() == level("101.00", "2"));
  }

  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("a FOK order that cannot be filled in full does not trade at all", "[engine][tif][fok]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Sell, "100.00", "2"));
  (void)book.add(limit(2, Side::Sell, "101.00", "2"));
  const DepthSnapshot before = book.depth(10);

  SECTION("not enough quantity on the whole book") {
    CHECK(book.add(limit(3, Side::Buy, "101.00", "5", TimeInForce::FOK)) ==
          Events{accepted(3), canceled(3, "5", CancelReason::FillOrKill)});
  }

  SECTION("enough quantity on the book but not at acceptable prices") {
    // 4 units are resting, but only 2 of them at 100 or better.
    CHECK(book.add(limit(3, Side::Buy, "100.00", "3", TimeInForce::FOK)) ==
          Events{accepted(3), canceled(3, "3", CancelReason::FillOrKill)});
  }

  SECTION("one unit short") {
    CHECK(book.add(limit(3, Side::Buy, "101.00", "4.00000001", TimeInForce::FOK)) ==
          Events{accepted(3), canceled(3, "4.00000001", CancelReason::FillOrKill)});
  }

  // Killed means no trace: no partial fill, nothing resting, resting orders untouched.
  CHECK(book.depth(10) == before);
  CHECK_FALSE(book.best_bid().has_value());
}

TEST_CASE("a FOK order on an empty book is canceled in full", "[engine][tif][fok]") {
  OrderBook book;

  CHECK(book.add(limit(1, Side::Sell, "100.00", "1", TimeInForce::FOK)) ==
        Events{accepted(1), canceled(1, "1", CancelReason::FillOrKill)});

  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());
}
