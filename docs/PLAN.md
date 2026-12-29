# Roadmap

This is the project plan. Each phase lists its work items and a "done when" line that says
how to tell the phase is finished. Tick a box only after the thing has been built and
checked, and record anything that turned out differently under the phase's **Findings**.

Design rules are in [DESIGN.md](DESIGN.md). API coverage is in
[COMPATIBILITY.md](COMPATIBILITY.md). Judgment calls made along the way are in
[DECISIONS.md](DECISIONS.md).

**Order of work.** The terminal order-book viewer and the verified feed under it come
first (Phase V). The mock exchange phases (1 to 6) follow.

**Who writes what.** Four pieces of logic are reserved for the project owner: the matching
logic in `src/engine` (Phase 1), the fill logic in `src/replay` (Phase 4), and, in Phase V,
the book sync in `src/feed/book_sync` and the verifier in `src/feed/verifier`. Coding agents
write there only when the owner asks. The two Phase V pieces were written that way on
2026-12-29, as was a small part of the engine the day before (see Phase 1). Everything else
is open to contributors and coding agents.

## Non-goals

- No real funds, wallets, custody, blockchain, or KYC.
- No graphical or web frontend. The terminal viewer is the only UI.
- Spot only. No margin, futures, or `/sapi` endpoints.
- The mock exchange server never connects to a live exchange at runtime. The viewer, the
  capture tool, and later the recorder do, on purpose: they read public market data and
  send no orders and no credentials.
- No way around a regional block. If an exchange does not serve a location, the answer is a
  different exchange in the config, not a different route to the same one.
- Not affiliated with Binance or any other exchange. The project describes itself as
  "Binance-compatible" and never uses an exchange's name or logo in its own name or
  branding.

---

## Phase 0 — Setup

Repo, build, CI, docs, engine interface, failing engine tests, ping/time endpoints.

- [x] Repository skeleton: MIT license, `.gitignore`, `.clang-format`, `.editorconfig`
- [x] CMake build with targets `fauxchange`, `unit_tests`, `bench`; warnings on; sanitizer
      option (`FAUXCHANGE_SANITIZE`)
- [x] `src/common`: fixed-point `Price` and `Quantity` with decimal-string conversion;
      `Clock` interface with `SystemClock` and `VirtualClock`; config loader
- [x] `src/engine`: `Order`, `Trade`, `Side`, `OrderType`, `TimeInForce`, event types, and
      the `OrderBook` interface. Method bodies throw `NotImplemented`. Since 2026-12-28 two
      do not: `depth()` is written, and `add()` is written for limit orders that rest
      without trading (see Phase 1).
- [x] `tests/unit/engine`: the engine specification as Catch2 tests. They compile and fail
      with a TODO message. Since 2026-12-28 one test case passes (see Phase 1).
- [x] HTTP server with `GET /api/v3/ping` and `GET /api/v3/time`, unit tests for each, and
      compat tests using ccxt and python-binance
- [x] `bench/` harness skeleton that reports the engine as unimplemented
- [x] `docs/`: this file, DESIGN.md, FILL_MODEL.md, COMPATIBILITY.md
- [x] README skeleton and `CLAUDE.md`
- [x] Example config in `config/`
- [x] GitHub Actions workflow for Linux and macOS
- [x] CI has run and is green on both platforms. It first ran on 2026-12-28, when the
      repository was pushed: both macOS jobs passed and both Linux jobs (Ubuntu 26.04, GCC
      15.2) stopped in the build. The Release job stopped on two `-Wmaybe-uninitialized`
      reports under `-Werror`; the sanitizer job started every compile at once and the
      runner shut down. Commit `744f426` gets the build past both (`CMakeLists.txt`,
      `.github/workflows/ci.yml`): the build step runs one compile per core, and the two
      reports are still printed but no longer stop the build, an exception since narrowed
      to the one file they come from. The run on that commit, the same day, is green on all
      four jobs. The feed and engine specifications are still allowed to fail in it.
      Before that, the steps passed when run by hand on macOS (Apple clang 21, Boost 1.92)
      and in an Ubuntu 24.04 container (GCC 13.3, Boost 1.83).

