// SPECIFICATION for reconciliation (src/feed/verifier/reconcile.hpp). The implementation
// was written by a coding agent at the owner's request; these tests must pass, for it and for
// any rewrite.
//
// The books here are ladders that are easy to hold in your head:
//
//   bids  100.00, 99.00, 98.00, ...   one unit at each price
//   asks  101.00, 102.00, 103.00, ...
//
// Most tests compare the top 5 levels of a reference that is 8 levels deep, so the compared
// window is 100.00 down to 96.00 for bids and 101.00 up to 105.00 for asks, and the
// reference covers down to 93.00 and up to 108.00.

#include "feed/support/fixture_replay.hpp"
#include "feed/types.hpp"
#include "feed/verifier/reconcile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::feed::align;
using fauxchange::feed::AlignmentDecision;
using fauxchange::feed::BookLevel;
using fauxchange::feed::BookSide;
using fauxchange::feed::BookView;
using fauxchange::feed::DepthSnapshot;
using fauxchange::feed::GhostLevel;
using fauxchange::feed::match_percent;
using fauxchange::feed::reconcile;
using fauxchange::feed::ReconcileOptions;
using fauxchange::feed::ReconcileReport;
using fauxchange::feed::ReconcileStatus;
using fauxchange::feed::SideMatch;
using fauxchange::feed::test::level;
using fauxchange::feed::test::Levels;
using fauxchange::feed::test::price;

namespace {

constexpr std::uint64_t kUpdateId = 1000;
const ReconcileOptions kTop5{5, 100};

Levels bid_ladder(int depth) {
  Levels levels;
  for (int i = 0; i < depth; ++i) {
    levels.push_back(level((std::to_string(100 - i) + ".00").c_str(), "1.0"));
  }
  return levels;
}

Levels ask_ladder(int depth) {
  Levels levels;
  for (int i = 0; i < depth; ++i) {
    levels.push_back(level((std::to_string(101 + i) + ".00").c_str(), "1.0"));
  }
  return levels;
}

DepthSnapshot reference(Levels bids = bid_ladder(8), Levels asks = ask_ladder(8)) {
  return DepthSnapshot{kUpdateId, std::move(bids), std::move(asks)};
}

BookView local(Levels bids = bid_ladder(8), Levels asks = ask_ladder(8),
               std::uint64_t update_id = kUpdateId) {
  return BookView{update_id, std::move(bids), std::move(asks)};
}

// Edits to a ladder. Each keeps the side sorted best first.
Levels with_quantity(Levels levels, const char* at, const char* quantity) {
  for (BookLevel& entry : levels) {
    if (entry.price == price(at)) entry.quantity = *Quantity::parse(quantity);
  }
  return levels;
}

Levels without(Levels levels, const char* at) {
  std::erase_if(levels, [&](const BookLevel& entry) { return entry.price == price(at); });
  return levels;
}

Levels with_bid(Levels levels, const char* at) {
  levels.push_back(level(at, "1.0"));
  std::sort(levels.begin(), levels.end(),
            [](const BookLevel& a, const BookLevel& b) { return a.price > b.price; });
  return levels;
}

Levels with_ask(Levels levels, const char* at) {
  levels.push_back(level(at, "1.0"));
  std::sort(levels.begin(), levels.end(),
            [](const BookLevel& a, const BookLevel& b) { return a.price < b.price; });
  return levels;
}

}  // namespace

// ---------------------------------------------------------------------------------------
// Alignment: same update ID or no comparison
// ---------------------------------------------------------------------------------------

TEST_CASE("reconcile: identical books at the same update ID match in full",
          "[verifier][feedspec]") {
  const ReconcileReport report = reconcile(local(), reference(), kTop5);

  CHECK(report.status == ReconcileStatus::Compared);
  CHECK(report.local_update_id == kUpdateId);
  CHECK(report.reference_update_id == kUpdateId);
  CHECK(report.bids == SideMatch{5, 5});
  CHECK(report.asks == SideMatch{5, 5});
  CHECK(report.ghosts.empty());
  CHECK(report.passed);
}

TEST_CASE("reconcile: books at different update IDs are not compared", "[verifier][feedspec]") {
  // Three updates apart. Whatever differs between them is the market moving, not an error,
  // so reporting a match rate here would be a false alarm waiting to happen.
  const BookView book = local(with_quantity(bid_ladder(8), "100.00", "7.0"), ask_ladder(8), 1003);

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.status == ReconcileStatus::Misaligned);
  CHECK(report.local_update_id == 1003);
  CHECK(report.reference_update_id == kUpdateId);
  CHECK(report.bids == SideMatch{0, 0});
  CHECK(report.asks == SideMatch{0, 0});
  CHECK(report.ghosts.empty());
  CHECK_FALSE(report.passed);  // not a failure either: there is simply no verdict
}

