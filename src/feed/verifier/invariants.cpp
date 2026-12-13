#include "feed/verifier/invariants.hpp"

#include "feed/not_implemented.hpp"

// OWNER-WRITTEN. Every body below is a placeholder that fails loudly. Do not fill them in
// unless the project owner asks for exactly that; see CLAUDE.md.

namespace fauxchange::feed {

std::optional<InvariantViolation> check_book(const BookFacts&, const InvariantLimits&) {
  throw NotImplemented("check_book");
}

bool is_stalled(Timestamp, Timestamp, const InvariantLimits&) {
  throw NotImplemented("is_stalled");
}

}  // namespace fauxchange::feed
