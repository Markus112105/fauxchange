#pragma once

// Plain data shared by the feed clients, the local book, the verifier and the viewer.
//
// Field meanings follow the exchange's public market data messages. The letters in the
// comments are the JSON keys they are parsed from; see src/feed/parse.cpp for the source of
// each one.

#include "common/clock.hpp"
#include "common/fixed_point.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace fauxchange::feed {

enum class BookSide : std::uint8_t { Bid, Ask };

/// One price level: the total quantity resting at one price.
struct BookLevel {
  Price price;
  Quantity quantity;

  friend constexpr bool operator==(const BookLevel&, const BookLevel&) noexcept = default;
};

/// One event from the depth diff stream. Quantities are absolute, not changes: a level's
/// quantity replaces whatever the book held at that price, and zero means the level is gone.
struct DepthDiff {
  std::string symbol;                 // "s"
  Timestamp event_time;               // "E"
  std::uint64_t first_update_id = 0;  // "U"
  std::uint64_t final_update_id = 0;  // "u"
  std::vector<BookLevel> bids;        // "b"
  std::vector<BookLevel> asks;        // "a"
};

/// A depth snapshot from the REST API.
struct DepthSnapshot {
  std::uint64_t last_update_id = 0;  // "lastUpdateId"
  std::vector<BookLevel> bids;       // best (highest) price first
  std::vector<BookLevel> asks;       // best (lowest) price first
};

/// One event from the public trade stream.
struct PublicTrade {
  std::string symbol;          // "s"
  Timestamp event_time;        // "E"
  Timestamp trade_time;        // "T"
  std::uint64_t trade_id = 0;  // "t"
  Price price;                 // "p"
  Quantity quantity;           // "q"
  /// "m". True when the buyer was the resting order, so the aggressor sold.
  bool buyer_is_maker = false;
};

/// A copy of a local book as of one update ID, best level first on both sides.
struct BookView {
  std::uint64_t update_id = 0;
  std::vector<BookLevel> bids;
  std::vector<BookLevel> asks;
};

}  // namespace fauxchange::feed
