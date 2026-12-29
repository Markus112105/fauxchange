# src/feed/verifier

The code here was written by a coding agent at the project owner's request on 2026-12-29. The
owner may rewrite it. The directory is still reserved for the owner: coding agents do not
change this logic unless the owner asks for exactly that (see `CLAUDE.md`).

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
ctest --test-dir build -L feedspec          # the whole feed specification
./build/bin/unit_tests "[verifier]"         # this directory only
```

A suggested reading order: the state machine (a transition table), the invariants (two short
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

## Choices the tests do not pin down

- `align()` in `reconcile.hpp`: a reference ahead of the book waits for it; one behind the
  book is discarded. The driver asks only when the reference matches none of the recent book
  states it keeps. The cost is that a snapshot older than those states, or whose update ID
  falls inside a batch of updates, is counted as misaligned and not compared. The
  alternatives are in `docs/DESIGN.md`, "Open questions for the feed".
- The cells marked `*` in the table in `sync_state_machine.hpp`: each takes the answer that
  never makes an untrusted book trusted.
- A side where the reference is empty and the local book is not does not pass, although no
  level was compared (`reconcile.hpp`).

## What the driver decides today

`src/feed/feed_driver.cpp` is outside this directory, and it holds some policy that could be
argued to belong here: ghost levels are erased only after a reconciliation that passed; one
desync is recorded per loss of trust; and the stall check counts depth diffs and trades but
not pings. It also decides when a book that has not been compared is given up on:

- a reference still ahead of the book one check interval after it arrived is counted as
  misaligned and ends the trust, as a stalled stream;
- three misaligned checks in a row end it, with a cause of their own;
- a book that no diff has changed for `invariants.stall_seconds` is given up on, as a stalled
  stream, if the latest check failed or is due and held back by a pause in requests.

Each of these replaces the connection. Resyncs then wait longer each time until a check has
passed. The driver also keeps the last 32 states of the book, and compares a reference
that arrives late with the state at the reference's own update ID; `align()` is given two
update IDs and never sees those states. Open questions 1, 5 and 10 in `docs/DESIGN.md` cover
these. Say the word and the interface changes.
