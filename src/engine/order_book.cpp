#include "engine/order_book.hpp"

#include "engine/not_implemented.hpp"

// What is written here and what is not: see STATUS at the top of order_book.hpp.
//
// add() handles one kind of order and depth() is complete. A coding agent wrote both on
// 2026-12-28 at the owner's request, for ticket 0001-depth. Every other body is a placeholder
// that fails loudly. The matching engine is Phase 1 work, written by the project owner. Do not
// fill the rest in on their behalf (see CLAUDE.md).

namespace fauxchange::engine {

namespace {

// The total quantity of the orders resting at one price.
Quantity total_quantity(const std::vector<Order>& orders) {
  Quantity total;  // a default-constructed Quantity is zero
  for (const Order& order : orders) {
    total += order.quantity;
  }
  return total;
}

}  // namespace

std::vector<Event> OrderBook::add(const Order& order) {
  // This method handles exactly one kind of order: a GTC limit order that does not cross,
  // with a positive price, a positive quantity and an id this book has not accepted before.
  // Every other kind is turned away by one of the six checks below, each with NotImplemented.
  // All six come before the first change to the book, so a call that ends in NotImplemented
  // leaves the book as it was. That is not a promise for every exception. If memory runs out
  // (std::bad_alloc) in the insertion after the checks, or while the result is built, the
  // book may already have changed in part or in full: the id recorded, a price level made,
  // the order resting.
  //
  // TODO(owner, phase 1): replace each throw with the real behavior: validate, match with
  // price-time priority, rest or cancel the remainder.

  // The only type besides Limit is Market. A market order never rests. It only matches, and
  // matching is not written.
  if (order.type != OrderType::Limit) {
    throw NotImplemented("OrderBook::add for a market order");
  }

  // The time in force of a limit order is GTC, IOC or FOK. An IOC or FOK order matches what
  // it can and never rests. That is matching too.
  if (order.time_in_force != TimeInForce::GTC) {
    throw NotImplemented("OrderBook::add for an IOC or FOK order");
  }

  // Which orders are refused, and with which RejectReason, is the owner's decision. Until it
  // is made, an order that validation might refuse is not accepted either. Price{} and
  // Quantity{} are zero.
  if (order.price <= Price{}) {
    throw NotImplemented("OrderBook::add for an order whose price is not positive (validation)");
  }
  if (order.quantity <= Quantity{}) {
    throw NotImplemented("OrderBook::add for an order whose quantity is not positive (validation)");
  }
  if (accepted_ids_.contains(order.id)) {
    throw NotImplemented("OrderBook::add for an order id the book already accepted (validation)");
  }

  // Does the order cross? A buy crosses if the lowest ask is at or below its price. A sell
  // crosses if the highest bid is at or above its price. Equal prices cross. A crossing order
  // would trade, and matching is not written.
  if (order.side == Side::Buy) {
    // asks_ is sorted from the lowest price up, so its first entry is the best ask.
    if (!asks_.empty() && asks_.begin()->first <= order.price) {
      throw NotImplemented("OrderBook::add for a limit order that crosses (matching)");
    }
  } else {
    // bids_ is sorted from the lowest price up, so its last entry is the best bid.
    if (!bids_.empty() && bids_.rbegin()->first >= order.price) {
      throw NotImplemented("OrderBook::add for a limit order that crosses (matching)");
    }
  }

  // The order passed every check, so it rests. Remember its id, then put it at the back of
  // the orders at its price: behind every order that arrived there earlier. operator[] makes
  // the price level if this is the first order at that price.
  accepted_ids_.insert(order.id);
  if (order.side == Side::Buy) {
    bids_[order.price].push_back(order);
  } else {
    asks_[order.price].push_back(order);
  }

  // Nothing traded and nothing was canceled, so OrderAccepted is the only event.
  std::vector<Event> events;
  events.push_back(OrderAccepted{order.id});
  return events;
}

std::vector<Event> OrderBook::cancel(OrderId /*order_id*/) {
  // TODO(owner, phase 1): remove a resting order or reject an unknown id.
  throw NotImplemented("OrderBook::cancel");
}

std::optional<PriceLevel> OrderBook::best_bid() const {
  // TODO(owner, phase 1)
  throw NotImplemented("OrderBook::best_bid");
}

std::optional<PriceLevel> OrderBook::best_ask() const {
  // TODO(owner, phase 1)
  throw NotImplemented("OrderBook::best_ask");
}

DepthSnapshot OrderBook::depth(std::size_t max_levels) const {
  DepthSnapshot snapshot;

  // Bids, best first. The best bid is the highest price, which is the last entry of bids_, so
  // walk the map backwards. Stop when the side has max_levels levels; with max_levels 0 that
  // is before the first one.
  for (auto level = bids_.rbegin(); level != bids_.rend(); ++level) {
    if (snapshot.bids.size() == max_levels) break;
    snapshot.bids.push_back(
        PriceLevel{.price = level->first, .quantity = total_quantity(level->second)});
  }

  // Asks, best first. The best ask is the lowest price, which is the first entry of asks_, so
  // walk the map forwards.
  for (auto level = asks_.begin(); level != asks_.end(); ++level) {
    if (snapshot.asks.size() == max_levels) break;
    snapshot.asks.push_back(
        PriceLevel{.price = level->first, .quantity = total_quantity(level->second)});
  }

  return snapshot;
}

std::uint64_t OrderBook::state_hash() const {
  // TODO(owner, phase 1): see the requirements on the declaration.
  throw NotImplemented("OrderBook::state_hash");
}

}  // namespace fauxchange::engine
