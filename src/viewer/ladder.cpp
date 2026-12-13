#include "viewer/ladder.hpp"

#include "viewer/format.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace fauxchange::viewer {

namespace {

// Running totals stop at the largest value the type holds. A book deep enough to pass it
// would otherwise wrap around to a negative total.
Quantity add_saturating(Quantity total, Quantity more) noexcept {
  constexpr std::int64_t largest = std::numeric_limits<std::int64_t>::max();
  if (more.raw() > 0 && total.raw() > largest - more.raw()) return Quantity::from_raw(largest);
  return Quantity::from_raw(total.raw() + more.raw());
}

std::vector<LadderRow> rows_of(const std::vector<feed::BookLevel>& levels, std::size_t depth,
                               Ladder& ladder) {
  std::vector<LadderRow> rows;
  rows.reserve(std::min(depth, levels.size()));
  Quantity running;
  for (std::size_t i = 0; i < levels.size() && i < depth; ++i) {
    running = add_saturating(running, levels[i].quantity);
    rows.push_back(LadderRow{levels[i].price, levels[i].quantity, running});

    ladder.largest = std::max(ladder.largest, levels[i].quantity);
  }
  // Decimals are judged over every level in the view, shown or not. Judged over the shown
  // rows alone, the columns would change width whenever the few prices on screen all
  // happened to end in a zero.
  for (const feed::BookLevel& level : levels) {
    ladder.price_decimals = std::max(ladder.price_decimals, needed_decimals(level.price.raw()));
    ladder.quantity_decimals =
        std::max(ladder.quantity_decimals, needed_decimals(level.quantity.raw()));
  }
  return rows;
}

}  // namespace

Ladder build_ladder(const feed::BookView& book, std::size_t depth) {
  Ladder ladder;
  ladder.asks = rows_of(book.asks, depth, ladder);
  ladder.bids = rows_of(book.bids, depth, ladder);

  if (!ladder.asks.empty() && !ladder.bids.empty()) {
    const Price best_ask = ladder.asks.front().price;
    const Price best_bid = ladder.bids.front().price;
    ladder.spread = best_ask - best_bid;
    // Halved one side at a time, so the sum of two large prices cannot overflow.
    ladder.mid = Price::from_raw(best_bid.raw() / 2 + best_ask.raw() / 2 +
                                 (best_bid.raw() % 2 + best_ask.raw() % 2) / 2);
  }
  return ladder;
}

int bar_cells(Quantity quantity, Quantity largest, int width) noexcept {
  if (width <= 0 || quantity.raw() <= 0 || largest.raw() <= 0) return 0;
  if (quantity >= largest) return width;
  // quantity < largest here, so the quotient is below `width`. Very large quantities are
  // scaled down together first so the product cannot overflow; a bar does not need the
  // precision that costs.
  std::int64_t part = quantity.raw();
  std::int64_t whole = largest.raw();
  while (part > std::numeric_limits<std::int64_t>::max() / width) {
    part /= 2;
    whole /= 2;
  }
  const auto cells = static_cast<int>(part * width / whole);
  return std::max(1, cells);
}

}  // namespace fauxchange::viewer