**Done when:** CI is green for the build, ping/time tests pass, engine tests compile and
fail with clear TODO messages.

**Findings**

- Docs baseline for every API fact checked in this phase: `binance/binance-spot-api-docs`
  at commit `bbc11e7` (2026-12-11).
- The Spot Testnet answers HTTP 451 ("restricted location") from the development machine.
  This affects the comparison against the Spot Testnet planned for Phase 2; see there. That
  comparison is separate work from `tests/conformance`, which is the place of the offline,
  automated black-box tests written from a ticket and its spec (those of ticket 0001-depth
  among them). The comparison is run by hand, it is not written yet, and it gets a
  subdirectory of its own when it is written.

---

## Phase V — Viewer and verified feed

A terminal order-book viewer that follows a real exchange's public feed, keeps a local book,
verifies it against the exchange, and shows on screen whether the book can be trusted.

Built and tested (none of it is in the reserved directories, apart from the interfaces and
the specification of book sync and the verifier):

- [x] Reachability check from the development machine, and a default exchange chosen from
      it. See Findings.
- [x] `src/feed`: config with the REST and WebSocket base URLs as values; stream names and
      request targets; a parser for depth diffs, trades and depth snapshots into fixed-point
      types; a message queue; message-rate and backoff helpers.
- [x] `src/feed/ws_client`: TLS WebSocket client (Boost.Beast and OpenSSL) with certificate
      and host verification, reconnect with exponential backoff, ping/pong, and a reconnect
      counter.
- [x] `src/feed/rest_client`: HTTPS GET for depth snapshots, with a deadline, a body size
      limit, and `Retry-After` passed through.
- [x] Fixture file format (`src/feed/fixture.hpp`) and `tools/capture`, which records raw
      diffs, trades and snapshots from the configured exchange.
- [x] `tests/fixtures`: one recorded session (119 s of BTCUSDT from binance.us, with eleven
      reference snapshots) and seven hand-written scenarios.
- [x] `src/feed/book_sync` and `src/feed/verifier`: interfaces, placeholder bodies that
      throw `NotImplemented`, and their specification as tests that fail with a TODO message.
      (The bodies have since been written; see below.)
- [x] `src/viewer`: depth ladder (asks above, bids below, size bars, running totals), spread
      and mid price, trade tape colored by aggressor side, status bar (sync state, match
      rate, messages per second, last reconcile, reconnect count), keys `q`, `+`/`-`, `s`,
      `r`. A book that is not SYNCED is dimmed and marked STALE. Fixed frame rate. The size
      bars need a terminal wider than 80 columns and reach full width at 96.
- [x] DEMO mode: `viewer --demo <fixture>` replays a fixture through a placeholder book in
      `src/viewer/demo`, labeled DEMO on every frame.

Checked by running them, with no automated test: the viewer's frame loop and key handling
(`run_app`), the DEMO replay thread, the command line of `viewer`, and `tools/capture`.

Written by coding agents on 2026-12-29, at the owner's request (the first two were the
owner's to write; see [DECISIONS.md](DECISIONS.md#finishing-live-mode)):

- [x] `BookSync` (`tests/unit/feed/test_book_sync.cpp`).
- [x] The verifier: `SyncStateMachine`, the invariant checks, `reconcile` with `align` and
      `match_percent`, `VerifierHistory`.
- [x] `FeedDriver`: the glue that calls book sync and the verifier, on one thread. It was
      written earlier and could not run until those two existed. Its 43 tests pass. It has
      since gained a memory of recent book states, for the alignment of references; a limit on
      how long a book may go unchecked; and a growing wait between resyncs.
- [x] `LiveFeed` and the viewer's live mode: the queue, the threads and the sockets around
      the driver. First run on 2026-12-29 against binance.us. `LiveFeed` still has no
      automated test; it is checked by running it.
