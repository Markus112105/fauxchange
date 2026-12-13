// TEMPORARY. DEMO MODE ONLY. See placeholder_book.hpp.

#include "viewer/demo/placeholder_book.hpp"

namespace fauxchange::viewer::demo {

void PlaceholderBook::set(feed::BookSide side, const feed::BookLevel& level) {
  if (side == feed::BookSide::Bid) {
    if (level.quantity.is_zero()) {
      bids_.erase(level.price);
    } else {
      bids_[level.price] = level.quantity;
    }
  } else {
    if (level.quantity.is_zero()) {
      asks_.erase(level.price);
    } else {
      asks_[level.price] = level.quantity;
    }
  }
}

void PlaceholderBook::load(const feed::DepthSnapshot& snapshot) {
  clear();
  for (const feed::BookLevel& level : snapshot.bids)
    set(feed::BookSide::Bid, level);
  for (const feed::BookLevel& level : snapshot.asks)
    set(feed::BookSide::Ask, level);
  update_id_ = snapshot.last_update_id;
}

void PlaceholderBook::apply(const feed::DepthDiff& diff) {
  for (const feed::BookLevel& level : diff.bids)
    set(feed::BookSide::Bid, level);
  for (const feed::BookLevel& level : diff.asks)
    set(feed::BookSide::Ask, level);
  update_id_ = diff.final_update_id;
}

void PlaceholderBook::clear() {
  bids_.clear();
  asks_.clear();
  update_id_ = 0;
}

feed::BookView PlaceholderBook::top(std::size_t max_levels) const {
  feed::BookView view;
  view.update_id = update_id_;
  for (const auto& [price, quantity] : bids_) {
    if (view.bids.size() == max_levels) break;
    view.bids.push_back(feed::BookLevel{price, quantity});
  }
  for (const auto& [price, quantity] : asks_) {
    if (view.asks.size() == max_levels) break;
    view.asks.push_back(feed::BookLevel{price, quantity});
  }
  return view;
}

}  // namespace fauxchange::viewer::demo
