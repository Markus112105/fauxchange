#include "feed/verifier/sync_state_machine.hpp"

namespace fauxchange::feed {

SyncState SyncStateMachine::state() const {
  return state_;
}

bool SyncStateMachine::trustworthy() const {
  return state_ == SyncState::Synced;
}

void SyncStateMachine::on(SyncEvent event) {
  switch (event) {
    case SyncEvent::BookSynced:
      // A book known to be wrong is not made right by a late sync report: from OUT_OF_SYNC
      // the only way on is ResyncStarted.
      if (state_ != SyncState::OutOfSync) state_ = SyncState::Synced;
      return;

    case SyncEvent::GapDetected:
    case SyncEvent::ConnectionLost:
    case SyncEvent::VerificationFailed:
      // Before the first sync there is no book to lose, so the state stays as it is.
      if (state_ != SyncState::Initializing) state_ = SyncState::OutOfSync;
      return;

    case SyncEvent::ResyncStarted:
      // Before the first sync this is still the first attempt, not a resync.
      if (state_ != SyncState::Initializing) state_ = SyncState::Resyncing;
      return;
  }
}

}  // namespace fauxchange::feed
