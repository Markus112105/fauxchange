#pragma once

// FeedView: everything a reader of the feed is given. The feed thread builds a new one after
// each batch of messages and publishes it; the viewer draws the latest one. A FeedView is a
// plain copy with no ties to the book it was made from, so reading it needs no lock.

#include "common/clock.hpp"
#include "feed/sync_state.hpp"
#include "feed/types.hpp"
#include "feed/verifier/history.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace fauxchange::feed {

/// The outcome of the most recent reconciliation that compared anything.
struct MatchRate {
  /// Whole percent of compared levels that matched, per side. Nothing when that side had no
  /// level to compare.
  std::optional<int> bid_percent;
  std::optional<int> ask_percent;
  /// The N in "top N levels".
  std::size_t compare_levels = 0;
  /// When the comparison was made.
  Timestamp at;
  bool passed = false;
  /// False when the book has been rebuilt since: the numbers describe a book that is gone,
  /// and say nothing about the one on screen.
  bool of_current_book = true;
  /// The update ID both books were at. The local one is usually compared as it was a few
  /// diffs ago, so this can be lower than the update ID of the book on screen.
  std::uint64_t update_id = 0;
};

struct FeedView {
  std::string exchange;
  std::string symbol;

  SyncState state = SyncState::Initializing;
  /// True only when `book` follows the exchange right now. When false, `book` is the last
  /// book that was trusted (or empty), kept so it can be shown marked as stale.
  bool trustworthy = false;
  /// The top of the book, best level first.
  BookView book;

  /// Recent trades, newest first.
  std::vector<PublicTrade> trades;

  /// Nothing until a reconciliation has compared the book with the exchange.
  std::optional<MatchRate> match;
  std::uint64_t reconciles_compared = 0;
  std::uint64_t reconciles_misaligned = 0;
  std::optional<DesyncEvent> last_desync;
  std::uint64_t desync_total = 0;

  bool connected = false;
  double messages_per_second = 0.0;
  std::uint64_t reconnects = 0;
  /// Stream messages that could not be parsed. Anything above zero deserves a look.
  std::uint64_t parse_errors = 0;

  /// One line about what the feed is doing or what went wrong. May be empty.
  std::string notice;
  /// The feed has stopped for good and `notice` says why.
  bool stopped = false;

  /// When this view was made.
  Timestamp as_of;
};

}  // namespace fauxchange::feed
