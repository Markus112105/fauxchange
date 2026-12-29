# Decisions

The decision log: what was decided, and why, with the evidence where there is some. Other
files refer to entries by number. An entry describes the state on its date; where a later
entry changed something, it says so.

Design defaults (how the code behaves) are in [DESIGN.md](DESIGN.md#decisions-made-in-phase-v).
Questions deliberately left open are in
[DESIGN.md](DESIGN.md#open-questions-for-the-feed). This file holds the other choices.

## Phase V

### Exchange, libraries and environment

| # | Decision | Reason |
|---|---|---|
| 1 | The default exchange is Binance.US (`https://api.binance.us`, `wss://stream.binance.us:9443`). | Checked from the development machine on 2026-12-13: binance.com answered HTTP 451 on REST and WebSocket, binance.us answered normally. Both URLs are config values. The market-data-only hosts `data-api.binance.vision` and `data-stream.binance.vision` were probed too and answered; they were not chosen, because they carry the data of the exchange that declined this location and whether that is within its terms is not settled. |
| 2 | The main fixture is a real recording (119 s of BTCUSDT from Binance.US, made with `tools/capture`); seven more are synthetic and marked `"synthetic": true` (five at first, two added after the review; see 32). | The exchange was reachable, so real data was available; a healthy feed does not produce gaps or stale snapshots on request, so those cases are synthetic. |
| 3 | The terminal UI uses FTXUI 7.0.3, fetched by CMake and pinned by SHA-256. | It was the planned library, and no strong reason against it was found. |
| 4 | The feed clients use Boost.Beast with the system OpenSSL, not a new networking library. | Beast is already the server's HTTP library and OpenSSL was already installed, so nothing new had to be installed or trusted. |
| 5 | Nothing was installed on the machine in Phase V. FTXUI is downloaded into the build tree; OpenSSL (Homebrew) and Boost were already there. | No install was needed. OpenSSL 3.0 or newer is now a documented build requirement. |
| 6 | The Linux build was checked in a throwaway `ubuntu:24.04` Docker container. | It was the only way to try GCC while CI had not run. Result: no warnings and the must-pass tests passed with GCC 13.3; see PLAN.md, Phase V findings, for which commit. The containers and the image were removed afterwards. |
| 7 | No GitHub repository existed during Phase V. | CI had therefore not run by the end of that work. It first ran on 2026-12-28 (entry 64). |

### Where Phase V met what Phase 0 created

The points of contact, and what was done at each. None changes how Phase 0 code behaves.

| # | Decision | Reason |
|---|---|---|
| 8 | PLAN.md's non-goal "No frontend beyond a CLI" now reads "No graphical or web frontend. The terminal viewer is the only UI." | The viewer is a full-screen terminal program; the old wording would have forbidden the phase. |
| 9 | PLAN.md's non-goal "The server never connects to the live exchange" still holds for the mock exchange server; the viewer, the capture tool and the later recorder are named as the programs that do connect. | The rule was written about the mock server and is still true of it. |
| 10 | OpenSSL became a build dependency now, not in Phase 2 as DESIGN.md had planned. | The feed needs TLS. |
| 11 | Architecture rule 7 (API facts are checked against official docs) now also names the docs of the exchange the feed reads. | The feed's facts come from docs.binance.us, not from the binance.com Spot docs the rule named. |
| 12 | The must-pass test command changed from `ctest -LE engine` to `ctest -LE "engine\|feedspec"`. | The new specification tests failed on purpose until the code existed, like the engine's, and need their own label. Entry 79 changed the command back. |
| 13 | README.md was rewritten to lead with the viewer; the mock exchange moved down as planned work. | The viewer comes first in the order of work. Phase 0 facts (ping, time, client libraries) were kept. |

### What the feed specification says

| # | Decision | Reason |
|---|---|---|
| 14 | Where the common strict rule (each diff's first update ID must follow the previous diff's last) and the exchange's documented procedure differ, the tests follow the documentation: a diff that overlaps the book's update ID and runs past it is applied, not treated as a gap. | Behavior is checked against the official docs (architecture rule 7). The exchange's two published texts disagree: the site has the looser rule, the older copy of the docs on its GitHub has the strict one. Two tests change if the strict rule is wanted; they are named in DESIGN.md, open question 4. |
| 15 | Two cases the documentation words inconsistently are not pinned by any test: a diff whose `u` equals the book's update ID, and a snapshot whose `lastUpdateId` is one less than the first buffered `U`. | The documentation supports either reading. The implementation's answers are entries 72 and 73. |
| 16 | The alignment of a reference snapshot with the local book was left open in the specification. `align()` exists as the place for it and only "equal IDs: compare now" is specified. | The options are listed in DESIGN.md, open question 1. Entry 74 has the answer since. |
| 17 | The sync state machine lives in `src/feed/verifier`; `BookSync` reports outcomes and knows nothing of the four states. | Each piece can then be tested without the other. |
| 18 | The ghost-level rule, the reconcile window, and "equal bid and ask is crossed" were given concrete defaults in the tests. (A fourth default, "any frame counts against a stall", was replaced after the review; see 29.) | Tests cannot specify a rule that is not stated. All are listed in DESIGN.md as defaults that can be changed together with their tests. |
| 19 | `FeedDriver` and `LiveFeed` connect the clients to book sync and the verifier. They apply no diff and compare no level themselves, but the driver does hold policy that sits next to the verifier: when ghost levels are erased, what counts as one desync, what happens to a reference that never lines up, and what counts as a message for the stall check. DESIGN.md, open question 10, lists these. | Something must connect the two for the viewer to run live. Any of the policy could move into the verifier by widening its interface. Neither class could run before `BookSync` and the verifier existed. Both have since: the driver's tests pass, and `LiveFeed` ran against Binance.US on 2026-12-29. `LiveFeed` (threads and sockets) still has no automated test. |
| 20 | The DEMO placeholder lives in `src/viewer/demo`, scripts its own sync states, and never shows a match rate. | It is temporary and must not be mistaken for book sync; a match rate from a book that checks nothing would be a made-up number. |

### Small additions

| # | Decision | Reason |
|---|---|---|
| 21 | Ctrl-C quits the viewer cleanly, like `q`. `=` and `_` work as `+` and `-`. | Without the first, Ctrl-C left the terminal in the alternate screen; the second saves a Shift key on most keyboards. |
| 22 | The ladder shows as many levels as fit the terminal and says so in the footer when that is fewer than asked for. Size bars shrink before numbers do. | The default of 15 levels a side does not fit an 80x24 terminal. |
| 23 | `WsClient::reconnect(reason)` was added. | A stalled stream has to be replaced, and the client had no way to be told. |
| 24 | A smoke test (`[smoke]`) renders one DEMO frame from the recorded fixture file. | It covers the path `viewer --demo` takes without needing a terminal. |

### Points to know about

| # | Decision | Reason |
|---|---|---|
| 25 | The clients send `User-Agent: fauxchange-feed` (the capture tool: `fauxchange-capture`). The recording session therefore sent the project's name to Binance.US. | Naming the client honestly is the convention for API clients. It is a default in `WsClientConfig` and `RestClientConfig` and easy to change. |
| 26 | Two minutes of real public market data from Binance.US are committed as a test fixture (238 KB). | The specification needs one real session. The exchange's terms on redistributing market data should be checked before the repository is made public; see entries 69 and 70. |
| 27 | The first 92 specification tests were checked against a throwaway reference implementation of book sync and the verifier, written in C++ outside the repository and deleted afterwards, and the recorded fixture against a short Python script, also deleted. Neither was ever in the repository. | A test suite that cannot be satisfied is worse than none, and this showed those 92 could pass. The check was weaker than first claimed: review found wrong implementations those tests did not catch (see 31 and 32). Nothing of the kind was written for the tests added after the review; those were checked by hand. |
| 28 | The Phase V code was reviewed after it was built and was not rebuilt. | Rebuilding verified code would have risked regressions for no gain. |

### Changes made after review

Decisions made while fixing what a review of the Phase V diff found.

| # | Decision | Reason |
|---|---|---|
| 29 | The stall check counts depth diffs and trades only. Pings no longer reach the driver. | Counting pings meant a connection that stayed up and stopped sending data was shown as SYNCED for as long as it lasted. The cost is a needless reconnect and resync on a symbol with no change and no trade for 30 s; `invariants.stall_seconds` is the setting for that. |
| 30 | The driver paces its own requests: a sync snapshot that fails is retried after 1 s, 2 s, 4 s and so on up to 60 s; a resync asked for with `r` is ignored within 10 s of the last; a symbol switch within 5 s of the last (1 s at first; see 44). | A fixed one-second retry of a `limit=5000` snapshot (weight 250) would spend 15000 of the 6000 request weight a minute allows, and a held-down key sent one request per key repeat. The numbers are constants in `feed_driver.hpp` and `live_feed.cpp`. |
| 31 | A hole among the buffered diffs is now specified: the snapshot is answered with the existing `SnapshotOutcome::TooOld`. No new outcome was added. | No test required continuity among buffered diffs, so an implementation that skipped the check passed everything and reported a book with missing updates as synced. Reusing `TooOld` leaves the driver as it is; a separate outcome would also work. |
| 32 | Two synthetic fixtures were added (`buffered_gap`, `one_update_missing`), with tests for a single missing update, a book behind its reference, and the edge of the ghost range from both sides. | Every gap in the first fixtures skipped at least two IDs, so an off-by-one in the gap check would have passed. These tests were checked by hand against the documented procedure, not against an implementation. |
| 33 | The viewer draws a book as live only when the view is trusted, SYNCED and the feed is running; a stopped feed shows a STOPPED badge; a match rate from before the last resync is dimmed and marked; reconciles that could not be aligned are counted on the status line; DEMO mode shows no reconnect count and no desync record. `MatchRate` gained `of_current_book`. | Each was a way for the screen to say more than was known. |
| 34 | Three driver tests were changed: the one that pinned "any frame shows the stream is alive" was rewritten for 29; the rate-limit test now keeps the stream alive, because the stall check was ending its ticks early and it passed for the wrong reason; the recorded-session test now requires every answered reference to be compared and to match. | None of these could be run at the time; the changes were checked only by reading the driver against them, line by line. They run and pass since 2026-12-29. |
| 35 | Text from Phase 0 that said the conformance scripts "need another network location", and that named another host as an alternative for public endpoints, was reworded in PLAN.md, COMPATIBILITY.md and `tests/conformance/README.md`. | It could be read as a suggestion to get around a regional block, which the project rules out. How the signed-endpoint check gets done is an open question. |
| 36 | The statement that a synced book "equals all eleven reference snapshots" was taken out of PLAN.md. What the docs say about the recorded fixture (level counts, update IDs, the spacing of its diffs) can be read from the committed file. | That statement was a result measured with throwaway code, not with the code in this repository. |
| 37 | The Linux check was run again after these fixes, the same way as in 6, once more after the second review's, and once more after the third and fourth (see 55 for what came after that). | The fixes touched code that GCC had not seen. The result is in PLAN.md, Phase V findings. |

A second review, of those fixes, found one bug (44) and led to the other entries here.

| # | Decision | Reason |
|---|---|---|
| 44 | Pacing survives a symbol switch: the old driver hands its rate-limit pause and its grown retry wait to the new one, a rate-limit answer to a request made before the switch still counts, and a symbol switch is acted on at most once every 5 s. | The second review found that a switch replaced the driver and with it everything 30 had added, so a held-down `s` could send a full snapshot per second and a 429 could be forgotten. `LiveFeed` has no automated test; this was checked by reading. |
| 45 | The other hosts probed during the reachability check are named in entry 1 and nowhere else. A first version of these fixes had put them in PLAN.md and COMPATIBILITY.md too. | The probes should be on record, but naming those hosts throughout the docs comes close to documenting a way around a block. One mention, in this log, is the middle. Phase 0's record of where its ping and time facts were checked (COMPATIBILITY.md, "Verified behavior" and items 1 and 2 under "Unverified", and two comments in `src/api/rest/router.cpp`) is left as it was, as a record of what was done. |
| 46 | A stopped feed's last match rate, counters and clock are dimmed and labeled as old. | Same reason as 33: after the feed has stopped, nothing on the screen is current. |
| 47 | The stall check still counts trades as well as depth diffs. | The second review pointed out that diffs could stop while trades continue. Counting diffs alone would catch that, but trades are messages too, so the case was written up as part of open question 5. Entries 82 and 88 cover it since. |

A third review, of 44 to 47, found that 44 was incomplete and that two entries here said more
than the code did.

| # | Decision | Reason |
|---|---|---|
| 48 | All of a driver's pacing is handed on at a symbol switch: the rate-limit pause, a retry wait in progress, the length of the next wait, and the time of the last requested resync. | 44 handed on only the first and third. A retry wait in progress ended at the switch, and the 10 s spacing of `r` started again, so `s` and `r` pressed in turn could reach the whole request weight. One limit is left as it was: `r`, at most once every 10 s, starts a sync at once even during a retry wait. |
| 49 | While the snapshot a sync needs is being held back (the stream is connected, the book is not yet trusted) and there is no other notice to show, the view's notice says so ("waiting: the exchange asked for a pause in requests", "waiting before asking for a snapshot again"). | A pause inherited at a switch left the new symbol at INITIALIZING with no reason on screen. A notice already there (the cause of a desync, a failed request) is not replaced, and a reconcile request held back on a trusted book shows nothing. |
| 50 | On a stopped feed's screen ages count back from the last update ("4s earlier"); the clock and an absent match rate are dimmed like the rest; "before the feed stopped" became "at the end". | The view is frozen, so "ago" stopped being true as soon as the feed stopped, and the longer label pushed the status line past 80 columns. This corrects 46: the clock was labeled and not dimmed, and the reconnect count is dimmed and has no label of its own. |
| 51 | One test of the pacing hand-over is tagged `[pacing]`, outside the specification set, and passed before book sync existed. | `pacing()`, `inherit()` and `block_rest_until()` call nothing in book sync or the verifier, so this was the one part of the driver that could be executed while those were placeholders. The other 25 driver tests failed on the placeholders then. |
| 52 | The sentence in `tests/conformance/README.md` about which host the public-endpoint checks may use was removed, and 45's list of Phase 0 mentions was completed. | That sentence could be read as the one remaining pointer toward another host from a blocked location. PLAN.md's answer stands: a different exchange in the config. |

A fourth review, of 48 to 52, asked for the tightening below.

| # | Decision | Reason |
|---|---|---|
| 53 | Taking over pacing never loosens a limit: each of the four ends up the stricter of the two. The hand-over test in the specification now sends "disconnected" before "connected", as a real switch does. | `inherit()` overwrote two of the four, which was harmless on the one path that calls it and untrue of the test's own comment. The inherited wait survives a switch only because a new driver stays INITIALIZING when told the connection is lost; the test now covers that order of events. |
| 54 | A match rate from before the last resync keeps the label "before resync" after the feed stops; "at the end" is used only for a rate measured on the last book. Entries 49 and 51 and the stopped-feed text in DESIGN.md were narrowed to what the code does. | "At the end" on a rate from an earlier book would read as a statement about the last one, which was never compared. The trade tape is not dimmed on a stopped feed and the two docs said more than that. A later check of 53 and 54 found no bug. It noted that a stopped feed's "before resync" line is 82 columns, so at 80 the end of the age is cut (the rate and its label are not), which a test now pins, and that the hand-over test never gave `inherit()` a later resync time than the driver's own, which it now does. |
| 55 | The Linux check was not run again for the last commit to code, `c22e018`, which adds assertions to two tests. | By then the machine was on battery and going to sleep between commands, and a Docker run cut short by sleep is how a container or the app itself gets left running. PLAN.md says which commit GCC built and which it did not. |

### Further additions

Additions beyond what the phase's plan lists.

| # | Addition | Why it is there |
|---|---|---|
| 38 | The config key `exchange.ca_file`. | The tests need the clients to trust a loopback server's certificate. It also lets a user name a CA bundle. |
| 39 | READMEs in `src/feed/book_sync`, `src/feed/verifier` and `tests/fixtures`. | Each says what is in the directory; the first two also give an order of implementation. |
| 40 | CLAUDE.md gained architecture rules 8 to 13 and several conventions. | They restate the constraints of the feed and viewer: threading, no hard-coded host, no stale book shown as live, no way around a block. |
| 41 | PLAN.md gained a non-goal ("No way around a regional block") and a "Findings (from Phase V)" block under Phase 4. | The first states a constraint of the project. The second records what Phase V learned that the recorder will need. |
| 42 | Viewer: a count of unparsed messages, a "FEED STOPPED" line, "last desync ... (N in all)", and a key hint in the footer. | Each reports something the feed already knows; none is one of the excluded features. |
| 43 | `tools/capture` options `--snapshot-every` and `--snapshot-limit`; a `format` version in the fixture's meta line; `CATCH_CONFIG_ENABLE_OPTIONAL_STRINGMAKER` in the test build. | The first two were needed to record reference snapshots for the reconcile tests; the version lets the format change later; the last makes failed comparisons of optionals readable. |

## Ticket 0001-depth

`GET /api/v3/depth`. The decisions about its scope and its spec are in
`tickets/0001-depth/ticket.md`, section 7, and `tickets/0001-depth/design.md`, section 9.

| # | Decision | Reason |
|---|---|---|
| 56 | The behaviors of `GET /api/v3/depth` that the official docs do not settle are chosen in `tickets/0001-depth/design.md`, section 10 (U-1 to U-18). They are listed under "Unverified" in COMPATIBILITY.md, items 14 to 31, and marked `UNVERIFIED` at the code. | The docs give the response shape and the default and maximum `limit`. They do not say which error a bad request gets, with which HTTP status, or what a symbol without a book is answered, and the server has to answer something. No response was recorded to settle any of it. |
| 57 | Seven questions about the spec, raised while its tests were written, were settled from the spec's own words (`tickets/0001-depth/log.md`, note 7). | Each had its answer there, or changed no test. None left a test depending on a choice. |
| 58 | U-18 (a `limit` written with leading zeros) was added late to the spec's list of unverified behaviors. | The gap was found while the tests were written. The entry changes no behavior: it marks one the spec already had, as architecture rule 7 requires. |
| 59 | The unit tests and black-box tests that need `OrderBook::add()` and `OrderBook::depth()` were expected to fail until those two methods existed. | A seeded book cannot be built without them. Entry 66 changed this. |
| 60 | The stand-in server used to check the black-box tests (`tickets/0001-depth/log.md`, note 8) is not part of the repository. | It answers with the expected levels the tests compute from the spec and has no order book, so it says nothing about the server. |
| 61 | The ticket's code and its black-box tests were developed in two separate git worktrees. | The tests are black-box: they rest on the ticket and the spec, not on the implementation. |
| 62 | The worktrees are under `.worktrees/`, which is ignored through `.git/info/exclude` and not `.gitignore`. | A hidden, ignored folder stays out of `git status` and out of searches that follow git's ignore rules (`rg`); `grep -r` and `find` still reach it. `.git/info/exclude` changes no tracked file. Notes 6 and 11 of `tickets/0001-depth/log.md` name an older place, `../fauxchange-worktrees/`. |
| 63 | The git history was rewritten on 2026-12-28, before the repository was made public, to replace the commit email. The commit ids quoted in tracked files and in commit messages were renumbered inside the rewritten commits (`tickets/0001-depth/log.md`, note 13). | A rewrite gives every commit a new id. Left alone, the log, the reviews, `test-results.txt`, the spec (one id, in `design.md`), PLAN.md, this file and five commit messages would have named commits that no longer exist, and a later commit cannot correct a message. The old history had been pushed before the rewrite; note 14 of that log says how it was removed from GitHub. |
| 64 | CI ran for the first time when the repository was pushed (2026-12-28), and both Linux jobs stopped in the build. Since then, with GCC, `-Wmaybe-uninitialized` no longer stops a `FAUXCHANGE_WERROR` build (it is still printed), and the build step of CI runs one compile per core (`744f426`). | The two reports are in `tests/unit/feed/support/tls_test_server.cpp`: one inside Boost.Beast, one for the compiler's own temporary behind a structured binding of a `co_await` result. GCC 13.3, GCC 16.2 and Apple clang report neither. They were read as false reports and not proven to be, so the cost is that a true report of this kind from GCC no longer stops the build. The sanitizer job had started 125 compiles at once before its runner shut down; that it ran out of memory is the likely cause, not a measured one. The run on `744f426` is green on all four jobs. The option was later narrowed to the one file (entry 65). |
| 65 | The GCC option of entry 64 applies to `tests/unit/feed/support/tls_test_server.cpp` alone, not to every fauxchange target. Pull requests are merged locally and not with GitHub's merge button. | Applied everywhere, the option also covered the engine and the feed core, where a true report should stop the build, and both reports come from that one file. A merge made by GitHub is committed with an address GitHub takes from the account; a local merge carries the configured no-reply address. |
| 66 | On 2026-12-28 `OrderBook::add()` and `OrderBook::depth()` were implemented as far as ticket 0001-depth depends on them and no further (`tickets/0001-depth/design.md`, section 8). `add()` accepts a GTC limit order that does not cross and rests it; every other kind of order still throws `NotImplemented`; `cancel()`, `best_bid()`, `best_ask()` and `state_hash()` are not implemented yet. The data members are one ordered map per side from a price to the orders at it in arrival order, and a set of the ids accepted. CI gained two required steps: the 14 seeded depth unit tests, and the black-box tests. | The depth endpoint needs exactly this much. Matching, validation and the reject reasons are open Phase 1 decisions, as `src/engine/order_book.hpp` lists them, and the members are marked provisional there. Without the two CI steps nothing would notice if tests that pass now broke, and the black-box tests would never run on Linux, which AC-29 asks for. Entry 59 describes the state before this. |
| 67 | The summary of the first CI run with black-box tests is kept in the repository as `tickets/0001-depth/ci-results-pr2.txt`. The plan's note that depth was taken ahead of its place (AC-40) is in PLAN.md, Phase 2; since 2026-12-29 it states only the technical fact, no longer the wording fixed in section 7.5 of the ticket's `design.md`. | The CI summary is what the ticket log's statements about Linux rest on. |
| 68 | A commit that changes only the ticket's records was pushed with `[skip ci]`. | A CI run tests nothing in such a commit and costs runner minutes, the macOS jobs at a higher rate. |

## Preparing the repository to be public

| # | Decision | Reason |
|---|---|---|
| 69 | For the public repository, `CONTRIBUTING.md` closes the matching logic and the fill logic to pull requests, and asks for an issue before a change to the behavior of book sync or the verifier and before larger work; `SECURITY.md` asks for private vulnerability reports; there is a bug report form and no code of conduct. | The matching logic and the fill logic are not implemented yet. Private reports need GitHub's private vulnerability reporting switched on. |
| 70 | The recorded Binance.US fixture (entry 26) stays in the public repository. | The exchange's terms on redistributing market data have not been checked: the full terms are a PDF that answered HTTP 403. The alternative was synthetic data and a rewritten history. |

## Finishing live mode

Entries 71 to 88 are dated 2026-12-29.

| # | Decision | Reason |
|---|---|---|
| 71 | Finishing live mode meant implementing `BookSync` and the verifier. No engine or replay code was part of it. | Live mode cannot run without the two, and nothing else was missing from it. |
| 72 | A diff whose `u` equals the book's update ID is `Stale`. | It holds nothing the book lacks. The documentation words the case two ways and the test accepts both (DESIGN.md, open question 2). |
| 73 | A snapshot whose `lastUpdateId` is one less than the first buffered `U` is `TooOld`. | Step 4 of the documented procedure rejects it as written, although the diff would follow on. The cost is one more snapshot (open question 3). |
| 74 | A reference snapshot is compared with the book as it was at the reference's update ID. The driver remembers the last few dozen book states for this. `align()` waits for a reference that is ahead, and discards one that is behind and not remembered; that one is counted as misaligned. | In the first live run every reference arrived 1 to 3 diffs behind the book, so comparing only on arrival would have checked nothing. In a 50-second capture all ten references ended exactly where a diff ended, so the state to compare with exists (open question 1). |
| 75 | In a reconciliation, a side that is empty in the reference and not in the local book, or the other way round, fails. Two empty sides agree. | A match percentage over no levels is undefined, and passing would vouch for levels nothing has checked (open question 12). |
| 76 | The cells the tests leave blank in the state machine's table: `BookSynced` in OUT_OF_SYNC changes nothing; `GapDetected` leaves INITIALIZING as it is; `GapDetected` and `VerificationFailed` in RESYNCING give OUT_OF_SYNC. | None of them can make an untrusted book trusted. The table is in `src/feed/verifier/sync_state_machine.hpp` (open question 11). |
| 77 | Two cases no test looks at: a diff that leaves a hole in the buffer is still answered `Buffered`, and a snapshot given to a synced book replaces it. | Whether a hole matters depends on where the snapshot falls, so the snapshot's answer is the place to find it. The driver never does the second (open questions 7 and 8). |
| 78 | When a fresh snapshot gives a book that breaks an invariant, the driver backs off before asking again. | The next snapshot would most likely give the same book, and each costs 250 of the 6000 request weight a minute allows. Asking at once could repeat without end. |
| 79 | The feed specification is a required CI step. The must-pass test command in README.md and CONTRIBUTING.md is `ctest --test-dir build -LE engine`. | PLAN.md asks for the first once the code is written. The second follows: leaving out `feedspec` would hide a broken book sync. Entry 12 describes the state before this. |
| 80 | Phase V is not marked finished. The one-hour run and the forced-disconnect check were done on 2026-12-29. The match rate in the README, DEMO mode's placeholder book and an automated test of `LiveFeed` stay open. | The phase's "done when" asks for a measured match rate to be shown, and none is written down yet. |
| 81 | Withdrawn; the number is kept so that references to later entries stay right. | It concerned the order of two documentation changes. |

A review of live mode found that a book could stop following the exchange and stay SYNCED, and
that resyncs could repeat without a pause. Entries 82 to 88 are the choices made while fixing
that.

| # | Decision | Reason |
|---|---|---|
| 82 | A reference snapshot that is still ahead of the book one check interval after it arrived ends the trust in the book: the cause is a stalled stream, and the connection is replaced. When a reference has to wait, the next check is put off until that interval is over. | The exchange had those updates and the stream did not deliver them. Before, the reference was dropped and counted, and with trades still arriving the stall check saw nothing wrong. The full interval keeps an answer that arrives late, just before the next check, from being taken for a dead stream. UNVERIFIED: this assumes that an update ID in a snapshot is always followed by a diff that reaches it. The exchange's docs do not say so; every reference recorded so far fits. If it is not so, a quiet symbol would be reconnected needlessly. |
| 83 | After 3 checks in a row that could not be lined up with the book, the book is no longer trusted and the connection is replaced. A comparison or a new sync starts the count again. The cause is `ChecksMisaligned`, "checks not aligned with the book". A request that got no answer is not counted. | A book that is never compared is unproven, however healthy its stream looks. One or two misses can be timing. Three is a judgment, not a measurement. A known limit: at 10 diffs a second the remembered states reach back about 3.2 s, so a REST answer that is slower than that misaligns every check. Replacing the stream cannot fix a slow REST API, so the book is then given up on and rebuilt again and again. That errs on the safe side: such a book has never been compared. |
| 84 | Resyncs after a loss of trust wait longer each time: the first starts at once, the next after 1 s, then 2 s, 4 s and so on up to 60 s. Only a check that passed sets the wait back to zero; a sync, a new connection, a resync asked for with `r` and a symbol switch do not. This wait is separate from the one after a failed snapshot, which a sync still resets, and the later of the two counts. | A sync shows that a snapshot could be joined to the stream, not that the book is right. A fault that came back after every sync cost a full snapshot (weight 250) each time, without a pause. The first resync is free so that a single gap is repaired at once, also in the first seconds before any check has passed; the existing tests require that. It costs one more snapshot per fault. A lost connection does not add to the wait, because the WebSocket client has a back-off of its own, and `r` still starts a sync at once (entry 48). |
| 85 | `reconcile.interval_seconds` must be at least 5. | At one check a second with `snapshot_limit` 5000 a healthy book alone would spend 15000 of the 6000 request weight a minute allows. At 5 seconds it is 3000. What is left: with a 5-second interval, a fault that returns two or three times after every check that passed can still go over. In simulation its worst minute came to about 6100 with the default `snapshot_limit` of 1000, and to 7750 with 5000. At the default interval of 10 seconds it stayed under 6000. The driver then gets a 429 and pauses, as for any rate limit. |
| 86 | Differences below the top `compare_levels` do not fail a check. This is known and by design. | The screen's label says "top N", and that is all the check claims. Levels the exchange no longer has are still pruned as far down as the reference reaches; a wrong quantity or a missing level below the top N is neither reported nor repaired. Raising `compare_levels` widens the check. |
| 87 | While the book is not trusted, a match rate from a check that passed is dimmed and marked "before desync". A failed check keeps its red mark, because it is the reason the book is not trusted. "before resync" and "at the end" keep the meaning of entry 54. | Between the loss of trust and the next sync the old rate was drawn as if it were about the book on screen. |
| 88 | A book that no diff has changed for `invariants.stall_seconds` is given up on as a stalled stream, and the connection is replaced, if the latest reference request failed. The same holds if a check is due and is held back by a pause the exchange asked for (`Retry-After`). | With trades still arriving and no answer from the REST API, nothing could tell a quiet market from depth updates that had stopped, and the book stayed SYNCED. A pause leaves the book just as unproven as a failed request, and a stale book shown as live is worse than a good one shown as untrusted. While diffs flow, neither a REST outage nor a pause ends the trust. The cost falls on a quiet symbol: one failed check after a quiet `stall_seconds` is enough, and during a pause it stays untrusted until the pause is over. |
