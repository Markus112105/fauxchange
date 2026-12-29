#include "feed/book_sync/book_sync.hpp"

#include <limits>

// Written by a coding agent at the project owner's request on 2026-12-29. The owner may
// rewrite it; see README.md in this directory. The step numbers below are those of the
// procedure quoted in book_sync.hpp.

namespace fauxchange::feed {

namespace {

// The two sides are maps with opposite orderings, so they have different types. These two
// helpers are templates only so that each rule is written once for both.

// Quantities are absolute: zero removes the level, anything else inserts or replaces it.
template <class Side>
void set_level(Side& side, const BookLevel& level) {
  if (level.quantity.is_zero()) {
    side.erase(level.price);
  } else {
    side[level.price] = level.quantity;
  }
}

template <class Side>
std::vector<BookLevel> copy_best(const Side& side, std::size_t max_levels) {
  std::vector<BookLevel> levels;
  for (const auto& [price, quantity] : side) {
    if (levels.size() == max_levels) break;
    levels.push_back(BookLevel{price, quantity});
  }
  return levels;
}

}  // namespace

DiffOutcome BookSync::on_diff(const DepthDiff& diff) {
  if (!synced_) {
    // Step 2. A hole between this diff and the one before it is not looked for here: whether
    // it matters depends on where the snapshot falls, so on_snapshot() decides.
    buffered_.push_back(diff);
    return DiffOutcome::Buffered;
  }
  if (already_covered(diff)) return DiffOutcome::Stale;
  if (leaves_hole(diff)) {
    discard_book();
    // The restart needs a first buffered event, and this diff is it. Dropping it would leave
    // a second hole in front of the next one.
    buffered_.push_back(diff);
    return DiffOutcome::Gap;
  }
  apply(diff);
  return DiffOutcome::Applied;
}

SnapshotOutcome BookSync::on_snapshot(const DepthSnapshot& snapshot) {
  // Step 4.
  if (!buffered_.empty() && snapshot.last_update_id < buffered_.front().first_update_id) {
    return SnapshotOutcome::TooOld;
  }

  // Step 6. Whatever book there was is replaced. That only matters if the caller passes a
  // snapshot to a synced book: nothing is buffered then, so the snapshot becomes the book.
  discard_book();
  set_levels(snapshot.bids, snapshot.asks);
  update_id_ = snapshot.last_update_id;

  // Steps 5 and 7. The buffered diffs go through the same rules as live ones.
  for (auto diff = buffered_.begin(); diff != buffered_.end(); ++diff) {
    if (already_covered(*diff)) continue;
    if (leaves_hole(*diff)) {
      // The book built so far stops short of the stream, so it is thrown away. The diffs
      // before the hole go too, because any snapshot that gets past the hole covers them.
      // The ones from the hole onward are what a newer snapshot will be joined to.
      discard_book();
      buffered_.erase(buffered_.begin(), diff);
      return SnapshotOutcome::TooOld;
    }
    apply(*diff);
  }

  buffered_.clear();
  synced_ = true;
  return SnapshotOutcome::Synced;
}

void BookSync::reset() {
  discard_book();
  buffered_.clear();
}

bool BookSync::erase_level(BookSide side, Price price) {
  const std::size_t erased = side == BookSide::Bid ? bids_.erase(price) : asks_.erase(price);
  return erased > 0;
}

bool BookSync::synced() const {
  return synced_;
}

bool BookSync::wants_snapshot() const {
  return !synced_ && !buffered_.empty();
}

std::uint64_t BookSync::update_id() const {
  return update_id_;
}

std::optional<BookLevel> BookSync::best_bid() const {
  if (bids_.empty()) return std::nullopt;
  const auto& [price, quantity] = *bids_.begin();
  return BookLevel{price, quantity};
}

std::optional<BookLevel> BookSync::best_ask() const {
  if (asks_.empty()) return std::nullopt;
  const auto& [price, quantity] = *asks_.begin();
  return BookLevel{price, quantity};
}

std::size_t BookSync::level_count(BookSide side) const {
  return side == BookSide::Bid ? bids_.size() : asks_.size();
}

BookView BookSync::view(std::size_t max_levels) const {
  return BookView{update_id_, copy_best(bids_, max_levels), copy_best(asks_, max_levels)};
}

BookView BookSync::view() const {
  return view(std::numeric_limits<std::size_t>::max());
}

bool BookSync::already_covered(const DepthDiff& diff) const {
  return diff.final_update_id <= update_id_;
}

bool BookSync::leaves_hole(const DepthDiff& diff) const {
  return diff.first_update_id > update_id_ + 1;
}

void BookSync::apply(const DepthDiff& diff) {
  set_levels(diff.bids, diff.asks);
  update_id_ = diff.final_update_id;
}

void BookSync::set_levels(const std::vector<BookLevel>& bids, const std::vector<BookLevel>& asks) {
  // In the order given, so if a message names a price twice, the last one counts.
  for (const BookLevel& level : bids)
    set_level(bids_, level);
  for (const BookLevel& level : asks)
    set_level(asks_, level);
}

void BookSync::discard_book() {
  synced_ = false;
  update_id_ = 0;
  bids_.clear();
  asks_.clear();
}

}  // namespace fauxchange::feed
