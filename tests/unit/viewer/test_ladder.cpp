// The depth ladder as numbers: rows, running totals, spread, mid, and bar lengths.

#include "common/fixed_point.hpp"
#include "feed/support/feed_printers.hpp"  // IWYU pragma: keep
#include "feed/types.hpp"
#include "viewer/ladder.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_tostring.hpp>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::feed::BookLevel;
using fauxchange::feed::BookView;
using fauxchange::viewer::bar_cells;
using fauxchange::viewer::build_ladder;
using fauxchange::viewer::Ladder;
using fauxchange::viewer::LadderRow;

namespace Catch {
template <>
struct StringMaker<LadderRow> {
  static std::string convert(const LadderRow& row) {
    return row.quantity.to_string() + " @ " + row.price.to_string() + " (total " +
           row.cumulative.to_string() + ")";
  }
};
}  // namespace Catch

namespace {

Price price(const char* text) {
  return *Price::parse(text);
}
Quantity quantity(const char* text) {
  return *Quantity::parse(text);
}
BookLevel level(const char* p, const char* q) {
  return BookLevel{price(p), quantity(q)};
}
LadderRow row(const char* p, const char* q, const char* total) {
  return LadderRow{price(p), quantity(q), quantity(total)};
}

BookView example_book() {
  BookView book;
  book.update_id = 7;
  book.bids = {level("100.00", "1.5"), level("99.50", "0.25"), level("99.00", "4")};
  book.asks = {level("100.50", "2"), level("101.00", "0.5"), level("102.25", "1")};
  return book;
}

}  // namespace

TEST_CASE("ladder: rows keep the book's order and carry a running total", "[viewer][ladder]") {
  const Ladder ladder = build_ladder(example_book(), 10);

  // Best first on both sides. The total at a row is the size available at that price or
  // better.
  CHECK(ladder.bids == std::vector<LadderRow>{row("100.00", "1.5", "1.5"),
                                              row("99.50", "0.25", "1.75"),
                                              row("99.00", "4", "5.75")});
  CHECK(ladder.asks == std::vector<LadderRow>{row("100.50", "2", "2"), row("101.00", "0.5", "2.5"),
                                              row("102.25", "1", "3.5")});
}

TEST_CASE("ladder: a running total too large for the type stops at the largest value",
          "[viewer][ladder]") {
  // Two levels that each fit and together do not. A total that wrapped around would be
  // drawn as a negative size.
  const Quantity largest = Quantity::from_raw(std::numeric_limits<std::int64_t>::max());
  BookView book;
  book.bids = {BookLevel{price("100.00"), largest}, BookLevel{price("99.00"), quantity("5")}};
  book.asks = {BookLevel{price("101.00"), quantity("1")}};

  const Ladder ladder = build_ladder(book, 10);

  REQUIRE(ladder.bids.size() == 2);
  CHECK(ladder.bids[0].cumulative == largest);
  CHECK(ladder.bids[1].cumulative == largest);
  CHECK(ladder.asks[0].cumulative == quantity("1"));
}

TEST_CASE("ladder: only the requested depth is kept", "[viewer][ladder]") {
  const Ladder ladder = build_ladder(example_book(), 2);

  CHECK(ladder.bids.size() == 2);
  CHECK(ladder.asks.size() == 2);
  CHECK(ladder.bids.back() == row("99.50", "0.25", "1.75"));
  // The largest level is judged among the rows shown: the 4.0 bid is out of view.
  CHECK(ladder.largest == quantity("2"));
}

TEST_CASE("ladder: spread and mid come from the two best prices", "[viewer][ladder]") {
  const Ladder ladder = build_ladder(example_book(), 10);

  CHECK(ladder.spread == price("0.50"));
  CHECK(ladder.mid == price("100.25"));
}

