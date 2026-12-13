#pragma once

// The depth ladder as numbers: which rows to show, the running totals, the spread and the
// mid price. Pure, and fixed-point throughout; render.cpp turns it into a picture.

#include "common/fixed_point.hpp"
#include "feed/types.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace fauxchange::viewer {

struct LadderRow {
  Price price;
  Quantity quantity;
  /// This level plus every level between it and the touch.
  Quantity cumulative;

  friend constexpr bool operator==(const LadderRow&, const LadderRow&) noexcept = default;
};

struct Ladder {
  /// Best (lowest) ask first. The renderer draws them bottom-up so the best is next to the
  /// spread line.
  std::vector<LadderRow> asks;
  /// Best (highest) bid first.
  std::vector<LadderRow> bids;

  /// Best ask minus best bid. Nothing unless both sides have a level. Negative for a crossed
  /// book, which can be on screen when the book is stale.
  std::optional<Price> spread;
  /// Half way between the best bid and the best ask, cut off at 1e-8.
  std::optional<Price> mid;

  /// The largest single level among the rows, which is what a full-width size bar stands for.
  Quantity largest;
  /// Digits after the decimal point that show every price, and every quantity and running
  /// total, exactly. Taken over all levels of the book that was passed in, not only the rows
  /// kept, so the columns hold still as levels come and go.
  int price_decimals = 0;
  int quantity_decimals = 0;
};

/// Builds the ladder from the top `depth` levels of each side of `book`.
[[nodiscard]] Ladder build_ladder(const feed::BookView& book, std::size_t depth);

/// How many of `width` cells a size bar for `quantity` fills when `largest` fills them all.
/// Any quantity above zero gets at least one cell, so a small level is never invisible.
[[nodiscard]] int bar_cells(Quantity quantity, Quantity largest, int width) noexcept;

}  // namespace fauxchange::viewer
