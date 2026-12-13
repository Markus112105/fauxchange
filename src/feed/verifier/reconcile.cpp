#include "feed/verifier/reconcile.hpp"

#include "feed/not_implemented.hpp"

// OWNER-WRITTEN. Every body below is a placeholder that fails loudly. Do not fill them in
// unless the project owner asks for exactly that; see CLAUDE.md.

namespace fauxchange::feed {

ReconcileReport reconcile(const BookView&, const DepthSnapshot&, const ReconcileOptions&) {
  throw NotImplemented("reconcile");
}

std::optional<int> match_percent(const SideMatch&) {
  throw NotImplemented("match_percent");
}

AlignmentDecision align(std::uint64_t, std::uint64_t) {
  throw NotImplemented("align");
}

}  // namespace fauxchange::feed
