#include "api/books.hpp"

#include "api/seed_orders.hpp"

#include <cstddef>
#include <stdexcept>
#include <variant>

namespace fauxchange::api {

bool is_accepted_alone(const std::vector<engine::Event>& events,
                       engine::OrderId order_id) noexcept {
  if (events.size() != 1) return false;
  const auto* accepted = std::get_if<engine::OrderAccepted>(&events.front());
  return accepted != nullptr && accepted->order_id == order_id;
}

Books make_books(const Config& config) {
  Books result;
  result.symbols.reserve(config.symbols.size());
  for (const SymbolConfig& symbol : config.symbols)
    result.symbols.push_back(symbol.symbol);

  // No seed, no book.
  if (!config.seeded_books) return result;

  result.last_update_id = config.seeded_books->last_update_id;
  for (std::size_t i = 0; i < config.symbols.size(); ++i) {
    const SymbolConfig& symbol = config.symbols[i];
    engine::OrderBook& book = result.books.try_emplace(symbol.symbol).first->second;

    // The seed orders live only for this pass of the loop. Once the book is filled, the book
    // is the only thing that holds them.
    const std::vector<engine::Order> orders =
        seed_orders(config.seeded_books->seed, i, symbol.tick_size, symbol.step_size);
    for (const engine::Order& order : orders) {
      const std::vector<engine::Event> events = book.add(order);
      if (!is_accepted_alone(events, order.id)) {
        throw std::runtime_error("seeded_books: " + symbol.symbol + ": seed order " +
                                 std::to_string(order.id) +
                                 " was not answered with exactly one OrderAccepted for it (" +
                                 std::to_string(events.size()) + " events returned)");
      }
    }

    // Read the book once before the server listens, so that a server that listens can read.
    static_cast<void>(book.depth(1));
  }
  return result;
}

}  // namespace fauxchange::api
