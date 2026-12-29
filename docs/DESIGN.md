# Design

fauxchange is two things that share one codebase:

- **A terminal order-book viewer on a verified feed** (Phase V, in progress). It follows a
  real exchange's public market data, keeps a local order book, checks that book against the
  exchange, and never shows a book it cannot vouch for as if it were live.
- **A local mock exchange with a Binance-compatible Spot API** (Phases 1 to 6, planned). It
  has two modes:
  - **Sandbox.** A price-time-priority matching engine with fake balances. Local clients
    trade against each other.
  - **Replay.** Recorded market data (depth diffs and trades) is played back on a virtual
    clock, and user orders fill against it.

  Fault injection (latency, dropped messages, disconnects, rate-limit errors, sequence gaps)
  sits on top of both.

This document records the rules the code must follow and the decisions made so far. The
roadmap is in [PLAN.md](PLAN.md). Built so far: the build, the common types, the engine
interface, two REST endpoints (Phase 0), and the feed clients, the viewer and its DEMO mode
(Phase V). The book-sync and verifier logic behind the viewer's live mode is written too, by
coding agents at the owner's request, and live mode runs; Phase V's one-hour run has not
been done. Also written: the handler for a third REST endpoint, `GET /api/v3/depth`, with
the seeding of the order books it serves (ticket 0001-depth, taken ahead of Phase 2). It
goes through two methods of the engine, `OrderBook::add()` and `OrderBook::depth()`. Both
exist since 2026-12-28, written by a coding agent at the owner's request: `add()` for a
limit order that rests without trading, which is what the seeding needs, and `depth()`. With
them the server serves the seeded books. The rest of the engine, all matching included,
waits for the owner.
Sections below say which parts are built and which are planned.

## Architecture rules

These are the project's fixed rules. A change that breaks one needs the rule changed here
first, with a reason.

1. **The engine is single-threaded and deterministic.** The same input sequence always
   produces the same trades and the same final state.
2. **No wall-clock reads inside the engine.** Time comes in through the `Clock` interface,
   which has two implementations: a real clock for sandbox mode and a virtual clock for
   replay.
3. **All I/O lives at the edges.** Network, disk, and logging stay out of the engine. The
   engine takes commands and returns events; it knows nothing about HTTP or JSON.
4. **One sequenced event log.** Every state-changing command goes through a single sequenced
   log, so any run can be replayed exactly.
5. **Fixed-point integers.** Prices and quantities are integers inside the engine, never
   floats. They are converted to and from decimal strings at the API layer, respecting each
   symbol's tick size and step size.
6. **A state hash exists.** A hash function over the order book and balances backs the
   determinism tests.
