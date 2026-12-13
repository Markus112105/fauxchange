# Decisions

Choices made without the owner in the room. The Phase V brief said to ask or wait at several
points; the owner later said not to stop, to choose, and to write each choice down here with
a one-line reason. Every entry is the owner's to reverse.

Design defaults (how the code behaves) are in [DESIGN.md](DESIGN.md#decisions-made-in-phase-v).
Questions deliberately left open are in
[DESIGN.md](DESIGN.md#open-questions-for-the-feed). This file is the log of judgment calls.

## Phase V

### Where the brief said to ask, wait, or report first

| # | Decision | Reason |
|---|---|---|
| 1 | The default exchange is Binance.US (`https://api.binance.us`, `wss://stream.binance.us:9443`). | Checked from this machine on 2026-12-13: binance.com answered HTTP 451 on REST and WebSocket, binance.us answered normally. Both URLs are config values. |
| 2 | The main fixture is a real recording (119 s of BTCUSDT from Binance.US, made with `tools/capture`); five more are hand-written and marked `"synthetic": true`. | The exchange was reachable, so real data was available; a healthy feed does not produce gaps or stale snapshots on request, so those cases are written by hand. |
| 3 | The terminal UI uses FTXUI 7.0.3, fetched by CMake and pinned by SHA-256. | It is what the brief named, and no strong reason against it was found. |
| 4 | The feed clients use Boost.Beast with the system OpenSSL, not a new networking library. | Beast is already the server's HTTP library and OpenSSL was already installed, so nothing new had to be installed or trusted. |
| 5 | Nothing was installed on the machine in Phase V. FTXUI is downloaded into the build tree; OpenSSL (Homebrew) and Boost were already there. | No install was needed, so there was nothing to ask about. OpenSSL 3.0 or newer is now a documented build requirement. |
| 6 | The Linux build was checked in a throwaway `ubuntu:24.04` Docker container, started and removed by the agent. | It is the only way to try GCC here while CI has never run; the owner approved the same method in Phase 0. The containers and the image were removed afterwards and Docker was quit. |
| 7 | No GitHub repository was created and nothing was pushed. | The owner's standing rule. As a result CI has still never run. |

### Where Phase V met what Phase 0 created

The brief said to stop and ask on any conflict. These are the points of contact and what was
done at each. None changes how Phase 0 code behaves.

| # | Decision | Reason |
|---|---|---|
| 8 | PLAN.md's non-goal "No frontend beyond a CLI" now reads "No graphical or web frontend. The terminal viewer is the only UI." | The viewer is a full-screen terminal program; the old wording would have forbidden the phase. |
| 9 | PLAN.md's non-goal "The server never connects to the live exchange" still holds for the mock exchange server; the viewer, the capture tool and the later recorder are named as the programs that do connect. | The rule was written about the mock server and is still true of it. |
| 10 | OpenSSL became a build dependency now, not in Phase 2 as DESIGN.md had planned. | The feed needs TLS. |
| 11 | Architecture rule 7 (API facts are checked against official docs) now also names the docs of the exchange the feed reads. | The feed's facts come from docs.binance.us, not from the binance.com Spot docs the rule named. |
| 12 | The must-pass test command changed from `ctest -LE engine` to `ctest -LE "engine\|feedspec"`. | The new specification tests fail on purpose, like the engine's, and need their own label. |
| 13 | README.md was rewritten to lead with the viewer; the mock exchange moved down as planned work. | The brief asked for it. Phase 0 facts (ping, time, client libraries) were kept. |

### Reading the brief

| # | Decision | Reason |
|---|---|---|
| 14 | Where the brief and the exchange's documented procedure differ, the tests follow the documentation: a diff that overlaps the book's update ID and runs past it is applied, not treated as a gap. | The brief also says to check behavior against the official docs and to handle such diffs "as documented". One test changes if the stricter rule is wanted. |
| 15 | Two cases the documentation words inconsistently are not pinned by any test: a diff whose `u` equals the book's update ID, and a snapshot whose `lastUpdateId` is one less than the first buffered `U`. | Picking one reading would be deciding the owner's logic for them. |
| 16 | The alignment of a reference snapshot with the local book is not decided. `align()` exists as the place for it and only "equal IDs: compare now" is specified. | The brief says to leave it open. |
| 17 | The sync state machine lives in `src/feed/verifier`; `BookSync` reports outcomes and knows nothing of the four states. | The brief lists the state machine under the verifier, and each piece can then be tested without the other. |
| 18 | The ghost-level rule, the reconcile window, "equal bid and ask is crossed", and "any frame counts against a stall" were given concrete defaults in the tests. | The brief asks for documented rules and tests cannot specify a rule that is not stated. All are listed in DESIGN.md as the owner's to change. |
| 19 | `FeedDriver` and `LiveFeed` were written by the agent. They call book sync and the verifier in order and hold no book logic of their own. The driver's tests are in the failing set. | Something must connect the clients to the owner's code for the viewer to run live. The tests fail until that code exists, which is the honest state. `LiveFeed` (threads and sockets) has no automated test. |
| 20 | The DEMO placeholder lives in `src/viewer/demo`, scripts its own sync states, and never shows a match rate. | The brief requires it outside `src/feed/book_sync` and obviously temporary; a match rate from a book that checks nothing would be a made-up number. |

### Small additions beyond the letter of the brief

| # | Decision | Reason |
|---|---|---|
| 21 | Ctrl-C quits the viewer cleanly, like `q`. `=` and `_` work as `+` and `-`. | Without the first, Ctrl-C left the terminal in the alternate screen; the second saves a Shift key on most keyboards. |
| 22 | The ladder shows as many levels as fit the terminal and says so in the footer when that is fewer than asked for. Size bars shrink before numbers do. | The default of 15 levels a side does not fit an 80x24 terminal. |
| 23 | `WsClient::reconnect(reason)` was added. | A stalled stream has to be replaced, and the client had no way to be told. |
| 24 | A smoke test (`[smoke]`) renders one DEMO frame from the recorded fixture file. | It covers the path `viewer --demo` takes without needing a terminal. |

### Things the owner should know about

| # | Decision | Reason |
|---|---|---|
| 25 | The clients send `User-Agent: fauxchange-feed` (the capture tool: `fauxchange-capture`). The recording session therefore sent the project's name to Binance.US. | Naming the client honestly is the convention for API clients. It is a default in `WsClientConfig` and `RestClientConfig` and easy to change. |
| 26 | Two minutes of real public market data from Binance.US are committed as a test fixture (238 KB). | The specification needs one real session. The exchange's terms on redistributing market data should be checked before the repository is made public. |
| 27 | The specification tests were checked against a throwaway reference implementation kept outside the repository, then deleted. It was never committed, and no owner-written method body was filled in. | A test suite that cannot be satisfied is worse than none; this showed all 92 tests can pass, and a mutation run showed they catch wrong implementations. |
| 28 | The work was not redone with subagents. Review of the finished diff against the brief was given to fresh subagents that had not written the code. | The instruction to use subagents arrived after the pieces were built and verified; rebuilding them would have risked regressions for no gain. |
