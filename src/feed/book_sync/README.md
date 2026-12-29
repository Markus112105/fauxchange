# src/feed/book_sync

**Written by a coding agent** at the project owner's request on 2026-12-29. `CLAUDE.md`
reserves this directory for the owner, who may rewrite it. Coding agents do not change it
unless the owner asks for exactly that.

`BookSync` keeps a local copy of one symbol's order book in step with the exchange, from a
REST depth snapshot plus the WebSocket depth diff stream. It follows the exchange's
documented "Managing a Local Order Book" procedure, which is quoted in full at the top of
`book_sync.hpp`.

It is pure logic. It links `fauxchange_common` only, does no I/O, and reads no clock. The
driver (`src/feed/feed_driver.cpp`, run by `src/feed/live_feed.cpp`, which owns the
connections) feeds it diffs and snapshots on one thread.

## Specification

`tests/unit/feed/test_book_sync.cpp`, replaying the files in `tests/fixtures`.

```sh
ctest --test-dir build -L feedspec          # with the verifier and the driver
./build/bin/unit_tests "[book_sync]"        # this directory only
```

For a rewrite, a suggested order, each step making a few more tests pass:

1. The accessors on an empty book, then buffering (`on_diff` before any snapshot,
   `wants_snapshot`).
2. `on_snapshot`: the snapshot becomes the book, buffered diffs that end at or before it are
   dropped, the rest are applied. Zero quantity removes a level; anything else replaces it.
3. `view`, `best_bid`, `best_ask`, `level_count`.
4. `SnapshotOutcome::TooOld` (a snapshot from too far back, one a single update short, and
   one that would have to bridge a hole among the buffered diffs) and `DiffOutcome::Stale`.
5. `DiffOutcome::Gap`: discard the book, keep the diff that revealed the gap as the first
   buffered event, and resync from the next snapshot.
6. `reset` and `erase_level`.
7. The recorded session, which replays 349 real diffs and compares the book against eleven
   snapshots the exchange served along the way.

## Left open by the tests

Details the tests do not pin down, described in `docs/DESIGN.md` under "Open questions for
the feed", and what this implementation does:

- a diff whose final update ID equals the book's update ID. The test accepts either
  `Applied` or `Stale`. Here: `Stale`;
- a snapshot whose `lastUpdateId` is exactly one less than the first buffered diff's first
  update ID. No test puts a book in this position, provided the diffs after a hole are kept
  (see open question 8 in `docs/DESIGN.md`). Here: `TooOld`, as step 4 is written;
- a hole among the buffered diffs while there is no book. Here: `on_diff` still answers
  `Buffered`, and `on_snapshot` finds the hole;
- a snapshot for a book that is already synced. Here: it replaces the book.

The buffer of diffs waiting for a snapshot has no size limit.

## Decided for you, and yours to reverse

One place where the tests took a side. The exchange's site says a diff that overlaps the
book's update ID and runs past it is applied; the older copy of the docs on the exchange's
GitHub says each diff must start exactly one after the previous one ended. The tests follow
the site. Two tests depend on it: "a diff that overlaps the book's update ID and runs past
it is applied" and "a diff that arrives early is a gap" (which replays the overlapping diff
on its way). See open question 4 in `docs/DESIGN.md`.
