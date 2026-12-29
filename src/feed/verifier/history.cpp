#include "feed/verifier/history.hpp"

namespace fauxchange::feed {

VerifierHistory::VerifierHistory(std::size_t capacity) : capacity_(capacity) {}

void VerifierHistory::record_reconcile(const ReconcileReport& report, Timestamp at) {
  if (report.status == ReconcileStatus::Misaligned) {
    // Nothing was compared, so there is no match rate to keep.
    ++misaligned_total_;
    return;
  }
  ++compared_total_;
  ghosts_total_ += report.ghosts.size();
  // The two update IDs are equal in a Compared report, so either one identifies the book.
  samples_.push_back(
      MatchSample{at, report.local_update_id, report.bids, report.asks, report.passed});
  if (samples_.size() > capacity_) samples_.pop_front();
}

void VerifierHistory::record_desync(DesyncCause cause, Timestamp at) {
  ++desync_total_;
  desyncs_.push_back(DesyncEvent{at, cause});
  if (desyncs_.size() > capacity_) desyncs_.pop_front();
}

std::vector<MatchSample> VerifierHistory::samples() const {
  return {samples_.begin(), samples_.end()};
}

std::optional<MatchSample> VerifierHistory::latest() const {
  if (samples_.empty()) return std::nullopt;
  return samples_.back();
}

std::vector<DesyncEvent> VerifierHistory::desyncs() const {
  return {desyncs_.begin(), desyncs_.end()};
}

std::uint64_t VerifierHistory::compared_total() const {
  return compared_total_;
}

std::uint64_t VerifierHistory::misaligned_total() const {
  return misaligned_total_;
}

std::uint64_t VerifierHistory::desync_total() const {
  return desync_total_;
}

std::uint64_t VerifierHistory::ghosts_total() const {
  return ghosts_total_;
}

}  // namespace fauxchange::feed
