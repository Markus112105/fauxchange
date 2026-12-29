#pragma once

// ============================================================================================
// TEMPORARY. DEMO MODE ONLY. DELETE THIS WHEN PHASE V IS DONE.
// ============================================================================================
//
// PlaceholderBook was written so the viewer had something to draw before the real book
// existed. DEMO mode still runs on it. It is not a book-sync implementation and must never
// become one:
//
//   - It ignores update IDs completely. No buffering, no gap detection, no resync.
//   - It is never verified against anything.
//   - Its book is therefore wrong in small ways. With the recorded fixture it drops the
//     diff that straddles the first snapshot, which the documented procedure would apply.
//
// The real thing is BookSync in src/feed/book_sync, which live mode uses. Nothing outside
// src/viewer/demo may include this file, and live mode never touches it.

#include "common/fixed_point.hpp"
#include "feed/types.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>

namespace fauxchange::viewer::demo {

class PlaceholderBook {
 public:
  /// Replaces everything with `snapshot`.
  void load(const feed::DepthSnapshot& snapshot);
  /// Writes each level of `diff` into the book, in whatever order diffs are handed over.
  void apply(const feed::DepthDiff& diff);
  void clear();

  [[nodiscard]] feed::BookView top(std::size_t max_levels) const;

 private:
  void set(feed::BookSide side, const feed::BookLevel& level);

  std::map<Price, Quantity, std::greater<>> bids_;
  std::map<Price, Quantity> asks_;
  std::uint64_t update_id_ = 0;
};

}  // namespace fauxchange::viewer::demo
