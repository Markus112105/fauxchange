#pragma once

// Events are the engine's only output. Every command returns the list of events it caused, in
// the order they happened. The API layer turns them into REST responses and stream messages.

#include "common/fixed_point.hpp"
#include "engine/types.hpp"

#include <cstdint>
#include <variant>

namespace fauxchange::engine {

enum class RejectReason : std::uint8_t {
  // None of these is exercised by the Phase 0 tests. Which checks live in the book and which
  // in front of it is a Phase 1 decision; add, rename, or remove values as that settles.
  DuplicateOrderId,
  InvalidQuantity,
  InvalidPrice,
};

/// Why an order left the book without being fully filled.
///
/// The API layer maps UserRequested to order status CANCELED and the other three to EXPIRED.
/// They correspond to Binance's expiry reasons UNFILLED_IOC_QUANTITY_EXPIRED,
/// UNFILLED_FOK_ORDER_EXPIRED and INSUFFICIENT_LIQUIDITY (enums.md, "Expiry Reasons").
enum class CancelReason : std::uint8_t {
  UserRequested,          // OrderBook::cancel
  ImmediateOrCancel,      // the unfilled remainder of an IOC order
  FillOrKill,             // a FOK order that could not be filled in full
  InsufficientLiquidity,  // a market order that ran out of book
};

enum class CancelRejectReason : std::uint8_t {
  UnknownOrder,  // never existed, already filled, or already canceled
};

/// The order passed validation and entered the book's matching process.
struct OrderAccepted {
  OrderId order_id = 0;

  friend bool operator==(const OrderAccepted&, const OrderAccepted&) = default;
};

/// The order was refused. Nothing else happened and the book is unchanged.
struct OrderRejected {
  OrderId order_id = 0;
  RejectReason reason = RejectReason::InvalidQuantity;

  friend bool operator==(const OrderRejected&, const OrderRejected&) = default;
};

/// The order's unfilled `remaining` quantity was removed from the book, or never rested.
struct OrderCanceled {
  OrderId order_id = 0;
  Quantity remaining;
  CancelReason reason = CancelReason::UserRequested;

  friend bool operator==(const OrderCanceled&, const OrderCanceled&) = default;
};

/// A cancel request that could not be honored. The book is unchanged.
struct CancelRejected {
  OrderId order_id = 0;
  CancelRejectReason reason = CancelRejectReason::UnknownOrder;

  friend bool operator==(const CancelRejected&, const CancelRejected&) = default;
};

using Event = std::variant<OrderAccepted, OrderRejected, Trade, OrderCanceled, CancelRejected>;

}  // namespace fauxchange::engine
