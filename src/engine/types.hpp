#pragma once

// Value types the matching engine works with.
//
// Nothing here knows about HTTP, JSON, strings, or time. The API layer converts requests into
// these types and converts the resulting events back into responses.

#include "common/fixed_point.hpp"

#include <cstdint>
#include <vector>

namespace fauxchange::engine {

/// Identifies an order. Assigned by the caller, never by the book, so the same command log
/// always produces the same ids.
using OrderId = std::uint64_t;

/// Identifies the account that owns an order. The book needs it to recognize self-trades.
using AccountId = std::uint32_t;

enum class Side : std::uint8_t { Buy, Sell };

enum class OrderType : std::uint8_t {
  Limit,   // trades at `price` or better; may rest on the book
  Market,  // trades at whatever the book offers; never rests
};

enum class TimeInForce : std::uint8_t {
  GTC,  // good til canceled: the unfilled remainder rests on the book
  IOC,  // immediate or cancel: fill what is possible now, cancel the remainder
  FOK,  // fill or kill: fill the whole quantity now, or nothing at all
};

/// A request to place an order. This is the input to OrderBook::add.
struct Order {
  OrderId id = 0;
  AccountId account = 0;
  Side side = Side::Buy;
  OrderType type = OrderType::Limit;
  /// Applies to limit orders. Market orders ignore it.
  TimeInForce time_in_force = TimeInForce::GTC;
  /// Limit price. Market orders ignore it.
  Price price;
  /// Quantity of the base asset.
  Quantity quantity;

  friend bool operator==(const Order&, const Order&) = default;
};

/// One match between an incoming (taker) order and a resting (maker) order.
struct Trade {
  OrderId maker_order_id = 0;
  OrderId taker_order_id = 0;
  /// Always the maker's price: the resting order sets the price.
  Price price;
  Quantity quantity;
  Side taker_side = Side::Buy;

  friend bool operator==(const Trade&, const Trade&) = default;
};

/// All resting quantity at one price.
struct PriceLevel {
  Price price;
  Quantity quantity;

  friend bool operator==(const PriceLevel&, const PriceLevel&) = default;
};

/// The top of the book, aggregated by price.
struct DepthSnapshot {
  std::vector<PriceLevel> bids;  // best (highest) price first
  std::vector<PriceLevel> asks;  // best (lowest) price first

  friend bool operator==(const DepthSnapshot&, const DepthSnapshot&) = default;
};

}  // namespace fauxchange::engine
