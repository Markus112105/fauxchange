#pragma once

// The sync state machine: the one place that says whether the local book can be trusted.
//
// Written by a coding agent at the project owner's request on 2026-12-29. The owner may
// rewrite it. The behavior is specified by tests/unit/feed/test_sync_state_machine.cpp.
//
// The machine is pure: events in, state out. It does no I/O and reads no clock. The driver
// (src/feed/feed_driver.cpp) turns what happens into events and feeds them in; readers such as
// the viewer only ever call state() or trustworthy().
//
// The transitions. A * marks a cell the tests do not specify:
//
//   from \ event  BookSynced    GapDetected    ConnectionLost  VerificationFailed  ResyncStarted
//   INITIALIZING  SYNCED        INITIALIZING*  INITIALIZING    INITIALIZING        INITIALIZING
//   SYNCED        SYNCED        OUT_OF_SYNC    OUT_OF_SYNC     OUT_OF_SYNC         RESYNCING
//   OUT_OF_SYNC   OUT_OF_SYNC*  OUT_OF_SYNC    OUT_OF_SYNC     OUT_OF_SYNC         RESYNCING
//   RESYNCING     SYNCED        OUT_OF_SYNC*   OUT_OF_SYNC     OUT_OF_SYNC*        RESYNCING
//
// The * cells take the safe answer. BookSynced from INITIALIZING or RESYNCING is the only way
// into SYNCED, so a book known to be wrong is never trusted again without a resync.
//
// OUT_OF_SYNC is also the request for a resync: the driver restarts the documented procedure
// and reports ResyncStarted, at once for a gap or a failed check, and on the next connection
// for a lost or stalled stream.

#include "feed/sync_state.hpp"

#include <cstdint>

namespace fauxchange::feed {

enum class SyncEvent : std::uint8_t {
  /// A snapshot was applied and the buffered diffs bridged: BookSync::on_snapshot returned
  /// SnapshotOutcome::Synced.
  BookSynced,
  /// BookSync::on_diff returned DiffOutcome::Gap.
  GapDetected,
  /// The connection to the exchange ended.
  ConnectionLost,
  /// A reconciliation failed, or an invariant was violated.
  VerificationFailed,
  /// The driver has started the documented procedure again.
  ResyncStarted,
};

class SyncStateMachine {
 public:
  /// The current state. A new machine is INITIALIZING.
  [[nodiscard]] SyncState state() const;

  /// True only when the book may be shown and used as live.
  [[nodiscard]] bool trustworthy() const;

  /// Applies one event.
  void on(SyncEvent event);

 private:
  SyncState state_ = SyncState::Initializing;
};

}  // namespace fauxchange::feed
