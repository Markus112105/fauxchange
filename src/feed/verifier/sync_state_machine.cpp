#include "feed/verifier/sync_state_machine.hpp"

#include "feed/not_implemented.hpp"

// OWNER-WRITTEN. Every body below is a placeholder that fails loudly. Do not fill them in
// unless the project owner asks for exactly that; see CLAUDE.md.

namespace fauxchange::feed {

SyncState SyncStateMachine::state() const {
  throw NotImplemented("SyncStateMachine::state");
}

bool SyncStateMachine::trustworthy() const {
  throw NotImplemented("SyncStateMachine::trustworthy");
}

void SyncStateMachine::on(SyncEvent) {
  throw NotImplemented("SyncStateMachine::on");
}

}  // namespace fauxchange::feed
