#include "feed/verifier/history.hpp"

#include "feed/not_implemented.hpp"

// OWNER-WRITTEN. Every body below is a placeholder that fails loudly. Do not fill them in
// unless the project owner asks for exactly that; see CLAUDE.md.
//
// The constructor is the one exception: it does nothing rather than throw, so the first call
// into the class is what reports it as unimplemented.

namespace fauxchange::feed {

VerifierHistory::VerifierHistory(std::size_t) {}

void VerifierHistory::record_reconcile(const ReconcileReport&, Timestamp) {
  throw NotImplemented("VerifierHistory::record_reconcile");
}

void VerifierHistory::record_desync(DesyncCause, Timestamp) {
  throw NotImplemented("VerifierHistory::record_desync");
}

std::vector<MatchSample> VerifierHistory::samples() const {
  throw NotImplemented("VerifierHistory::samples");
}

std::optional<MatchSample> VerifierHistory::latest() const {
  throw NotImplemented("VerifierHistory::latest");
}

std::vector<DesyncEvent> VerifierHistory::desyncs() const {
  throw NotImplemented("VerifierHistory::desyncs");
}

std::uint64_t VerifierHistory::compared_total() const {
  throw NotImplemented("VerifierHistory::compared_total");
}

std::uint64_t VerifierHistory::misaligned_total() const {
  throw NotImplemented("VerifierHistory::misaligned_total");
}

std::uint64_t VerifierHistory::desync_total() const {
  throw NotImplemented("VerifierHistory::desync_total");
}

std::uint64_t VerifierHistory::ghosts_total() const {
  throw NotImplemented("VerifierHistory::ghosts_total");
}

}  // namespace fauxchange::feed
