# src/feed/verifier

**Owner-written.** The `.cpp` files here hold placeholders that throw `NotImplemented`. The
project owner implements them in Phase V (see `CLAUDE.md` and `docs/PLAN.md`). Coding agents
do not fill them in.

The verifier answers the question a synced book cannot answer about itself: is it still
right? It is four small, independent pieces of pure logic. None of them does I/O or reads a
clock; the driver in `src/feed/feed_driver.cpp` calls them and acts on what they return.

| File | What it decides | Specification |
| --- | --- | --- |
| `sync_state_machine.hpp` | INITIALIZING, SYNCED, OUT_OF_SYNC, RESYNCING, and whether the book may be shown as live. | `test_sync_state_machine.cpp` |
| `invariants.hpp` | Crossed book, stalled stream, level count past its limit. | `test_invariants.cpp` |
| `reconcile.hpp` | How well the local book matches a REST snapshot at the same update ID, per side, within the top N levels; which local levels are ghosts to prune. | `test_reconcile.cpp` |
| `history.hpp` | The rolling record of match rates and desync events the viewer displays. | `test_verifier_history.cpp` |

```sh
ctest --test-dir build -L feedspec          # all of it, fails until implemented
./build/bin/unit_tests "[verifier]"         # this directory only
```

A suggested order: the state machine (a transition table), the invariants (two short
functions), reconciliation (the substantial one), then the history (bookkeeping over
reconciliation reports).

## Defaults that are the owner's to change

The tests pin down rules that were chosen as reasonable defaults, not handed down by the
exchange. Each is explained where it is declared, and changing one means changing its tests:

- the compared window and what counts as a mismatch (`reconcile.hpp`);
- the ghost retention rule: a local level is pruned once an aligned reference snapshot
  covering its price no longer has it (`reconcile.hpp`);
- a book whose best bid equals its best ask counts as crossed (`invariants.hpp`);
- before the first sync, trouble leaves the state at INITIALIZING (`sync_state_machine.hpp`).

## Left open on purpose

`align()` in `reconcile.hpp` decides how a reference snapshot is lined up with the local
book when their update IDs differ. Only the equal-IDs case is specified. See
`docs/DESIGN.md`, "Open questions for the feed".

## What the driver decides today

`src/feed/feed_driver.cpp` is not owner-written, and it holds some policy that could be
argued to belong here: ghost levels are erased only after a reconciliation that passed; one
desync is recorded per loss of trust; a reference that never lines up is counted as
misaligned when the next one is due; and the stall check counts depth diffs and trades but
not pings. `align()` is given two update IDs and nothing else, so a policy that needs past
book states does not fit the interface as it is. Open questions 1, 5 and 10 in
`docs/DESIGN.md` cover these. Say the word and the interface changes.