TEST_CASE("ladder: the mid price is cut off at the smallest unit", "[viewer][ladder]") {
  BookView book;
  book.bids = {BookLevel{Price::from_raw(3), quantity("1")}};
  book.asks = {BookLevel{Price::from_raw(4), quantity("1")}};

  const Ladder ladder = build_ladder(book, 5);

  CHECK(ladder.spread == Price::from_raw(1));
  CHECK(ladder.mid == Price::from_raw(3));  // 3.5 units, cut to 3

  SECTION("and two very large prices do not overflow on the way") {
    const std::int64_t huge = std::numeric_limits<std::int64_t>::max() - 1;
    book.bids = {BookLevel{Price::from_raw(huge - 2), quantity("1")}};
    book.asks = {BookLevel{Price::from_raw(huge), quantity("1")}};
    CHECK(build_ladder(book, 5).mid == Price::from_raw(huge - 1));
  }
}

TEST_CASE("ladder: a one-sided or empty book has no spread and no mid", "[viewer][ladder]") {
  BookView book = example_book();
  book.asks.clear();

  Ladder ladder = build_ladder(book, 10);
  CHECK_FALSE(ladder.spread.has_value());
  CHECK_FALSE(ladder.mid.has_value());
  CHECK(ladder.bids.size() == 3);

  ladder = build_ladder(BookView{}, 10);
  CHECK(ladder.bids.empty());
  CHECK(ladder.asks.empty());
  CHECK_FALSE(ladder.spread.has_value());
  CHECK(ladder.largest == Quantity{});
}

TEST_CASE("ladder: a crossed book shows a negative spread", "[viewer][ladder]") {
  // Only a stale book can look like this, and it is drawn marked as stale. The number is
  // shown as it is rather than hidden.
  BookView book;
  book.bids = {level("100.40", "1")};
  book.asks = {level("100.10", "1")};

  const Ladder ladder = build_ladder(book, 5);

  CHECK(ladder.spread->raw() == -price("0.30").raw());
  CHECK(ladder.mid == price("100.25"));
}

TEST_CASE("ladder: decimals are the most any level in the book needs", "[viewer][ladder]") {
  const Ladder ladder = build_ladder(example_book(), 10);

  CHECK(ladder.price_decimals == 2);     // 102.25
  CHECK(ladder.quantity_decimals == 2);  // 0.25
  CHECK(ladder.largest == quantity("4"));

  // Levels that are not shown still count, so the columns do not change width when the
  // depth does, or when the top of the book happens to hold round numbers.
  const Ladder shallow = build_ladder(example_book(), 1);  // shows 100.00 x 1.5 and 100.50 x 2
  CHECK(shallow.price_decimals == 2);
  CHECK(shallow.quantity_decimals == 2);

  BookView whole;
  whole.bids = {level("7", "3")};
  whole.asks = {level("8", "2")};
  CHECK(build_ladder(whole, 5).price_decimals == 0);
  CHECK(build_ladder(whole, 5).quantity_decimals == 0);
}

TEST_CASE("ladder: bar length is proportional to the largest level", "[viewer][ladder]") {
  const Quantity largest = quantity("4");

  CHECK(bar_cells(quantity("4"), largest, 16) == 16);
  CHECK(bar_cells(quantity("2"), largest, 16) == 8);
  CHECK(bar_cells(quantity("1"), largest, 16) == 4);
  CHECK(bar_cells(quantity("3.9"), largest, 16) == 15);  // not full until it is the largest
}

TEST_CASE("ladder: a level too small for one cell still gets one", "[viewer][ladder]") {
  CHECK(bar_cells(quantity("0.00000001"), quantity("1000"), 16) == 1);
  CHECK(bar_cells(Quantity{}, quantity("1000"), 16) == 0);  // nothing there, nothing drawn
}

TEST_CASE("ladder: bar length copes with odd inputs", "[viewer][ladder]") {
  CHECK(bar_cells(quantity("1"), quantity("1"), 0) == 0);
  CHECK(bar_cells(quantity("1"), Quantity{}, 16) == 0);
  CHECK(bar_cells(quantity("5"), quantity("4"), 16) == 16);  // never longer than the bar

  // Quantities near the top of the range must not overflow while being scaled.
  const Quantity huge = Quantity::from_raw(std::numeric_limits<std::int64_t>::max());
  const Quantity half = Quantity::from_raw(std::numeric_limits<std::int64_t>::max() / 2);
  CHECK(bar_cells(huge, huge, 16) == 16);
  CHECK(bar_cells(half, huge, 16) == 7);  // just under half
}
