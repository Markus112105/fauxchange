#include "feed/verifier/invariants.hpp"

namespace fauxchange::feed {

std::optional<InvariantViolation> check_book(const BookFacts& facts,
                                             const InvariantLimits& limits) {
  // Crossed is checked first: it says the prices on screen are false. An empty side has no
  // best price, so such a book cannot be crossed.
  if (facts.best_bid && facts.best_ask && *facts.best_bid >= *facts.best_ask) {
    return InvariantViolation::CrossedBook;
  }
  if (facts.bid_levels > limits.max_levels_per_side ||
      facts.ask_levels > limits.max_levels_per_side) {
    return InvariantViolation::TooManyLevels;
  }
  return std::nullopt;
}

bool is_stalled(Timestamp last_frame_at, Timestamp now, const InvariantLimits& limits) {
  // Durations are signed, so a frame stamped later than `now` gives a negative silence,
  // which is below any threshold.
  const Duration silence = now - last_frame_at;
  return silence >= limits.stall_after;
}

}  // namespace fauxchange::feed
