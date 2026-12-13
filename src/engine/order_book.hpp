#pragma once

// OrderBook: a price-time-priority limit order book for one symbol.
//
// STATUS: interface only. Every method body in order_book.cpp throws NotImplemented. The
// matching logic is written by the project owner in Phase 1 and must not be filled in by
// anyone else (see CLAUDE.md).
//
// The contract below is what tests/unit/engine checks. If you decide a rule should be
// different, change the test and this comment together.
//
// Determinism
//   The book is single-threaded and reads no clock, no random source, and no global state.
//   The same sequence of add() and cancel() calls on a fresh book always returns the same
//   events and ends in the same state. "Time" in price-time priority is arrival order.
//
// add(order)
//   Returns the events the order caused, in order:
//     1. OrderAccepted, or OrderRejected (then nothing else, and the book is unchanged).
//     2. One Trade per resting order matched, in execution order.
//     3. OrderCanceled, if an unfilled remainder was dropped instead of resting.
//   Matching takes the best-priced opposite level first and, within a level, the order that
//   arrived first. The trade price is always the resting order's price.
//
//   Limit GTC   matches while its price crosses; the remainder rests.
//   Limit IOC   matches while its price crosses; the remainder is canceled
//               (CancelReason::ImmediateOrCancel). Never rests.
//   Limit FOK   matches only if the whole quantity can be filled at once at acceptable
//               prices; otherwise no trades and the whole order is canceled
//               (CancelReason::FillOrKill). Never rests.
//   Market      matches at any price until filled or the opposite side is empty; the
//               remainder is canceled (CancelReason::InsufficientLiquidity). Never rests.
//               On an empty opposite side that means: accepted, then canceled in full.
//
// cancel(order_id)
//   A resting order, partially filled or not, is removed: OrderCanceled with its unfilled
//   remainder and CancelReason::UserRequested. Anything else (never existed, already filled,
//   already canceled) gives CancelRejected with CancelRejectReason::UnknownOrder.
//
// Not specified yet (Phase 1 decisions for the owner)
//   Self-trade handling, order validation and the RejectReason values, symbol filters, and
//   whether account balances are covered by state_hash() here or in a separate component.

#include "engine/events.hpp"
#include "engine/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace fauxchange::engine {

class OrderBook {
 public:
  /// Places an order. See the contract at the top of this file.
  ///
  /// Returning a vector allocates on every call. That keeps the interface simple to test; if
  /// the allocation shows up in the benchmark, switch to appending to a caller-owned buffer.
  [[nodiscard]] std::vector<Event> add(const Order& order);

  /// Cancels a resting order. See the contract at the top of this file.
  [[nodiscard]] std::vector<Event> cancel(OrderId order_id);

  /// Highest bid price and the total quantity resting at it, or nullopt if there are no bids.
  [[nodiscard]] std::optional<PriceLevel> best_bid() const;

  /// Lowest ask price and the total quantity resting at it, or nullopt if there are no asks.
  [[nodiscard]] std::optional<PriceLevel> best_ask() const;

  /// Up to `max_levels` price levels per side, best first, quantities summed per price.
  [[nodiscard]] DepthSnapshot depth(std::size_t max_levels) const;

  /// A hash of the complete book state, used by the determinism tests.
  ///
  /// Requirements: two books that received the same commands return the same value, on every
  /// run and on every platform. So it must be computed from the logical state in a fixed
  /// order with a fixed algorithm, never from pointers, container iteration order of
  /// unordered maps, or std::hash (whose results differ between standard libraries).
  [[nodiscard]] std::uint64_t state_hash() const;

 private:
  // No data members yet on purpose. Choosing the data structure is Phase 1 work.
};

}  // namespace fauxchange::engine