- [x] Make the feed specification a required CI step: `continue-on-error` is gone from the
      "Feed specification" step in `.github/workflows/ci.yml`.

To do:

- [ ] Decide the [open questions for the feed](DESIGN.md#open-questions-for-the-feed). The
      alignment of reference snapshots and several smaller ones were answered on 2026-12-29
      by the coding agents, for the owner to confirm or change; the rest are open.
- [ ] Retire the placeholder: run DEMO mode through `BookSync`, or remove DEMO mode. Either
      way `src/viewer/demo/placeholder_book.*` goes.
- [ ] The one-hour live run and the forced-disconnect check below, with the measured match
      rate written into the README. No match-rate number appears anywhere until then.
- [ ] CI has run and is green. It ran green on 2026-12-28 (Phase 0), with the feed
      specification still allowed to fail. It has not run yet with that step required.

**Done when:** Viewer runs against a live exchange for 1 hour, shows a measured match rate,
and recovers from a forced disconnect without showing stale data as live.

Not finished as of 2026-12-29: neither the one-hour run nor the forced-disconnect check has
been done, and no match rate has been measured.

**Starting point.** The order suggested before the code was written. All six steps are done;
the list is kept for a rewrite. Each step turns a group of tests green without needing the
next.

1. `BookSync`, with `./build/bin/unit_tests "[book_sync]"`. The order within it is in
   `src/feed/book_sync/README.md`: accessors and buffering, then `on_snapshot`, then stale
   diffs and too-old snapshots, then gaps, then `reset` and `erase_level`, and last the
   recorded session.
2. `SyncStateMachine` (`test_sync_state_machine.cpp`): a transition table.
3. The invariants (`test_invariants.cpp`): two short functions.
4. `reconcile`, `match_percent` and `align` (`test_reconcile.cpp`): the substantial one, and
   where the alignment question gets its answer.
5. `VerifierHistory` (`test_verifier_history.cpp`): bookkeeping over reconcile reports.
6. `./build/bin/unit_tests "[feed_driver]"`, which should pass without further work, and
   then `./build/bin/viewer --config config/viewer.example.jsonc`.

**Findings**

- Reachability, checked on 2026-12-13 from the development machine (United States):
  `https://api.binance.com` answers HTTP 451 on `/api/v3/ping` and `/api/v3/depth`, and
  `wss://stream.binance.com` answers 451 to the WebSocket handshake on ports 9443 and 443.
  `https://api.binance.us` answers 200, and `wss://stream.binance.us:9443` connects and
  delivers depth diffs and trades. The default config points at binance.us.
- Other hosts were probed that day as well. They are listed once, for the owner, in
  [DECISIONS.md](DECISIONS.md), entry 1. Nothing reads them.
- Linux: the Release build (GCC 13.3, Boost 1.83, OpenSSL 3.0.13, in a throwaway
  `ubuntu:24.04` container) had no warnings and all 161 must-pass tests passed at commit
  `002c1d2`, which has every change made under `src`. The feed and engine specifications
  failed there as they do on macOS. One commit to code came after it, `c22e018`: it adds
  assertions to two tests and was built and run on macOS only (Release, and with ASan and
  UBSan).
- One macOS run of the must-pass tests reported one failure out of 161. The machine had
  gone to sleep for about nine minutes in the middle of that run, and the name of the test
  was not captured. The same code passed all 161 in the runs before and after it. Which
  test it was is not known; the tests that wait on real time (the feed clients' loopback
  tests) are the likely ones.
- Docs baseline for the feed: `https://docs.binance.us`, retrieved 2026-12-13 (latest
  change-log entry 2026-12-08). The GitHub copy of those docs was last updated in 2024 and
  was not used.
- The `limit=5000` depth snapshot at the start of the recorded fixture (BTCUSDT on
  binance.us) holds 501 bids and 1403 asks, well under the limit on both sides: on that day
  the whole book fit in one snapshot.
- In the recorded fixture each of the eleven reference snapshots has a `lastUpdateId` equal
  to the final update ID of the last diff recorded before it. This can be read from the
  file. It is one quiet two-minute sample.
- The recorded-session tests expect a correctly synced book to equal those snapshots. That
  expectation came from throwaway code (see [DECISIONS.md](DECISIONS.md), entry 27), not
  from anything in this repository. It is the owner's implementation that will confirm it
  or show the tests wrong.
- OpenSSL is now a build dependency (3.0 or newer). FTXUI 7.0.3 is fetched and pinned like
  the other libraries.

**Findings (2026-12-29, finishing live mode)**

- With `BookSync` and the verifier written, the whole feed specification passes: 120 of 120
  tests, the 43 driver tests included. That covers the recorded-session tests, whose
  expectation had until then rested on throwaway code.
- The viewer ran live for the first time, against binance.us. It synced and quit cleanly.
- Every reference snapshot arrived 1 to 3 diffs behind the book, unlike in the recorded
  fixture. The first version of the driver compared a reference only with the book as it
  stood, so it could not have compared any of them.
- In a 50-second capture (383 diffs, 10 snapshots) all ten `lastUpdateId`s were exactly the
  final update ID of a diff. So `FeedDriver` was changed to remember recent book states and
  compare a reference with the state at its update ID. The driver was also changed to wait
  before asking again when a fresh snapshot breaks an invariant.
- These were short runs. They say nothing about an hour of operation or about recovery from
  a lost connection to the real exchange.

**Not in this phase.** Later items. None of them is built, stubbed, or scaffolded.

- An order-book heatmap panel in the viewer.
- A second and a third exchange (Coinbase, Kraken), using their checksums where the exchange
  provides one.
- Append-only recording of the feed. This becomes the Phase 4 recorder.
- Pointing the viewer at our own mock exchange.
- Any further work on the mock exchange phases below.

---

## Phase 1 — Matching engine (owner implements)

- [ ] Order types: LIMIT, MARKET. Time in force: GTC, IOC, FOK.
- [ ] Operations: add, cancel, query order, best bid/ask, depth snapshot.
- [ ] Price-time priority; partial fills; self-trade handling (document the choice).
- [ ] Balances: fake per-account balances with locking of funds for open orders, released
      on cancel, settled on fill.
- [ ] Symbol filters: tick size, step size, min notional.
- [ ] Event output: order accepted/rejected, trade, order canceled.
- [ ] Benchmarks: orders/sec and p50/p99 latency per operation, reported as the median of
      at least 5 runs, with hardware and build flags recorded.
- [ ] Make the engine tests a required CI step: remove `continue-on-error` from the "Engine
      specification" step in `.github/workflows/ci.yml`.

**Done when:** all engine unit tests pass, the determinism test passes, and the benchmark
table is in the README.

**Starting point.** The interface, the contract, and the tests exist; see
`src/engine/order_book.hpp` and `tests/unit/engine/`. Suggested order of implementation:

1. `test_resting_orders.cpp` — orders that do not cross, best bid/ask, depth. No matching.
2. `test_matching.cpp` — trade price, time priority, price priority, partial fills.
3. `test_market_orders.cpp` — walking levels, running out of liquidity.
4. `test_time_in_force.cpp` — IOC, then FOK.
5. `test_cancel.cpp` — resting, partially filled, unknown.
6. `test_determinism.cpp` — `state_hash()` and replaying command streams.

Run one file's worth at a time with a tag, for example `./build/bin/unit_tests "[book]"`.
The tags are `[book]`, `[matching]`, `[market]`, `[tif]`, `[cancel]`, `[determinism]`.

**Already written, and not by the owner (2026-12-28).** The owner asked for
`OrderBook::add()` and `OrderBook::depth()`, which `GET /api/v3/depth` needs, and a coding
agent wrote them. The request was read narrowly. `add()` handles one kind of order: a GTC
limit order that does not cross, with a positive price, a positive quantity and an id the
book has not accepted before. `depth()` is complete. The data members they use are
provisional. Everything else still waits for the owner and throws `NotImplemented`: every
other call of `add()` (market orders, IOC and FOK, a crossing limit order, and the
validation of price, quantity and id), and `cancel()`, `best_bid()`, `best_ask()` and
`state_hash()`. Nothing matches orders yet, and no box above is ticked by this. Of the
engine specification, one test case passes
("depth lists levels best first and stops at the requested count"); the others fail on
`NotImplemented`. In one of those, a cancel test, a later comparison fails as well, because
the cancel before it did not happen. The owner may rewrite all of it; the status comment in
`src/engine/order_book.hpp` says what is there.

**Not covered by the Phase 0 tests** (decide, then add tests): self-trade handling, order
validation and the `RejectReason` values, symbol filters, balances, query order, and whether
balances are part of `OrderBook::state_hash()` or hashed by a separate component. The open
design decisions are listed in [DESIGN.md](DESIGN.md#open-decisions).

---

## Phase 2 — REST API

- [ ] Public: `GET /api/v3/ping`, `/api/v3/time`, `/api/v3/exchangeInfo`, `/api/v3/depth`,
      `/api/v3/trades`, `/api/v3/ticker/bookTicker`. (ping and time are done.)
- [ ] Signed: `POST /api/v3/order`, `DELETE /api/v3/order`, `GET /api/v3/order`,
      `GET /api/v3/openOrders`, `GET /api/v3/account`.
- [ ] Auth: `X-MBX-APIKEY` header; HMAC-SHA256 signature over the query string and body
      using the account's secret; `timestamp` and `recvWindow` checks. API keys and secrets
      for fake accounts come from the config file.
- [ ] Errors: Binance-style JSON body `{"code": <negative int>, "msg": "..."}` with matching
      HTTP status codes. Keep the table in COMPATIBILITY.md.
- [ ] Rate-limit headers present (real limiting arrives with Phase 5).
- [ ] The comparison against the Spot Testnet: scripts that send the same request to the
      Spot Testnet and to fauxchange and diff the response shapes. This is separate work from
      what `tests/conformance` holds, which is the offline, automated black-box tests written
      from a ticket and its spec (those of ticket 0001-depth, for `GET /api/v3/depth`, are
      among them). The comparison is run by hand and is not written yet. It gets a
      subdirectory of its own when it is written.

**Exception to the order of work (owner, 2026-12-27).** `GET /api/v3/depth` was taken
ahead of its place in Phase 2 as a one-off exception, decided by the owner on 2026-12-27.
Why: the owner chose this goal as the first ticket to run through the ticket workflow.
The owner's request for this work asks to "run one ticket through it" and names this goal
under "FIRST TICKET". The order of work is otherwise unchanged, and no other item of
Phases 1 to 6 is opened by it. The endpoint depends on `OrderBook::add()` for orders that
do not cross and on `OrderBook::depth()`, which the owner writes.

**What happened after that note (added by a coding agent on 2026-12-28; not part of the
note).** The note above records the owner's decision of 2026-12-27 and stands as it was
written. On 2026-12-28 the owner asked for the two methods it names, and a coding agent
wrote that part of the engine and no other. So "which the owner writes" says what was
decided on 2026-12-27, not who wrote the two methods. This is recorded in Phase 1 of this
plan ("Already written, and not by the owner"), in `tickets/0001-depth/log.md`, note 15, and
in [DECISIONS.md](DECISIONS.md), entry 66.

**Done when:** unmodified ccxt and python-binance scripts can place, query, and cancel an
order against localhost, and the diffs of the comparison against the Spot Testnet for these
endpoints are clean or have documented exceptions.

**Findings (from the Phase 0 docs check; act on them here)**

- Signing changed on 2026-01-15: the payload must be percent-encoded *before* the signature
  is computed, and requests that do not follow that order get `-1022 INVALID_SIGNATURE`.
  Implement signature checking from the current "Request Security" section, not from older
  examples.
- HMAC signatures are not case-sensitive. `recvWindow` defaults to 5000 ms, has a maximum
  of 60000 ms, and accepts up to three decimals. `timestamp` may be in milliseconds or
  microseconds.
- `GET /api/v3/depth`: default limit 100, maximum 7500 (raised on 2026-11-24).
- Real responses to ping and time carry `x-mbx-used-weight` and `x-mbx-used-weight-1m`
  headers. fauxchange does not send them yet.
- OpenSSL is linked by the feed clients since Phase V; the server does not use it yet.
  OpenSSL 4 is what Homebrew installs today; use the `EVP_MAC` API, which exists in both
  OpenSSL 3 and 4.
- The Spot Testnet is unreachable from the development machine (HTTP 451), so the
  comparison against the Testnet for signed endpoints cannot be run from there. No way
  around the block is to be used; how that check gets done is open and is the owner's
  decision. The comparison is separate work from the offline, automated black-box tests,
  whose place is `tests/conformance` (those of ticket 0001-depth among them): it is run by
  hand, it is not written yet, and it gets a subdirectory of its own when it is written.

**Findings (ticket 0001-depth: `GET /api/v3/depth`)**

- The official docs were read again on 2026-12-27, at commit `0bdd70b` (2026-12-23) of
  `binance/binance-spot-api-docs`. Nothing this endpoint uses had changed since `bbc11e7`.
- Written: the depth handler, the config key `seeded_books`, and the seeding that fills one
  order book per configured symbol at start-up.
- It runs with a book since 2026-12-28, when `OrderBook::add()` (for limit orders that rest
  without trading) and `OrderBook::depth()` were written at the owner's request (see
  Phase 1). Until then a server whose config has `seeded_books` and at least one symbol did
  not start: it exited with status 1 before it listened, with the engine's `NotImplemented`
  message. Now it starts with its books filled. A server without the key starts, holds no
  book, and answers `-1112` for a configured symbol.
- Unit tests that waited: the test cases tagged `[depth][engine]`
  (`tests/unit/api/test_depth_seeded.cpp`). Until 2026-12-28 they failed on
  `NotImplemented` from `OrderBook::add`; they pass since. They are still in the CTest
  label `engine`, outside the must-pass set. The other unit tests of the ticket
  (`./build/bin/unit_tests "[depth]~[engine]"`) call no method of `OrderBook` and are in
  the must-pass set.
- Black-box tests that waited: those marked `waits_for_engine`, in `tests/conformance` and
  in `tests/compat`. Each needs a server started with `seeded_books`, which starts since
  2026-12-28.
- What the endpoint does where the official docs settle nothing is `UNVERIFIED`: the error
  for each kind of bad request and its HTTP status, among other things. The list is in
  [COMPATIBILITY.md](COMPATIBILITY.md#unverified), items 14 to 31.

---

## Phase 3 — WebSocket streams

- [ ] Market streams: `<symbol>@depth` (diffs with first/last update IDs), `<symbol>@trade`,
      `<symbol>@bookTicker`. Combined-stream endpoint too.
- [ ] Depth diffs must let a client follow Binance's documented "manage a local order book"
      procedure against us (the snapshot's `lastUpdateId` lines up with the diff update IDs).
- [ ] User data: execution reports and balance updates. Binance has been changing how user
      data streams are delivered (listenKey vs. WebSocket API subscription). Check the
      current docs and support what current client libraries actually use; record the
      decision in COMPATIBILITY.md.
- [ ] Ping/pong and connection lifetime behavior.

**Done when:** a client library maintains a correct local book from our streams for 10+
minutes and receives execution reports for its orders.

**Findings (from the Phase 0 docs check)**

- The listenKey mechanism is gone for Spot. `POST`, `PUT` and `DELETE
  /api/v3/userDataStream` and the WebSocket API methods `userDataStream.start`, `.ping` and
  `.stop` stopped working on 2026-02-20.
- User data is now delivered only over the WebSocket API (`/ws-api/v3`), so this phase
  needs a small WebSocket API endpoint in addition to the stream server. Two subscribe
  methods exist: `userDataStream.subscribe` needs a session authenticated with an Ed25519
  key (`session.logon`); `userDataStream.subscribe.signature` works in any session with a
  signed request, including HMAC keys. fauxchange accounts use HMAC secrets, and both
  ccxt 4.5.97 and python-binance 1.0.38 contain `userDataStream.subscribe.signature`, so
  that is the likely target. Confirm against the libraries when this phase starts.
- Events on that connection are wrapped: `{"subscriptionId": 0, "event": {...}}`.
- Stream server behavior to match: raw streams at `/ws/<streamName>`, combined streams at
  `/stream?streams=<a>/<b>`, combined events wrapped as `{"stream": ..., "data": ...}`,
  lower-case symbols, a server ping every 20 seconds with disconnect after a minute without
  a pong, 24-hour connection lifetime, 5 incoming messages per second, 1024 streams per
  connection.

---

## Phase 4 — Record and replay

- [ ] Recorder (separate binary): connects to real Binance public streams for chosen
      symbols, writes depth snapshot + depth diffs + trades to an append-only log with
      receive timestamps and sequence numbers. Validates update-ID continuity and flags gaps.
      Note from Phase V: **the recorder reuses `src/feed`** (the clients, the parser and the
      config) and does not get clients of its own.
- [ ] Log format: documented, versioned, compact binary with a human-readable dump tool.
- [ ] Replay: virtual clock drives the log at 1x, Nx, or as-fast-as-possible. Market streams
      are re-emitted to clients from the log.
- [ ] Fill model (owner implements, documented in FILL_MODEL.md): marketable user orders
      walk the replayed book; resting user orders fill when recorded trades cross their
      price. User orders do not alter recorded history. Document the limits honestly (no
      market impact, queue position is approximated).
- [ ] Data source check: confirm whether Binance's public data downloads include spot depth
      diffs. If not, the recorder is the only source and the README must say so. Ship one
      small sample log for the quickstart.

**Done when:** the same log + the same user orders produce the same final state hash on
every run, on both Linux and macOS.

**Findings (from the Phase 0 docs check)**

- Data source check, answered: the public downloads at `data.binance.vision` offer klines,
  trades and aggTrades for spot. They do not include depth diffs or order book snapshots.
  The recorder is the only source of replayable depth data. The README must say so when
  replay ships.
- The public streams may also be blocked from some locations, as the Testnet is. Check
  which exchange serves the place the recorder will run from before designing around one.

**Findings (from Phase V)**

- Answered for the development machine: `stream.binance.com` is blocked (HTTP 451) and
  `stream.binance.us` is reachable. The recorder takes its endpoints from the same config
  as the viewer.
- `tools/capture` and the fixture format in `src/feed/fixture.hpp` are a starting point for
  the recorder, not the recorder: fixtures are JSON Lines of raw messages, sized for tests
  of a few minutes, with no sequence numbers and no continuity check.

---

## Phase 5 — Fault injection

- [ ] Config-driven and controllable at runtime through a local admin endpoint (clearly
      separate from the Binance-compatible API).
- [ ] Faults: added latency (fixed or distribution) on REST and WS; dropped WS messages;
      forced disconnects; depth sequence gaps; HTTP 429 and 418 with `Retry-After`; delayed
      or duplicated execution reports; rejected orders.
- [ ] Seeded randomness so a failing scenario can be reproduced exactly.

**Done when:** a scenario file can reproducibly break a naive bot's reconnect or book-sync
logic, with an example in the docs.

---

## Phase 6 — Launch

- [ ] README: one-sentence pitch, demo GIF, 60-second quickstart, benchmark table,
      compatibility matrix (which endpoints/streams work, tested against which client
      library versions), honest limitations, roadmap.
- [ ] Docker image and a one-command run.
- [ ] Tagged v0.1.0 release, CONTRIBUTING.md, issue templates.

**Done when:** a stranger can go from clone to a bot trading against a replayed day in
under five minutes.
