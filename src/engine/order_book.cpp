#include "engine/order_book.hpp"

#include "engine/not_implemented.hpp"

// Every body below is a placeholder that fails loudly. The matching engine is Phase 1 work,
// written by the project owner. Do not fill these in on their behalf (see CLAUDE.md).

namespace fauxchange::engine {

std::vector<Event> OrderBook::add(const Order& /*order*/) {
  // TODO(owner, phase 1): validate, match with price-time priority, rest or cancel the remainder.
  throw NotImplemented("OrderBook::add");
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

DepthSnapshot OrderBook::depth(std::size_t /*max_levels*/) const {
  // TODO(owner, phase 1)
  throw NotImplemented("OrderBook::depth");
}

std::uint64_t OrderBook::state_hash() const {
  // TODO(owner, phase 1): see the requirements on the declaration.
  throw NotImplemented("OrderBook::state_hash");
}

}  // namespace fauxchange::engine
