#include "feed/verifier/reconcile.hpp"

namespace fauxchange::feed {

namespace {

// True when `a` is closer to the touch than `b`: higher for bids, lower for asks.
bool is_better(BookSide side, Price a, Price b) {
  return side == BookSide::Bid ? a > b : a < b;
}

// Compares one side and appends the ghosts it finds. Both lists are sorted best price first,
// so one pass from the touch outwards meets every price in order.
SideMatch compare_side(BookSide side, const std::vector<BookLevel>& local,
                       const std::vector<BookLevel>& reference, std::size_t compare_levels,
                       std::vector<GhostLevel>& ghosts) {
  SideMatch result;
  std::size_t next_local = 0;

  for (std::size_t i = 0; i < reference.size(); ++i) {
    const BookLevel& expected = reference[i];
    // The window ends at the Nth reference level. Ghosts are looked for beyond it too.
    const bool in_window = i < compare_levels;

    // Local levels better than this reference level, and not equal to an earlier one, are
    // at prices the reference covers and does not have.
    while (next_local < local.size() && is_better(side, local[next_local].price, expected.price)) {
      ghosts.push_back(GhostLevel{side, local[next_local].price});
      if (in_window) ++result.compared;
      ++next_local;
    }

    if (in_window) ++result.compared;
    if (next_local < local.size() && local[next_local].price == expected.price) {
      if (in_window && local[next_local].quantity == expected.quantity) ++result.matched;
      ++next_local;
    }
  }
  // Local levels not reached by now are beyond the reference's last price: not judged.
  return result;
}

bool side_passed(const SideMatch& match, const std::vector<BookLevel>& local,
                 const std::vector<BookLevel>& reference, int min_match_percent) {
  const std::optional<int> percent = match_percent(match);
  // With nothing compared, the only agreement there can be is that both sides are empty.
  if (!percent) return local.empty() && reference.empty();
  return *percent >= min_match_percent;
}

}  // namespace

ReconcileReport reconcile(const BookView& local, const DepthSnapshot& reference,
                          const ReconcileOptions& options) {
  ReconcileReport report;
  report.local_update_id = local.update_id;
  report.reference_update_id = reference.last_update_id;
  if (local.update_id != reference.last_update_id) {
    report.status = ReconcileStatus::Misaligned;
    return report;
  }

  report.status = ReconcileStatus::Compared;
  // Bids first: that is the order the ghosts are listed in.
  report.bids = compare_side(BookSide::Bid, local.bids, reference.bids, options.compare_levels,
                             report.ghosts);
  report.asks = compare_side(BookSide::Ask, local.asks, reference.asks, options.compare_levels,
                             report.ghosts);
  report.passed = side_passed(report.bids, local.bids, reference.bids, options.min_match_percent) &&
                  side_passed(report.asks, local.asks, reference.asks, options.min_match_percent);
  return report;
}

std::optional<int> match_percent(const SideMatch& side) {
  if (side.compared == 0) return std::nullopt;
  // Integer division rounds down. In 64 bits the product overflows only past 10^17 levels,
  // far more than fit in memory.
  const std::uint64_t matched = side.matched;
  return static_cast<int>(matched * 100 / side.compared);
}

AlignmentDecision align(std::uint64_t local_update_id, std::uint64_t reference_update_id) {
  if (reference_update_id == local_update_id) return AlignmentDecision::CompareNow;
  // Ahead: the diffs still to come may bring the book to exactly this ID.
  if (reference_update_id > local_update_id) return AlignmentDecision::Wait;
  // Behind: the book never goes back.
  return AlignmentDecision::Discard;
}

}  // namespace fauxchange::feed
