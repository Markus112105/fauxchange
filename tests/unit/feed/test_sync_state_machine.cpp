// SPECIFICATION for SyncStateMachine (src/feed/verifier). The implementation was written
// by a coding agent at the owner's request; these tests must pass, for it and for any rewrite.
//
// The machine answers one question for every reader: can the book be trusted right now?

#include "feed/support/feed_printers.hpp"  // IWYU pragma: keep (prints SyncState)
#include "feed/sync_state.hpp"
#include "feed/verifier/sync_state_machine.hpp"

#include <catch2/catch_test_macros.hpp>

#include <initializer_list>

using fauxchange::feed::SyncEvent;
using fauxchange::feed::SyncState;
using fauxchange::feed::SyncStateMachine;

namespace {

SyncStateMachine after(std::initializer_list<SyncEvent> events) {
  SyncStateMachine machine;
  for (const SyncEvent event : events)
    machine.on(event);
  return machine;
}

// One machine in each state, reached the way the driver would reach it.
SyncStateMachine initializing() {
  return after({});
}
SyncStateMachine synced() {
  return after({SyncEvent::BookSynced});
}
SyncStateMachine out_of_sync() {
  return after({SyncEvent::BookSynced, SyncEvent::GapDetected});
}
SyncStateMachine resyncing() {
  return after({SyncEvent::BookSynced, SyncEvent::GapDetected, SyncEvent::ResyncStarted});
}

}  // namespace

TEST_CASE("sync state: a new machine is INITIALIZING", "[verifier][feedspec]") {
  const SyncStateMachine machine;

  CHECK(machine.state() == SyncState::Initializing);
  CHECK_FALSE(machine.trustworthy());
}

TEST_CASE("sync state: the first sync makes the book SYNCED", "[verifier][feedspec]") {
  SyncStateMachine machine;

  machine.on(SyncEvent::BookSynced);

  CHECK(machine.state() == SyncState::Synced);
  CHECK(machine.trustworthy());
}

TEST_CASE("sync state: only SYNCED is trustworthy", "[verifier][feedspec]") {
  CHECK_FALSE(initializing().trustworthy());
  CHECK(synced().trustworthy());
  CHECK_FALSE(out_of_sync().trustworthy());
  CHECK_FALSE(resyncing().trustworthy());
}

TEST_CASE("sync state: any trouble takes a synced book to OUT_OF_SYNC", "[verifier][feedspec]") {
  SyncStateMachine machine = synced();

  SECTION("a gap in update IDs") {
    machine.on(SyncEvent::GapDetected);
  }
  SECTION("a lost connection") {
    machine.on(SyncEvent::ConnectionLost);
  }
  SECTION("a failed reconciliation or a violated invariant") {
    machine.on(SyncEvent::VerificationFailed);
  }

  CHECK(machine.state() == SyncState::OutOfSync);
  CHECK_FALSE(machine.trustworthy());
}

TEST_CASE("sync state: OUT_OF_SYNC stays until a resync starts", "[verifier][feedspec]") {
  SyncStateMachine machine = out_of_sync();

  machine.on(SyncEvent::ConnectionLost);
  CHECK(machine.state() == SyncState::OutOfSync);
  machine.on(SyncEvent::VerificationFailed);
  CHECK(machine.state() == SyncState::OutOfSync);
  machine.on(SyncEvent::GapDetected);
  CHECK(machine.state() == SyncState::OutOfSync);

  machine.on(SyncEvent::ResyncStarted);
  CHECK(machine.state() == SyncState::Resyncing);
}

TEST_CASE("sync state: a completed resync returns to SYNCED", "[verifier][feedspec]") {
  SyncStateMachine machine = resyncing();
  REQUIRE(machine.state() == SyncState::Resyncing);

  machine.on(SyncEvent::BookSynced);

  CHECK(machine.state() == SyncState::Synced);
  CHECK(machine.trustworthy());
}

TEST_CASE("sync state: a forced resync takes a synced book straight to RESYNCING",
          "[verifier][feedspec]") {
  // The viewer's "r" key: nothing is known to be wrong, but the book is being rebuilt and
  // must not be shown as live while that happens.
  SyncStateMachine machine = synced();

  machine.on(SyncEvent::ResyncStarted);

  CHECK(machine.state() == SyncState::Resyncing);
  CHECK_FALSE(machine.trustworthy());
}

TEST_CASE("sync state: losing the connection during a resync goes back to OUT_OF_SYNC",
          "[verifier][feedspec]") {
  SyncStateMachine machine = resyncing();

  machine.on(SyncEvent::ConnectionLost);
  CHECK(machine.state() == SyncState::OutOfSync);

  // The driver starts over once it is connected again.
  machine.on(SyncEvent::ResyncStarted);
  CHECK(machine.state() == SyncState::Resyncing);
  machine.on(SyncEvent::BookSynced);
  CHECK(machine.state() == SyncState::Synced);
}

TEST_CASE("sync state: starting a resync twice is still one resync", "[verifier][feedspec]") {
  SyncStateMachine machine = resyncing();

  machine.on(SyncEvent::ResyncStarted);

  CHECK(machine.state() == SyncState::Resyncing);
}

TEST_CASE("sync state: before the first sync, trouble leaves it INITIALIZING",
          "[verifier][feedspec]") {
  // There has never been a book to lose. RESYNCING and OUT_OF_SYNC both say "there was a
  // good book once", which would be untrue here.
  SyncStateMachine machine;

  SECTION("a lost connection") {
    machine.on(SyncEvent::ConnectionLost);
  }
  SECTION("a failed check, such as a stream that never sends anything") {
    machine.on(SyncEvent::VerificationFailed);
  }
  SECTION("the driver starting the procedure over") {
    machine.on(SyncEvent::ResyncStarted);
  }

  CHECK(machine.state() == SyncState::Initializing);
  CHECK_FALSE(machine.trustworthy());
}

TEST_CASE("sync state: a repeated sync report keeps it SYNCED", "[verifier][feedspec]") {
  SyncStateMachine machine = synced();

  machine.on(SyncEvent::BookSynced);

  CHECK(machine.state() == SyncState::Synced);
}

TEST_CASE("sync state: a full cycle", "[verifier][feedspec]") {
  SyncStateMachine machine;
  CHECK(machine.state() == SyncState::Initializing);

  machine.on(SyncEvent::BookSynced);
  CHECK(machine.state() == SyncState::Synced);

  machine.on(SyncEvent::GapDetected);
  CHECK(machine.state() == SyncState::OutOfSync);

  machine.on(SyncEvent::ResyncStarted);
  CHECK(machine.state() == SyncState::Resyncing);

  machine.on(SyncEvent::BookSynced);
  CHECK(machine.state() == SyncState::Synced);
}