TEST_CASE("reconcile: a book behind the reference is not compared either", "[verifier][feedspec]") {
  // The other direction: the reference is three updates ahead of the book. This is the
  // common one in practice, when a snapshot arrives before the diffs that lead up to it.
  const BookView book = local(with_quantity(bid_ladder(8), "100.00", "7.0"), ask_ladder(8), 997);

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.status == ReconcileStatus::Misaligned);
  CHECK(report.local_update_id == 997);
  CHECK(report.reference_update_id == kUpdateId);
  CHECK(report.bids == SideMatch{0, 0});
  CHECK(report.asks == SideMatch{0, 0});
  CHECK(report.ghosts.empty());
  CHECK_FALSE(report.passed);
}

TEST_CASE("reconcile: a reference at the book's own update ID is compared now",
          "[verifier][feedspec]") {
  CHECK(align(kUpdateId, kUpdateId) == AlignmentDecision::CompareNow);
  // What align() answers when the IDs differ is not specified here. The comment on align() in
  // reconcile.hpp says what the implementation does.
}

// ---------------------------------------------------------------------------------------
// The match rate, for bids and asks separately
// ---------------------------------------------------------------------------------------

TEST_CASE("reconcile: a level with a different quantity is a mismatch", "[verifier][feedspec]") {
  const BookView book = local(with_quantity(bid_ladder(8), "98.00", "2.5"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.status == ReconcileStatus::Compared);
  CHECK(report.bids == SideMatch{5, 4});
  CHECK(report.asks == SideMatch{5, 5});
  CHECK(report.ghosts.empty());  // the level exists on both sides; only its size is wrong
  CHECK_FALSE(report.passed);
}

TEST_CASE("reconcile: a level the local book is missing is a mismatch", "[verifier][feedspec]") {
  const BookView book = local(without(bid_ladder(8), "99.00"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  // The window is set by the reference: 100.00 down to 96.00. The local book has four of
  // those five prices.
  CHECK(report.bids == SideMatch{5, 4});
  CHECK(report.asks == SideMatch{5, 5});
  CHECK(report.ghosts.empty());
  CHECK_FALSE(report.passed);
}

TEST_CASE("reconcile: a level only the local book has is a mismatch and a ghost",
          "[verifier][feedspec]") {
  SECTION("between two reference levels") {
    const BookView book = local(with_bid(bid_ladder(8), "99.50"));

    const ReconcileReport report = reconcile(book, reference(), kTop5);

    // Six prices exist inside the window, counting both books; five of them agree.
    CHECK(report.bids == SideMatch{6, 5});
    CHECK(report.asks == SideMatch{5, 5});
    CHECK(report.ghosts == std::vector<GhostLevel>{{BookSide::Bid, price("99.50")}});
    CHECK_FALSE(report.passed);
  }
  SECTION("better than the exchange's best price") {
    const BookView book = local(bid_ladder(8), with_ask(ask_ladder(8), "100.50"));

    const ReconcileReport report = reconcile(book, reference(), kTop5);

    CHECK(report.bids == SideMatch{5, 5});
    CHECK(report.asks == SideMatch{6, 5});
    CHECK(report.ghosts == std::vector<GhostLevel>{{BookSide::Ask, price("100.50")}});
    CHECK_FALSE(report.passed);
  }
}

TEST_CASE("reconcile: bids and asks are reported separately", "[verifier][feedspec]") {
  const BookView book = local(
      bid_ladder(8), with_quantity(with_quantity(ask_ladder(8), "101.00", "9.0"), "103.00", "9.0"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.bids == SideMatch{5, 5});
  CHECK(report.asks == SideMatch{5, 3});
}

TEST_CASE("reconcile: only the top N levels count towards the match rate", "[verifier][feedspec]") {
  // 94.00 is the seventh bid: inside the reference, outside the top 5.
  const BookView book = local(with_quantity(bid_ladder(8), "94.00", "6.0"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.bids == SideMatch{5, 5});
  CHECK(report.asks == SideMatch{5, 5});
  CHECK(report.passed);

  SECTION("a larger N brings it into the comparison") {
    const ReconcileReport deeper = reconcile(book, reference(), ReconcileOptions{8, 100});
    CHECK(deeper.bids == SideMatch{8, 7});
    CHECK_FALSE(deeper.passed);
  }
}

TEST_CASE("reconcile: a reference with fewer than N levels is compared as far as it goes",
          "[verifier][feedspec]") {
  const DepthSnapshot shallow = reference(bid_ladder(3), ask_ladder(3));

  SECTION("identical books") {
    const ReconcileReport report = reconcile(local(bid_ladder(3), ask_ladder(3)), shallow, kTop5);
    CHECK(report.bids == SideMatch{3, 3});
    CHECK(report.asks == SideMatch{3, 3});
    CHECK(report.passed);
  }
  SECTION("local levels past the reference's last price are not judged") {
    // The local book goes down to 93.00; the reference stops at 98.00. A snapshot cut off at
    // its limit looks exactly like this, so nothing can be said about 97.00 and below.
    const ReconcileReport report = reconcile(local(), shallow, kTop5);
    CHECK(report.bids == SideMatch{3, 3});
    CHECK(report.asks == SideMatch{3, 3});
    CHECK(report.ghosts.empty());
    CHECK(report.passed);
  }
}

TEST_CASE("reconcile: two empty books at the same update ID compare as equal",
          "[verifier][feedspec]") {
  const ReconcileReport report = reconcile(local({}, {}), reference({}, {}), kTop5);

  CHECK(report.status == ReconcileStatus::Compared);
  CHECK(report.bids == SideMatch{0, 0});
  CHECK(report.asks == SideMatch{0, 0});
  CHECK(report.passed);
}

TEST_CASE("reconcile: passing needs every side to reach the threshold", "[verifier][feedspec]") {
  // Bids match 5 of 5. Asks match 4 of 5, which is 80 percent.
  const BookView book = local(bid_ladder(8), with_quantity(ask_ladder(8), "102.00", "4.0"));

  CHECK_FALSE(reconcile(book, reference(), ReconcileOptions{5, 100}).passed);
  CHECK_FALSE(reconcile(book, reference(), ReconcileOptions{5, 81}).passed);
  CHECK(reconcile(book, reference(), ReconcileOptions{5, 80}).passed);
  CHECK(reconcile(book, reference(), ReconcileOptions{5, 0}).passed);
}

TEST_CASE("reconcile: match_percent rounds down", "[verifier][feedspec]") {
  CHECK(match_percent(SideMatch{20, 20}) == 100);
  CHECK(match_percent(SideMatch{20, 19}) == 95);
  CHECK(match_percent(SideMatch{20, 0}) == 0);
  // 299 of 300 is 99.67 percent. It must not be shown as 100.
  CHECK(match_percent(SideMatch{300, 299}) == 99);
  // Nothing compared: there is no rate to report.
  CHECK(match_percent(SideMatch{0, 0}) == std::nullopt);
}

// ---------------------------------------------------------------------------------------
// Ghost levels and the retention rule
// ---------------------------------------------------------------------------------------

TEST_CASE("reconcile: a ghost far from the touch is listed without hurting the match rate",
          "[verifier][feedspec]") {
  // 93.50 sits between the reference's last two bids (94.00 and 93.00): well outside the
  // top 5, but at a price the reference covers. The exchange would have reported it.
  const BookView book = local(with_bid(bid_ladder(8), "93.50"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.bids == SideMatch{5, 5});
  CHECK(report.asks == SideMatch{5, 5});
  CHECK(report.passed);  // not a reason to resync
  CHECK(report.ghosts == std::vector<GhostLevel>{{BookSide::Bid, price("93.50")}});
}

TEST_CASE("reconcile: a local level beyond the reference's last price is kept",
          "[verifier][feedspec]") {
  // 80.00 is below the reference's last bid (93.00) and 120.00 above its last ask (108.00).
  // The reference says nothing about those prices either way.
  const BookView book = local(with_bid(bid_ladder(8), "80.00"), with_ask(ask_ladder(8), "120.00"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.ghosts.empty());
  CHECK(report.bids == SideMatch{5, 5});
  CHECK(report.asks == SideMatch{5, 5});
  CHECK(report.passed);
}

TEST_CASE("reconcile: a level one tick inside the reference's last price is a ghost",
          "[verifier][feedspec]") {
  // The reference's last bid is 93.00 and its last ask 108.00. A local level one tick better
  // than those is inside the range the reference covers, and the reference does not have
  // it.
  const BookView book = local(with_bid(bid_ladder(8), "93.01"), with_ask(ask_ladder(8), "107.99"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.ghosts ==
        std::vector<GhostLevel>{{BookSide::Bid, price("93.01")}, {BookSide::Ask, price("107.99")}});
}

TEST_CASE("reconcile: a level one tick beyond the reference's last price is kept",
          "[verifier][feedspec]") {
  // The same book moved two ticks out: 92.99 and 108.01 are past the reference's last
  // prices, where it says nothing. Together with the case above this fixes the edge of the
  // range to the reference's last price on each side.
  const BookView book = local(with_bid(bid_ladder(8), "92.99"), with_ask(ask_ladder(8), "108.01"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.ghosts.empty());
  CHECK(report.passed);
}

TEST_CASE("reconcile: ghosts are listed bids first, best price first", "[verifier][feedspec]") {
  const BookView book = local(with_bid(with_bid(bid_ladder(8), "95.50"), "99.50"),
                              with_ask(with_ask(ask_ladder(8), "106.50"), "101.50"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.ghosts == std::vector<GhostLevel>{{BookSide::Bid, price("99.50")},
                                                 {BookSide::Bid, price("95.50")},
                                                 {BookSide::Ask, price("101.50")},
                                                 {BookSide::Ask, price("106.50")}});
  // Only the ghosts inside the top-5 window count against the rate.
  CHECK(report.bids == SideMatch{6, 5});
  CHECK(report.asks == SideMatch{6, 5});
}

TEST_CASE("reconcile: a level the exchange has and the local book lacks is not a ghost",
          "[verifier][feedspec]") {
  // The opposite fault. Pruning cannot repair it; only the match rate reports it.
  const BookView book = local(without(bid_ladder(8), "94.00"));

  const ReconcileReport report = reconcile(book, reference(), kTop5);

  CHECK(report.ghosts.empty());
  CHECK(report.bids == SideMatch{5, 5});  // 94.00 is outside the top 5
}