7. **API facts are checked, not remembered.** Endpoint paths, field names, and error codes
   are verified against the current official API docs: Binance's Spot API docs for the mock
   exchange, and the docs of whichever exchange the feed reads for `src/feed`. Anything that
   could not be verified is marked `UNVERIFIED` in a comment and listed in
   [COMPATIBILITY.md](COMPATIBILITY.md#unverified).

The feed's book logic (`src/feed/book_sync`, `src/feed/verifier`) is held to rules 1, 2, 3
and 5 exactly as the engine is: deterministic, no clock, no I/O, fixed-point. See
[Feed and viewer](#feed-and-viewer).

How each rule is enforced today:

| Rule | Enforcement in Phase 0 |
|---|---|
| 1 Deterministic | `tests/unit/engine/test_determinism.cpp` replays command streams and compares events and hashes. Fails until the engine exists. |
| 2 No clock in the engine | The `OrderBook` interface takes no clock and no timestamps. `SystemClock` is the only code that reads `std::chrono::system_clock`. |
| 3 I/O at the edges | The build: `fauxchange_engine` links only `fauxchange_common`, so it cannot include Boost, JSON, or logging headers. |
| 4 Event log | Not built yet (Phase 1/2). The interface is already command in, events out. The rule binds once the log exists: that is the owner's decision for ticket 0001-depth. Until then the seeded books of `GET /api/v3/depth` are filled at start-up, before the server listens, by a fixed, ordered list of `add()` calls that passes through no log, because none exists. When the owner builds the log, seeding has to be routed through it. |
| 5 Fixed point | `Price` and `Quantity` in `src/common/fixed_point.hpp`. The config loader rejects JSON numbers for decimal fields. |
| 6 State hash | `OrderBook::state_hash()` is declared with its requirements; the body is Phase 1. |
| 7 Checked API facts | Sources are cited in comments next to the code; open items carry `UNVERIFIED`. |

## Repository layout

```
src/common/              fixed-point types, Clock interface, config
src/engine/              order book, matching, balances   (owner-written; interface only so far,
                         except add() for resting orders and depth())
src/api/                 the seed orders and the order books behind GET /api/v3/depth
src/api/rest/            REST handlers, signature checking, error mapping
src/api/ws/              WebSocket stream server           (Phase 3)
src/replay/              recorder, log format, fill model  (Phase 4; fill model is owner-written)
src/faults/              fault injection                   (Phase 5)
src/main.cpp             wiring only
src/feed/                reading a real exchange's public market data (Phase V)
src/feed/feed_driver.*   the glue that calls book sync and the verifier (pure logic)
src/feed/live_feed.*     the queue, threads and sockets around the driver
src/feed/ws_client/      TLS WebSocket client: reconnect with backoff, ping/pong
src/feed/rest_client/    HTTPS GET, for depth snapshots
src/feed/book_sync/      the local order book           (reserved for the owner; written by
                         a coding agent at the owner's request)
src/feed/verifier/       state machine, reconciliation,
                         invariants, history            (the same)
src/viewer/              the terminal UI
src/viewer/demo/         TEMPORARY: placeholder book and fixture replay for DEMO mode
tools/capture/           records raw feed messages into a fixture file
tests/unit/              Catch2 tests
tests/fixtures/          recorded and hand-written market data the tests replay
tests/compat/            Python tests running real client libraries against the server
tests/conformance/       offline, automated black-box tests, written from a ticket and its spec
bench/                   benchmark harness calling the engine directly, no network
docs/                    PLAN.md, DESIGN.md, DECISIONS.md, FILL_MODEL.md, COMPATIBILITY.md
config/                  example config files
```

`tests/conformance` is the place of the offline, automated black-box tests; those of ticket
0001-depth are among them. The comparison against the Spot Testnet that Phase 2 plans is
separate work: it is run by hand, it is not written yet, and it gets a subdirectory of its
own when it is written.

The code builds as a handful of static libraries, and the link lines are the dependency
rules. A library is usually one directory under `src/`; `src/feed` is split in two, the pure
logic (`fauxchange_feed_core`) and the parts that do I/O (`fauxchange_feed`):

```
fauxchange (main.cpp) ──> fauxchange_api ──> fauxchange_engine ──> fauxchange_common
                                    └─────> Boost (Asio, Beast), nlohmann/json
bench ──────────────────> fauxchange_engine ──> fauxchange_common
viewer ─────────────────> fauxchange_viewer ──> fauxchange_feed ──> fauxchange_feed_core ──> fauxchange_common
                                    │                   └─────> Boost (Asio, Beast), OpenSSL, nlohmann/json
                                    └─────> FTXUI
capture ────────────────> fauxchange_feed
unit_tests ─────────────> all of the above
```

`fauxchange_feed_core` is `src/feed/book_sync` and `src/feed/verifier`. Like the engine, it
links `fauxchange_common` and nothing else, so the book logic cannot reach the network, a
JSON parser, or the terminal even by accident.

`fauxchange_common` uses nlohmann/json privately, for the config loader only. Nothing that
links `fauxchange_common` can see JSON headers through it.

The server binary links the engine through `fauxchange_api`, for the depth endpoint: the API
layer fills order books at start-up and reads them. The dependency runs one way, and the
engine includes nothing of the API layer. The order endpoints are still Phase 2.

## Data flow

Built today:

```
HTTP request ──> HttpServer ──> Router ──> HTTP response
                                  │
                             Clock, Books
```

`Books` (`src/api/books.hpp`) is the configured symbol names and, when the config has
`seeded_books`, one `OrderBook` per symbol. The books are filled at start-up, before the
server listens, and the router only reads them: `GET /api/v3/depth` writes out what
`OrderBook::depth()` returns. A level is kept nowhere else. `OrderBook::add()` exists for the
kind of order a seed order is, a limit order that rests without trading, and
`OrderBook::depth()` exists, so a server whose config has `seeded_books` starts with its books
filled. A server without the key holds no book.

Planned, once the engine and the order endpoints exist:

```
REST / WS request
      │  parse, authenticate, convert decimal strings to fixed point
      ▼
   command ──> sequencer: assign sequence number and timestamp (from Clock), append to log
      │
      ▼
   engine (single thread): order book, balances ──> events
      │
      ▼
   API layer: events become REST responses, depth diffs, trades, execution reports
```

The sequencer is the only place that reads the clock on behalf of the engine. A logged
command carries its timestamp, so replaying the log does not need the original clock.

## Time

`Clock` (in `src/common/clock.hpp`) has one method, `now()`, returning a `Timestamp` in
microseconds since the Unix epoch.

- `SystemClock` reads the wall clock. Sandbox mode uses it.
- `VirtualClock` stands still until it is advanced. Replay will drive it from recorded
  timestamps, and tests set it by hand. It refuses to move backwards.

Microseconds were chosen because the Binance API reports milliseconds by default and
microseconds on request (`X-MBX-TIME-UNIT: MICROSECOND`), and its public spot data files
have used microseconds since 2025.

"Time" in price-time priority is arrival order, not a timestamp. Two orders can never tie,
and the book needs no clock at all.

## Fixed-point numbers

`Price` and `Quantity` are distinct types wrapping an `int64_t` that counts units of 1e-8.

- Eight decimals matches the precision of the decimal strings in Binance's API responses.
- The range is 0 to 92,233,720,368.54775807.
- `Price` and `Quantity` cannot be mixed: adding or comparing one with the other does not
  compile.
- Parsing is exact. Input that would need rounding (a non-zero ninth decimal) is an error,
  not a silently different number. Signs, exponents and whitespace are rejected.
- Formatting always prints eight decimals, as the API does.
- `is_multiple_of` implements the tick-size and step-size checks.

One thing to know before writing balance code: `price * quantity` does not fit in 64 bits
when both are scaled by 1e8. Notional values need a 128-bit intermediate (`__int128` on
GCC and Clang) before dividing the scale back out.

## Threading

The server runs one thread: `main` calls `io_context::run()`, and every connection is a
coroutine on that context. Requests are therefore handled one at a time, which is exactly
what a single-threaded engine needs, and there are no locks anywhere.

If I/O ever needs its own threads, the rule stays the same: only one thread touches the
engine, and other threads hand it commands through a queue.

The viewer is the first program here with more than one thread, and it follows that rule.
See [Feed and viewer](#feed-and-viewer).

## Feed and viewer

Built in Phase V, except where marked.

```
                       network thread                          feed thread                       UI thread
                ┌──────────────────────────┐          ┌──────────────────────────┐        ┌───────────────────┐
exchange ─wss──>│ WsClient    stamp, parse │          │ FeedDriver               │        │ render at a fixed │
exchange <─https│ RestClient  stamp, parse │─ queue ─>│   BookSync               │─ view ─>│ frame rate        │
                └──────────────────────────┘          │   verifier               │        └───────────────────┘
                              ▲                        └────────────┬─────────────┘                  │
                              └──── snapshot requests, reconnect ───┘ <──── resync, switch symbol ───┘
```

### The threading rule

**Network threads enqueue. One thread owns the book.**

- The **network thread** runs the WebSocket and REST clients on one `io_context`. For each
  message it reads the `Clock` for a receive timestamp, parses the JSON into a `DepthDiff`,
  `PublicTrade` or `DepthSnapshot`, and pushes the result onto a `MessageQueue`. It never
  touches the book, the verifier, or anything they own.
- The **feed thread** is the only thread that calls `BookSync` or the verifier. It takes
  one message at a time off the queue and hands it to the `FeedDriver`. What the driver
  wants from the network (a snapshot, a reconnect) it asks for by posting to the network
  thread; the answer comes back through the same queue. After each batch of messages the
  feed thread builds a `FeedView`, a plain copy with no ties to the book, and publishes it.
- The **UI thread** takes the latest published `FeedView` once per frame, draws it, and
  sleeps until the next frame. Publishing and reading are each a pointer copy under a lock
  (`Published<T>`), so a slow terminal cannot hold up the feed and a burst of messages
  cannot hold up the picture. Key presses that concern the feed ("r", "s") are put on the
  same queue as everything else.

The queue is unbounded. Its high-water mark is recorded (`MessageQueue::high_water_mark()`),
but nothing reads it yet: it is neither on screen nor logged. Showing it, or bounding the
queue, is a decision for when a consumer has been seen to fall behind.

### Who writes what

| Part | Where | Written by |
|---|---|---|
| WebSocket and REST clients, parser, config, queue, fixtures | `src/feed` | contributors |
| Applying snapshots and diffs to a local book | `src/feed/book_sync` | reserved for the owner; the present code is a coding agent's |
| Sync state machine, reconciliation, ghost pruning, invariants, history | `src/feed/verifier` | reserved for the owner; the present code is a coding agent's |
| `FeedDriver` and `LiveFeed`: calling the above in the right order | `src/feed` | contributors |
| Terminal UI | `src/viewer` | contributors |
| Placeholder book and fixture replay for DEMO mode | `src/viewer/demo` | contributors; temporary |

The two reserved parts were written on 2026-12-29, when the owner asked for live mode to be
finished ([DECISIONS.md](DECISIONS.md#finishing-live-mode)). They stay reserved: the owner may
rewrite them, and nobody else changes them unless the owner asks.

The driver holds no opinions about order books. Every judgment (is this diff in sequence,
does the book match, is it crossed, can it be trusted) is made by a function in one of those
two directories and the driver acts on the answer.

### How the architecture rules apply

| Rule | In the feed |
|---|---|
| Deterministic | `BookSync`, the verifier and `FeedDriver` are single-threaded and take everything as arguments. The same messages in the same order give the same book and the same verdicts, which is what lets the tests replay fixture files. |
| No clock in book logic | None of them reads a clock. Receive timestamps are stamped by the clients from the `Clock` they are given, and the driver is passed the time with every call. The tests use a `VirtualClock` and hand-made timestamps. |
| I/O at the edges | `fauxchange_feed_core` links only `fauxchange_common`. The driver returns the I/O it wants as a value (`DriverActions`); `LiveFeed` performs it. |
| Fixed point | Prices and quantities are `Price` and `Quantity` from the parser to the screen. The parser rejects JSON numbers where the exchange sends decimal strings. The viewer formats them with integer math. |
| Checked API facts | `src/feed/endpoints.hpp` and `parse.hpp` cite the exchange's docs. The list of what the feed uses is in [COMPATIBILITY.md](COMPATIBILITY.md#endpoints-the-feed-reads). |

### Trust

The sync state machine has four states and one of them means "this book follows the
exchange": SYNCED. Everything a reader needs is in `FeedView::trustworthy`.

When the book stops being trusted, the driver keeps the last trusted top of book for
display. The viewer draws it dimmed, under a banner that says STALE and names the state, so
a stale book is never on screen looking like a live one. The same goes for DEMO mode's
scripted states.

Trust is lost on: a gap in update IDs, a lost connection, a stalled stream, a failed
reconciliation, three checks in a row that could not be lined up with the book, a violated
invariant, and a requested resync. Two cases count as a stalled stream although trades still
arrive: a reference snapshot that is ahead of the book and is not reached within one check
interval, and a book that no diff has changed for `invariants.stall_seconds` while the latest
check got no answer or may not be made. Trust is regained only by completing the exchange's
documented sync procedure again.

### Reconciliation, and why update IDs must match

A book can pass every sequence check and still be wrong, for example if the exchange stops
reporting a level without sending its removal. So every `reconcile.interval_seconds` the
driver fetches a fresh REST snapshot and compares the top N levels of each side.

**Comparing at mismatched update IDs gives false alarms.** A snapshot taken at update 1000
and a local book at update 1003 differ by three updates that nobody got wrong. Reporting a
match rate for that pair would turn ordinary market activity into "desyncs", and the busier
the market the worse the number would look. `reconcile()` therefore compares only when the
two update IDs are equal and otherwise reports `Misaligned`, which is counted separately
and is never a verdict on the book.

**A reference usually arrives late.** On a live stream the book has moved on by the time the
snapshot is in. The driver therefore remembers the last few dozen states of the book, one per
applied diff, and compares a reference with the state at exactly its update ID. A reference
that is ahead of the book waits for the book to reach it. One that is behind and matches no
remembered state is discarded and counted as misaligned. The evidence for this is under
[question 1](#open-questions-for-the-feed).

### DEMO mode

DEMO mode was built before `BookSync` and the verifier existed, and it still does not use
them. `viewer --demo <fixture>` replays a recorded fixture through `PlaceholderBook`, a few
lines that write levels into two maps and ignore update IDs altogether. It lives in
`src/viewer/demo`, outside `src/feed/book_sync`, with TEMPORARY at the top of every file.
Every frame says DEMO, and no match rate is ever shown in it, because nothing is measured.
Whether it moves to `BookSync` or goes is open (question 9 below).

## Configuration format: JSON

The config file is JSON, parsed with comments allowed. The reasons:

- **No new dependency.** nlohmann/json is already required for the API layer. YAML would add
  a second parser to fetch, build, and trust.
- **Explicit types.** Tick sizes and balances must reach the fixed-point parser as strings.
  In JSON, `"0.10"` is a string and `0.10` is a number, and the loader rejects the number.
  YAML's implicit typing makes that distinction easy to get wrong: an unquoted `0.10` is a
  float, and unquoted `no` or `on` can become booleans.
- **Comments are available anyway.** JSON's usual weakness for config files is the lack of
  comments. The parser accepts `//` and `/* */`, and the example file uses the `.jsonc`
  extension so editors and GitHub highlight it correctly.

The cost is more punctuation than YAML. For a file this small that is acceptable.

Unknown keys are errors, so a misspelled option fails at startup instead of being ignored.

## Dependencies

| Dependency | Version | How it is obtained |
|---|---|---|
| Boost (Asio, Beast) | 1.83 or newer; tested with 1.83 and 1.92 | system package, header-only use |
| nlohmann/json | 3.12.0 | fetched at configure time, pinned by SHA-256 |
| spdlog | 1.17.0 | fetched at configure time, pinned by SHA-256 |
| Catch2 | 3.16.1 | fetched at configure time, pinned by SHA-256 |
| OpenSSL | 3.0 or newer; tested with 4.1 | system package; TLS for the feed clients, and HMAC-SHA256 from Phase 2 |
| FTXUI | 7.0.3 | fetched at configure time, pinned by SHA-256; the viewer's terminal UI |

Python (pytest, ccxt, python-binance) is used only by the tests under `tests/compat` and
`tests/conformance`, in one virtual environment of its own, kept under `tests/compat`.

## Testing

| Suite | What it checks | Command |
|---|---|---|
| Unit tests | `src/common`, the REST router and HTTP server, the feed clients against a loopback TLS server, the parser, config and fixtures, and the viewer's drawing and DEMO mode | `ctest --test-dir build -LE "engine\|feedspec"` |
| Engine specification | The behavior Phase 1 must implement. Fails until then, except the one test case that needs only `add()` for resting orders and `depth()`. The label also holds the unit tests of `GET /api/v3/depth` that go through `OrderBook::add()` and `OrderBook::depth()` (tags `[depth][engine]`); they pass now that those two methods exist. | `ctest --test-dir build -L engine` |
| Feed specification | The behavior of `src/feed/book_sync` and `src/feed/verifier`, and the driver that runs on top of them. Must pass. | `ctest --test-dir build -L feedspec` |
| Compat tests | Unmodified ccxt and python-binance against the running server | `pytest tests/compat` |
| Black-box tests | The running server over HTTP on loopback, against a ticket's spec: offline and automated. Their place is `tests/conformance`; those of ticket 0001-depth are among them. Those marked `waits_for_engine` need a seeded book, which the server can build now that `OrderBook::add()` and `OrderBook::depth()` exist. | `tests/compat/.venv/bin/python -m pytest tests/conformance -v` |
| Testnet comparison (Phase 2) | Response shapes against the real Spot Testnet. Separate work from the black-box tests: run by hand, not written yet, and it gets a subdirectory of its own when it is written. | — |
| Sanitizers | All of the above under ASan and UBSan | configure with `-DFAUXCHANGE_SANITIZE=ON` |

## Decisions made in Phase 0

These shaped the engine interface and its tests. They are defaults, not rules: the owner can
change any of them in Phase 1 by changing the tests and the contract in
`src/engine/order_book.hpp` together.

- **The caller assigns order ids.** The book never generates one, so a replayed command log
  carries its ids with it.
- **The book has no notion of time.** No timestamps on orders, trades, or events. The
  sequencer stamps commands, and events inherit the stamp of the command that caused them.
- **One event type for every non-fill exit.** `OrderCanceled` carries a reason: user
  request, IOC remainder, FOK not fillable, or market order out of liquidity. The API layer
  maps the first to order status `CANCELED` and the rest to `EXPIRED`, following Binance's
  enum definitions.
- **IOC and FOK orders that cannot trade are accepted and then canceled, not rejected.**
  This follows Binance's enums: such orders reach status `EXPIRED`, which means they were
  accepted first.
- **A market order on an empty book follows the general rule:** accepted, then canceled in
  full. See [COMPATIBILITY.md](COMPATIBILITY.md#unverified) for why this one is marked
  unverified.
- **`add` and `cancel` return a `std::vector<Event>`.** Simple to test. It allocates per
  call; if the benchmark shows that matters, switch to a caller-owned buffer.
- **Test orders never share an account.** The engine tests give every order its own account
  id, so they hold under any self-trade rule.

## Decisions made in Phase V

Defaults chosen while writing the interfaces and their tests. Like the Phase 0 ones, they
are the owner's to change, by changing the tests and the header comments together.
Choices about the work itself (which exchange, which libraries, how the brief was read) are
logged in [DECISIONS.md](DECISIONS.md).

- **Default exchange: binance.us.** From the development machine `api.binance.com` and
  `stream.binance.com` answer HTTP 451; `api.binance.us` and `stream.binance.us` work. Both
  base URLs are config values (`exchange.rest_base_url`, `exchange.ws_base_url`) and appear
  nowhere in the code.
- **TLS only.** The feed clients accept `https` and `wss` base URLs and nothing else, and
  verify the server's certificate and host name. There is no plain-text mode to
  misconfigure. Tests use a loopback TLS server with a throwaway certificate.
- **`BookSync` reports, the state machine judges.** `BookSync` returns what happened to
  each diff and snapshot (`Applied`, `Gap`, `TooOld`, ...) and knows nothing of the four
  states. The driver turns outcomes into events for `SyncStateMachine`. Each piece can be
  tested without the other.
- **After a gap, the diff that revealed it is kept.** The documented procedure says to
  restart from the beginning, and the first step of that is buffering. The gapped diff is
  the first event of the new stream, so `BookSync` keeps it rather than waiting for another.
- **A diff that overlaps the book's update ID and runs past it is applied.** That is the
  documented rule read literally (`u` not less than the book's ID, `U` not greater than the
  ID plus one), and it is the same rule that lets the first diff straddle the snapshot.
- **A best bid equal to the best ask counts as crossed.**
- **The ghost retention rule.** A local level is pruned once a reference snapshot at the
  same update ID, whose price range covers the level, no longer has it. Levels beyond the
  reference's last price are not judged at all, even when the reference happens to show
  the whole side: `reconcile()` is not told the snapshot's `limit`, so it cannot know that.
- **A mismatch at the same update ID fails the reconciliation** (`min_match_percent` 100),
  and a failed reconciliation is a resync. Ghost levels outside the top N are pruned without
  one.
- **Only market data shows the stream is alive.** A stall means no depth diff and no trade
  for `invariants.stall_seconds`. Pings do not count and are not passed to the driver: a
  connection that answers pings and has stopped sending data is exactly the case the check
  is for. See open question 5 for what this costs on a quiet symbol.
- **A stall replaces the connection.** A silent stream cannot be told apart from a dead one.
- **A hole among the buffered diffs makes the snapshot unusable.** `BookSync::on_snapshot`
  answers `TooOld` when the buffered diffs after the snapshot are not continuous, the same
  answer as for a snapshot that ends before the first buffered diff. No separate outcome
  was added for it.
- **Requests to the exchange are paced by the driver.** A sync snapshot that fails or cannot
  be used is retried after 1 s, then 2 s, 4 s and so on up to 60 s, and a sync resets the
  wait. Resyncs have a wait of their own: the first after a loss of trust starts at once, the
  next after 1 s, then 2 s, 4 s and so on up to 60 s, and only a check that passed resets it.
  The later of the two waits counts. A lost connection adds nothing to either; the WebSocket
  client has its own back-off. A resync asked for with `r` is ignored within 10 s of the last one, and a symbol
  switch within 5 s of the last. A `limit=5000` snapshot costs 250 of the 6000 request
  weight a minute allows; a fixed one-second retry would spend 15000. A symbol switch
  replaces the driver, so the old driver hands all of its pacing to the new one: a
  rate-limit pause, the wait in progress, how long the next retry and the next resync will
  wait, and when the last requested resync was carried out. A rate-limit answer to a request made before the
  switch still counts. With nothing failing, the most the keys can cause is 12 switches and
  6 resyncs a minute, 4500 of the 6000. While the snapshot a sync needs is being held back
  (the stream is connected, the book is not yet trusted) and there is no other notice to
  show, the view's notice says so. A reconcile request held back on a trusted book shows
  nothing.
  Two known limits. With `reconcile.interval_seconds` longer than `invariants.stall_seconds`,
  a quiet symbol stalls before a check can pass, so its resync wait grows and it is trusted
  less of the time. And the waits are kept as wall-clock times: a system clock set back by an
  hour can delay a resync by up to that long. The book is shown as untrusted meanwhile, and
  `r` ends the wait, unless `r` had been used shortly before the clock was changed.
- **The viewer believes a view only when everything agrees.** A book is drawn as live when
  the view is trusted, its state is SYNCED and the feed is running. A stopped feed gets a
  STOPPED badge in place of its last state, and its last match rate, counters and clock
  stay on screen dimmed. The match rate and the message rate say "at the end", the clock
  says "last update", and ages are counted back from that time ("4s earlier"), because the
  view no longer moves and "ago" would stop being true. The trade tape is left as it is:
  each trade carries its own time. A match rate measured before the book was last rebuilt
  is shown dimmed and marked "before resync", on a running feed and on a stopped one.
- **A fresh snapshot that breaks an invariant is followed by a wait.** If the book is crossed
  or too large right after a sync, asking again at once would most likely get the same book
  and spend another full snapshot. The driver backs off instead.
- **A desync event is recorded once per loss of trust.** Trouble while the book is already
  untrusted is not a second one.
- **Before the first sync, trouble leaves the state at INITIALIZING.** OUT_OF_SYNC and
  RESYNCING both say there was a good book once.
- **The REST client opens a connection per request.** Snapshots are seconds apart; a fresh
  connection cannot inherit a half-broken one.
- **FTXUI for the terminal UI,** as planned. No reason was found to use anything else. The
  frame loop is driven by hand (`Loop::RunOnce`) so the frame rate is fixed and the UI never
  blocks on input.
- **Fixture files are JSON Lines holding the raw messages byte for byte.** Tests parse them
  with the parser the live feed uses, so a fixture exercises the same code path as the wire.

## Open questions for the feed

The tests leave each of these open on purpose. Some were answered on 2026-12-29, when live
mode was finished. Those answers were chosen by the coding agents, not by the owner, and are
the owner's to change; each is marked **Answered** below. The rest are for the owner.

1. **Aligning a reference snapshot with the book.** Depth diffs arrive in batches, so the
   local book only ever exists at the update IDs where a batch ends. A snapshot's
   `lastUpdateId` can be one of those, or fall inside a batch, or be ahead of or behind the
   book when it arrives. `align()` in `verifier/reconcile.hpp` is where the policy goes;
   only "equal IDs: compare now" is specified. Options: compare only on arrival and discard
   otherwise; hold a snapshot that is ahead and compare when the book reaches exactly that
   ID; keep recent book states to meet a snapshot that is behind; or ask again until one
   lands. One data point, not a rule: in the recorded fixture (a quiet two minutes, a diff
   every 221 ms at the median) all eleven reference snapshots arrived with a `lastUpdateId`
   equal to the final update ID of the last diff already received. A busy market may look
   nothing like that.
   `align()` is given the two update IDs and nothing else, so it cannot reach past book
   states itself. Keeping them is the driver's part, which looks among them before it asks
   `align()`.

   **Answered (2026-12-29): keep recent book states.** `FeedDriver` remembers the last few
   dozen states and compares a reference with the one at exactly its update ID. `align()`
   waits for a reference that is ahead of the book, and discards one that is behind and not
   remembered. The evidence is the first live run, against binance.us: every reference
   snapshot arrived 1 to 3 diffs behind the book, so comparing on arrival would have compared
   nothing. In a 50-second capture (383 diffs, 10 snapshots) all ten `lastUpdateId`s were
   exactly the final update ID of a diff, so a remembered state exists to compare with. A
   reference that falls inside a diff would still be misaligned; none has been seen.
2. **A diff whose final update ID equals the book's.** The documented text says to ignore an
   event whose `u` is *less than* the book's ID in one place and to discard buffered events
   whose `u` is *less than or equal to* the snapshot's in another. Applying such a diff is
   harmless (it restates the book), so the test accepts either `Applied` or `Stale`.
   **Answered (2026-12-29): `Stale`.** Such a diff holds nothing the book lacks.
3. **A snapshot whose `lastUpdateId` is one less than the first buffered diff's `U`.** Step
   4 of the procedure rejects it ("strictly less than"), although the diff would follow on
   from it exactly. No test covers this boundary.
   **Answered (2026-12-29): `TooOld`,** as step 4 is written. The cost is one more snapshot.
4. **Strictness after sync.** The rule is often stated as "each diff's first update ID
   must follow the previous diff's last". The documented procedure is looser: it also
   accepts an overlapping diff. The tests follow the documented procedure. If strictness is
   wanted, two tests change: "a diff that overlaps the book's update ID and runs past it is
   applied", and "a diff that arrives early is a gap", which replays that diff on its way.
   The exchange's own documents disagree here. The site (docs.binance.us, the baseline for
   this project) has the looser text quoted in `book_sync.hpp`. The copy of the docs on the
   exchange's GitHub, last updated in 2024, still has the older strict sentence: "each new
   event's U should be equal to the previous event's u+1". Step 5 of the site's text is
   also not literally true of real data: in the recorded fixture the snapshot is as of
   update ...623 and the first diff applied is [...624, ...624], which follows it and does
   not contain it.
   `BookSync` follows the tests, so the looser rule is what runs. Still open for the owner.
5. **What a stall is.** The driver counts depth diffs and trades, and not pings (the
   exchange documents a ping every 20 seconds). So a connected stream that stops sending
   data is caught. The cost: a symbol with no book change and no trade for
   `invariants.stall_seconds` (30 by default) is treated as stalled, reconnected and
   resynced, though nothing was wrong. That is safe and costs a snapshot each time; for a
   quiet symbol the setting should be raised. Counting pings has the opposite fault: it
   never fires while the connection is up. `is_stalled()` only compares two times; what
   counts as a message is decided in `FeedDriver` and is a few lines to change.
   One case the stall check does not catch: depth diffs stop while trades keep arriving.
   **Answered (2026-12-29): the checks catch it, whether or not they are answered.** What
   counts as a message is unchanged. A reference that is still ahead of the book one check
   interval after it arrived shows that the exchange had updates the stream never delivered.
   If the latest check failed, or is due and held back by a pause the exchange asked for, a
   book that no diff has changed for `stall_seconds` is given up on without that proof. In
   both cases the driver stops trusting the book, records a stalled stream, and replaces the
   connection. None of this happens before the next check is due, so with a long
   `reconcile.interval_seconds` a stopped stream can go unnoticed for that long, and then for
   one interval more while the reference waits. Three checks in a row that could not be lined
   up with the book end the trust in it too, with a cause of their own.
6. **How deep the reference snapshot goes.** The ghost rule can only judge prices the
   reference covers. `reconcile.snapshot_limit` is 1000 (request weight 50); 5000 would
   cover far more of the book at weight 250 per check. Whether the exchange ever leaves a
   ghost level behind has not been observed either way.
7. **A snapshot arriving for a book that is already synced,** or with nothing buffered. The
   driver never does this (it calls `reset()` first), so `BookSync::on_snapshot` is
   unspecified there.
   **Answered (2026-12-29): the snapshot becomes the book,** replacing any there was. No test
   covers it.
8. **A gap inside the buffered diffs.** The snapshot's answer is specified (`TooOld`, see
   the decisions above). What `on_diff()` should answer for the diff that leaves the hole,
   while there is still no book, is not: the tests do not look at it, so the hole may be
   noticed when the diff arrives or when the snapshot does. Two consequences. The test
   does require `wants_snapshot()` to stay true after the refusal, so the diffs from the
   hole onward have to be kept, as a gap keeps the diff that revealed it; an implementation
   that empties its buffer there fails that line. And if `on_diff()` answers `Gap` for the
   hole diff, the driver reports `GapDetected` from INITIALIZING or RESYNCING, which are
   cells the state-machine tests leave blank.
   **Answered (2026-12-29): `Buffered`.** The hole is found when the snapshot arrives, because
   whether it matters depends on where the snapshot falls. The diffs from the hole onward are
   kept.
9. **Whether DEMO mode outlives the placeholder.** Once `BookSync` exists the replay could
   run through it, which would make the demo an honest offline mode. Or it can go.
   `BookSync` exists since 2026-12-29; this is still open.
10. **Policy that sits in the driver and not in the verifier.** `FeedDriver` was written by
    the agent and makes these choices, each of which the owner may want inside the verifier
    instead: ghost levels are erased only after a reconciliation that passed; trouble while
    the book is already untrusted is not a second desync; a reference that never lines up
    with the book is counted as misaligned (the driver builds that report itself); how long a
    reference may stay ahead of the book, how many misaligned checks in a row end the trust,
    and when a book that stands still and cannot be checked is given up on; and what counts as
    a message for the stall check. Moving any of them
    means widening the verifier's interface. Since 2026-12-29 the driver also holds the
    remembered book states of question 1 and the waits before a sync snapshot is asked for
    again. Still open.
11. **Loose ends in the specification.** `InvariantViolation::StalledStream` is returned by
    no function (the driver calls `is_stalled()` directly), and a few cells of the state
    machine's transition table are left blank by the tests (the header shows which).
    **The blank cells were answered on 2026-12-29,** each so that an untrusted book is never
    made trusted: `BookSynced` in OUT_OF_SYNC changes nothing, `GapDetected` leaves
    INITIALIZING as it is, and `GapDetected` or `VerificationFailed` in RESYNCING gives
    OUT_OF_SYNC. `StalledStream` is as it was.
12. **An empty side against one that is not.** Found while `reconcile()` was written: if the
    reference has no levels on a side and the local book has some, no level is compared, and
    the tests do not say whether the side passes.
    **Answered (2026-12-29): it fails,** because nothing has shown those levels to be right.

## Open decisions

For the owner, mostly in Phase 1.

1. **Self-trade handling.** Binance offers `NONE`, `EXPIRE_MAKER`, `EXPIRE_TAKER`,
   `EXPIRE_BOTH`, `DECREMENT` and `TRANSFER`. Which does the sandbox implement, and is it
   configurable?
2. **Where validation lives.** Tick size, step size, min notional, zero quantity, duplicate
   ids: in the book, or in a layer in front of it? This decides what `RejectReason` holds.
3. **Trade ids and timestamps.** The API needs both. The book could number trades itself, or
   the sequencer could number them as it stamps events.
4. **Balances and the state hash.** Rule 6 says the hash covers the book and balances. Is
   that one function over a combined engine object, or two hashes combined above the book?
5. **Query order.** `GET /api/v3/order` must answer for filled and canceled orders, which
   the book has already forgotten. Where is order history kept?
6. **Server time in replay.** If `/api/v3/time` reports virtual time, a bot's signed
   requests, stamped with its own wall clock, will fail the `recvWindow` check unless the
   bot syncs its clock offset from `/time`. Many do; some do not. Decide before Phase 4.
7. **Depth update ids.** Phase 3 needs a `lastUpdateId` that lines up between the depth
   snapshot and the diff stream. The book does not track one yet. Until then
   `GET /api/v3/depth` reports a constant from the config.
