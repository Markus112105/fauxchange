#pragma once

// What the server holds for GET /api/v3/depth: the configured symbol names and, when the
// config has `seeded_books`, one engine::OrderBook per symbol.
//
// The books are the only place a price level is kept. A level enters a book through
// OrderBook::add() and leaves it through OrderBook::depth(), and through nothing else: there
// is no second table, list or cache of levels, and nothing here stands in for either method.
// Both exist since 2026-12-28: add() for the kind of order a seed order is (a GTC limit order
// that does not cross), and depth(). See the status at the top of engine/order_book.hpp. So
// make_books() fills the books of a config that has `seeded_books`, and the server starts.
// For every other kind of order add() still throws the engine's NotImplemented; no seed
// order is of such a kind.
//
// Architecture rule 4 (one sequenced event log): no log exists yet. By the owner's decision
// for ticket 0001-depth the rule binds once it does; until then the seed orders are applied
// directly, in a fixed order, before the server listens. When the log is built, seeding has
// to be routed through it. See docs/DESIGN.md, "How each rule is enforced today".

#include "common/config.hpp"
#include "engine/events.hpp"
#include "engine/order_book.hpp"
#include "engine/types.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fauxchange::api {

struct Books {
  Books() = default;
  // An OrderBook is constructed in place and never copied or moved: its data members are the
  // owner's to choose. Moving a Books hands over the map's nodes and leaves each book where
  // it is; copying one is not possible.
  Books(const Books&) = delete;
  Books& operator=(const Books&) = delete;
  Books(Books&&) = default;
  Books& operator=(Books&&) = delete;

  /// The configured symbol names, in the order of the config.
  std::vector<std::string> symbols;
  /// One book per configured symbol when the config has `seeded_books`. Empty otherwise.
  std::map<std::string, engine::OrderBook, std::less<>> books;
  /// The config value `seeded_books.last_update_id`, when the config has `seeded_books`.
  /// Always set when `books` is not empty.
  std::optional<std::uint64_t> last_update_id;
};

/// True if `events` is exactly one event and that event is OrderAccepted for `order_id`:
/// what OrderBook::add() must answer for a seed order.
[[nodiscard]] bool is_accepted_alone(const std::vector<engine::Event>& events,
                                     engine::OrderId order_id) noexcept;

/// Builds what the server holds, from a config as parse_config returns it.
///
/// Without `seeded_books`: the symbol names and no book. With it: for each symbol, in the
/// order of the config, a new book receives the symbol's seed orders (seed_orders.hpp)
/// through OrderBook::add(), each of which must be answered with exactly one OrderAccepted
/// for that order; then OrderBook::depth(1) is called once and its result discarded, so that
/// a server that listens can also read. The books are complete when this returns, and nothing
/// changes them afterwards.
///
/// Throws whatever OrderBook::add() or OrderBook::depth() throws, and std::runtime_error
/// naming the symbol and the order number if add() answers a seed order with anything else.
[[nodiscard]] Books make_books(const Config& config);

}  // namespace fauxchange::api
