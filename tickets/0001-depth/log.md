# Ticket 0001-depth: handoff log

Kept by the orchestrator, one row per handoff. Times are UTC. Duration, tokens and tool uses
are the numbers the harness reported for the agent's run; "not available" where it reported
none.

| # | Agent | Started | Duration | Result | Retries | Tokens | Tool uses |
|---|---|---|---|---|---|---|---|
| 1 | product-manager (see note 1) | 2026-12-27 21:52:56 | 10 min 29 s | `ticket.md` written: 38 acceptance criteria, 8 open questions, 13 facts to verify. Waiting for the owner's approval. | 0 | 192,275 | 48 |
| 2 | product-manager | 2026-12-27 22:20:33 | 13 min 45 s | `ticket.md` revised to record the owner's approval and eight decisions. AC-1 to AC-38 keep their numbers and text, except the pointer at the end of AC-3. AC-39 to AC-46 added from the decisions. 46 criteria, no open question. | 0 | 163,440 | 32 |
| 3 | architect | 2026-12-27 22:35:22 | 57 min 0 s | `openapi.yaml` and `design.md` written. All 46 criteria addressed; AC-32 not specified, pending OQ-2. Three open questions for the owner (OQ-1 architecture rule 4, OQ-2 the ccxt call of AC-32, OQ-3 the account on seed orders). 17 behaviors marked `UNVERIFIED` (U-1 to U-17). Checked by the orchestrator (note 4). Waiting for the owner's answers and approval; not committed. | 0 | 165,194 | 151 |
| 4 | architect (resumed) | 2026-12-28 02:39 (see note 5) | 2 min 28 s | The owner's three answers and the approval recorded in `design.md`: a status line, section 9, AC-32 specified in full, and the passages that had called a point open. One line added to the documentation list (ccxt's `fetch_order_book` is not supported yet). `openapi.yaml` unchanged. Checked by the orchestrator (note 5). | 0 | 200,238 (see note 5) | 24 |
| 5 | backend-dev (in parallel with handoff 6) | 2026-12-28 02:44:33 | 28 min 52 s | Implementation, unit tests and the documentation of design 7.5, in 8 commits on `ticket/0001-depth-dev` (`ac65c70` to `0cf0c85`). Its report: clean `-Werror` build; must-pass set 197 of 197 (161 before, 36 new); label `engine` 59 of 59 failing (the 45 of the engine specification and 14 new waiting cases, each on `NotImplemented` from `OrderBook::add`); label `feedspec` 101 of 101 failing as before; existing client-library tests 8 of 8. No spec question. Nothing under `src/engine` changed (checked by the orchestrator, note 6). | 0 | 136,624 | 81 |
| 6 | qa (in parallel with handoff 5) | 2026-12-28 02:44:33 | 49 min 9 s | Black-box tests in 10 commits on `ticket/0001-depth-qa` (`5d670ec` to `8330cfc`): 641 tests in `tests/conformance` (356 marked `waits_for_engine`, 475 marked `unverified`) and 6 new tests in `tests/compat` (4 marked `waits_for_engine`); `tests/conformance/README.md` rewritten for AC-45. Its report, against the server binary from before the ticket: conformance 610 failed and 31 passed, compat 6 failed and 8 passed, every failure because that binary has no depth endpoint and rejects `seeded_books`, except AC-37, which needs a build in the checkout. No test written for AC-35, AC-36, AC-38, AC-39, AC-40, AC-45, AC-46 (reviewer's). Seven questions (note 7). It also wrote a throwaway stand-in server outside the repository to check its tests (note 8). | 0 | 118,317 | 96 |
| 7 | architect (resumed) | 2026-12-28 03:40 (sent between 03:39:48 and 03:41:34) | 2 min 6 s | Entry U-18 added to section 10 of `design.md` (how a `limit` written with leading zeros is read), with a pointer from 5.2 and from `openapi.yaml`, after the tester's question 4 (note 7). No behavior changed. It also reported four doubtful points in 5.2 and 5.4 and left them (note 9). | 0 | 225,473 (see note 5 on what the number covers) | 13 |
| 8 | backend-dev (resumed, in parallel with handoff 9) | 2026-12-28 03:42 (to the minute) | 1 min 58 s | Follow-up for U-18: the `UNVERIFIED (U-18)` mark at the code that reads `limit`, item 31 in `docs/COMPATIBILITY.md`, and the counts and ranges that name the entries. Comments and docs only; commit `4342394`. Its report: must-pass set 197 of 197. | 0 | 161,457 (see note 5 on what the number covers) | 9 |
| 9 | qa (resumed, in parallel with handoff 8) | 2026-12-28 03:42 (to the minute) | 1 min 33 s | The orchestrator's answers to its seven questions passed on (note 7). Follow-up for U-18: the docstrings of four tests of limits with leading zeros now name U-18; no assertion, expected value or marker changed; commit `d636f9f`. Its report: the 13 tests that need no server pass with the corrected spec; counts unchanged. | 0 | 140,259 (see note 5 on what the number covers) | 16 |
| 10 | reviewer | 2026-12-28 03:47 (to the minute) | 15 min 14 s | `CHANGES_REQUESTED`. One blocking issue, and it is about the orchestrator's own step: U-18 was added to the spec after the owner's approval, and the owner has not approved the addition (`design.md:7`). No blocking issue in the code, the tests or the docs. 29 criteria unproven until the owner's `add()` and `depth()` exist. Its answer, word for word, is in `review-1.md`. Review round 1 of 3. | 0 | 218,237 | 121 |
| 11 | reviewer (resumed) | 2026-12-28 04:12 (to the minute) | 1 min 32 s | `APPROVE`. The blocking issue of round 1 is closed by the owner's approval recorded under "Approvals". No new blocking issue. 29 criteria remain unproven until the owner's `add()` and `depth()` exist, so the ticket is not done. Its answer, word for word, is in `review-2.md`. Review round 2 of 3. | 0 | 262,028 (see note 5 on what the number covers) | 11 |
| 12 | reviewer (a new run, see note 14) | 2026-12-28 16:48 (to the minute) | 13 min 38 s | `APPROVE`. No blocking issue in what the orchestrator changed since round 2 or in the first CI run of the branch. 29 criteria remain unproven until the owner's `add()` and `depth()` exist, and the CI run proves none of them, so the ticket is not done. Three notes for the owner and eight on the orchestrator's records (note 14). Its answer, word for word, is in `review-3.md`. Review round 3 of 3. | 0 | 366,368 | 52 |
| 13 | backend-dev (a new run, see note 15) | 2026-12-28 17:55 (to the minute) | 15 min 11 s | By the owner's instruction ("Approvals"): `OrderBook::add()` for a GTC limit order that does not cross, `OrderBook::depth()`, and three data members marked provisional, in `src/engine`. Every other kind of order still throws `NotImplemented` from `add()`, and `cancel()`, `best_bid()`, `best_ask()` and `state_hash()` are untouched. Three commits (`ca5f111`, `399b641`, `df2cc85`): the code, the comments, and the docs that had become false. Its report: clean `-Werror` build; must-pass set 197 of 197; `[depth][engine]` 14 of 14, also in the sanitizer build; `[engine]~[depth]` 1 passed and 44 failed; `[feedspec]` 101 of 101 failing as before; the seeded server starts and answers. Three points for the orchestrator (note 15). | 0 | 262,117 | 92 |
| 14 | backend-dev (resumed) | 2026-12-28, sent between 18:12 and 18:15 | 1 min 51 s | After the orchestrator's black-box run: `GET /api/v3/depth` is `working` in `docs/COMPATIBILITY.md`, and the sentence that said the client-library tests had not run against a seeded server is replaced. One commit, `3ba2ba6`. It ran no test. | 0 | 287,687 (see note 5 on what the number covers) | 9 |
| 15 | qa (a new run, see note 15) | 2026-12-28, started between 18:14 and 18:17 | 7 min 28 s | The text in `tests/conformance` and `tests/compat` that said the tests marked `waits_for_engine` fail is made true: two marker descriptions, two READMEs, three docstrings. One commit, `d21d6e1`. No assertion, expected value, marker or test changed; the marker keeps its name. Its runs on macOS: 655, 360 (`-m waits_for_engine`) and 295 passed, 655 collected before and after. Three questions (note 15). | 0 | 212,417 | 52 |
| 16 | reviewer (a new run: a general-purpose agent told to follow its definition, as in handoff 12) | 2026-12-28, started between 18:37 and 18:41 | 35 min 29 s | `CHANGES_REQUESTED`, review round 4, at `95c0d6b`: the six commits after the merge. One blocking issue, in a document: the note of AC-40 in `docs/PLAN.md` had been reworded. The code needs no change by its reading: `add()` and `depth()` correct for what they claim, the narrow scope kept, no test changed, both new CI steps passed on Linux and macOS. Its answer, word for word, is in `review-4.md`. | 0 | 162,012 | 71 |
| 17 | backend-dev (resumed) | 2026-12-28, sent between 19:12 and 19:16 | 3 min 1 s | The blocking issue of round 4 and two of its notes. One commit, `bd760bb`: the note of AC-40 restored word for word with a dated paragraph of its own below it; `docs/COMPATIBILITY.md` says the tests also passed in CI on Linux; one comment in `src/engine/order_book.cpp` made exact, no line of code changed. It built nothing and ran no test, as told. | 1 | 322,714 (see note 5 on what the number covers) | 23 |
| 18 | qa (resumed) | 2026-12-28, sent between 19:12 and 19:16 | 2 min 9 s | The sentences of its files that the CI run overtook ("no run was made on Linux", "run on macOS"). One commit, `998b47b`: two READMEs, two marker descriptions, one docstring; text only. Its runs on macOS: 655, 360 and 295 passed, 655 collected, as before. | 1 | 240,544 (see note 5 on what the number covers) | 16 |
| 19 | reviewer (the agent of handoff 16, resumed) | 2026-12-28, sent between 19:31 and 19:33 | 5 min 42 s | `APPROVE`, review round 5, at `10a7a68`: the three commits after round 4. No blocking issue. The note of AC-40 equals the spec again; no line of code, no test and no `UNVERIFIED` mark changed. Its answer, word for word, is in `review-5.md`. | 0 | 255,967 (see note 5 on what the number covers) | 20 |

## Approvals

| Date | What | The owner's words |
|---|---|---|
| 2026-12-27 | Ticket approved, after handoff 1. All eight open questions answered with the orchestrator's recommendations: Q-1 A, Q-2 A, Q-3 A with i, Q-4 A, Q-5 A, Q-6 A, Q-7 no new recordings, Q-8 all five readings kept. | "do what u recommend for all 8 and i approve the ticket" |
| 2026-12-28, 02:38 UTC | Spec approved, after handoff 3, with the orchestrator's three recommended answers: OQ-1 reading 1 (rule 4 binds once the event log exists; until then the seed is an ordered list of `add()` calls applied before the server listens, and `docs/DESIGN.md` says so), OQ-2 reading 1 (AC-32 means ccxt's `public_get_depth`; `fetch_order_book` stays unsupported until `exchangeInfo` exists), OQ-3 reading 1 (each seed order has its own account). The question put to the owner: "Do you approve the spec with my three recommended answers, so that I have the architect record them, commit the spec to `ticket/0001-depth`, and start backend-dev and qa?" | "yes i approve" |
| 2026-12-28, 04:12 UTC | The spec approved as it stands with U-18 added (`design.md` and `openapi.yaml` at commit `2c0ee86`, unchanged since), after the reviewer's blocking issue of handoff 10. The question put to the owner: "Do you approve the spec as it stands with U-18 added? If yes, I'll record your approval in the log and ask the reviewer to re-issue its verdict; no file of the implementation or tests changes." | "i approve it" |
| 2026-12-28, between 16:41 and 16:48 UTC | The merge of `ticket/0001-depth` into `main` while 29 criteria wait for the owner's `OrderBook::add()` and `OrderBook::depth()`. The owner had written: "ok yeah fix the repo and use the agent orchestration to work on the ticket to get it meeged once that is done". The orchestrator answered that the reviewer had approved, that only the owner's two methods were missing and that no agent may write them unless the owner asks for exactly that, and asked: "How do you want the ticket merged?" Three choices were offered: merge now with the criteria recorded as waiting; the owner writes the two methods first; the agents write them. | The owner chose "Merge now (Recommended)". |
| 2026-12-28, about 17:06 UTC | The spec approved as it stands after the history was written again, which replaced the one commit id quoted in `design.md` (line 11, now `1a0e987`, the commit that holds the approved ticket) and nothing else in the ticket or the spec. Asked after the reviewer's note in round 3. The question named the old and the new id and ended: "Do you approve the spec as it stands, so the ticket can be merged into main?" | The owner chose "Approve and merge (Recommended)". |
| 2026-12-28, shortly before 17:54 UTC | `OrderBook::add()` and `OrderBook::depth()` to be written now, by an agent. The owner's decision on Q-1 had kept both for the owner. The orchestrator read the instruction as the part of the two methods this ticket depends on (`design.md`, section 8) and told the owner so when the work started, with the offer to widen it. | "ok do the orderbook add and depth now and make sure everything gets commited and pushed" |
| 2026-12-28, about 20:17 UTC | The merge of pull request 2 (`ticket/0001-depth`) into `main`, after review round 5 approved. The orchestrator had asked: "Want me to merge pull request 2 (branch `ticket/0001-depth`) into `main` with a local merge commit and push `main` to GitHub?" | "merge pr 2 aswell" |

AC-39 to AC-46 were written after the first approval, from the decisions. They were shown to
the owner, one line each, together with the spec, before the second approval.

## Notes

1. Handoff 1 did not run as the registered `product-manager` agent. Three attempts to start
   it (21:52 UTC) failed with "Agent type 'product-manager' not found": the session had not
   loaded the files in `.claude/agents/`, which had been created a minute earlier. The work
   was done by a general-purpose agent told to follow `.claude/agents/product-manager.md`
   and to keep to the tools it lists. Those limits were an instruction to the agent, not
   enforced by the harness. Checked afterwards with `git status`: the only file it created
   or changed is `tickets/0001-depth/ticket.md`. The three failed starts did no work and are
   not counted as retries.
2. Before handoff 1 the orchestrator checked from this machine (2026-12-27 21:49 UTC):
   `https://api.binance.com/api/v3/ping` answered HTTP 451, and
   `https://api.binance.us/api/v3/ping` answered HTTP 200. No response body was recorded.
3. After the owner's decision on Q-1 (they write `OrderBook::add()` and `depth()`; no
   stand-in), the orchestrator changed three agent definitions so they agree with it:
   `architect.md` (follow a decision the ticket records, instead of stopping), `backend-dev.md`
   (a test that waits for owner-written code stays failing and is reported), `reviewer.md`
   (such tests must fail on `NotImplemented` only, and their criteria count as unproven).
4. Checks the orchestrator ran on the architect's files after handoff 3 (2026-12-27, about
   23:35 UTC). `git status`: the only files created are `openapi.yaml` and `design.md`;
   nothing else changed. The architect has no tool that runs code and computed the tables of
   `design.md` section 6.5 by hand, so every row was recomputed from the procedure of
   section 6.4 with a script kept outside the repository: 127 rows, no mismatch. The same
   script confirmed properties P1, P2, P3, P7 and P9 of section 6.6 on 13 seeds at 4 symbol
   positions, and the claim of AC-41 that inputs A and B differ at every level. `openapi.yaml`
   parses (system Ruby's YAML reader; no Python YAML module is installed and none was
   installed); its three 200 examples equal the procedure's output and its six pairs of error
   code and message equal section 4.1. Read in the repository and found as the design says:
   the `NotImplemented` text, the `[engine]` label rule in `tests/unit/CMakeLists.txt`, the
   upper-case rule for symbols in the config loader, `reuse_address` in the HTTP server, and
   the calls `fetch_order_book` (ccxt 4.5.97) and `get_order_book` (python-binance 1.0.38)
   make. Not checked by the orchestrator: the architect's quotations from the official docs.
5. Handoff 4. The start time was not captured to the second: the message that resumed the
   architect was sent between 02:38:17 and 02:39:33 UTC. The token number is the one the
   harness reported when the resumed run ended; the harness does not say whether it includes
   the 165,194 of handoff 3. The orchestrator compared `design.md` with a copy taken before
   the run: the changes are the ones listed in the row and nothing else. Sections 1, 3, 4,
   5, 6.1 to 6.3, 6.5, 6.6, 7.1 to 7.3 and 10 are byte for byte the text the owner approved,
   `openapi.yaml` is identical, and the recomputation of section 6.5 was run again: 127
   rows, no mismatch. The sentence at the top of `design.md` that asks for that
   recomputation "before the spec is approved" was left as the owner read it; note 4 records
   that it was done before the approval.
6. Handoffs 5 and 6 ran in two git worktrees created from the spec commit `c37ea3b`, in a
   directory beside the repository (`../fauxchange-worktrees/0001-depth-dev` on branch
   `ticket/0001-depth-dev`, `../fauxchange-worktrees/0001-depth-qa` on branch
   `ticket/0001-depth-qa`), so that neither checkout held the other's work and a search from
   the main checkout could reach neither. Both agents were started in one step at
   02:44:33 UTC. The orchestrator configured the build directory in the developer's worktree
   beforehand, with the machine's header workaround and the dependency sources already on
   disk; nothing was downloaded. After handoff 5 the orchestrator checked the developer's
   branch with `git diff --name-only c37ea3b`: no file under `src/engine`, `src/replay`,
   `src/feed`, `src/viewer`, `tests/unit/engine`, `tests/unit/feed`, `tests/conformance`,
   `tests/compat`, `tests/fixtures`, `tickets`, `.claude` or `.github` changed, nor
   `CLAUDE.md`; in the existing test files the only removed line is a comment in
   `tests/unit/CMakeLists.txt` that was reworded.
7. The tester's seven questions after handoff 6, and how the orchestrator settled each from
   the spec. None needed the owner.
   1. Byte checks. Design 6.8 says bodies are compared as bytes "only for AC-13, AC-26, AC-27,
      AC-28 and AC-44". The tests also check the bytes that design section 3 and AC-24 fix
      themselves (compact bodies, member order, the exact error bodies, the body prefix of
      AC-3). Kept: those are stated in the spec, and the sentence in 6.8 is about comparing
      one response with another.
   2. AC-37 runs `./build/bin/fauxchange --config config/fauxchange.seeded.example.jsonc`
      from the repository root on port 8080 and ignores `FAUXCHANGE_BIN`. Kept: design 6.2
      says so in these words.
   3. Which field a config error names when `seeded_books` lacks a member or has an extra
      one. The spec does not say. The tests require only `config: seeded_books` at the start,
      which holds under either reading. Kept. A gap in the spec, without effect on a test.
   4. Leading zeros in `limit` (design 5.2: `007` is read as 7). The docs are not quoted for
      it and design section 10 has no entry. A gap in the spec's `UNVERIFIED` list; see the
      later rows of the table for how it was handled.
   5. Design 5.3, "a value of several thousand characters": no length is fixed, so no test.
      Kept.
   6. The marker `unverified` on the 404 and 405 tests of AC-30 and AC-31, which name items
      of `docs/COMPATIBILITY.md` and not a U-number. Kept: design 4.1 marks that behavior
      `UNVERIFIED` by pointing at the same items.
   7. Tests of the config rules (design 5.5, 6.3) and the query-string rules (5.1) cover no
      acceptance criterion of their own. Each is filed under the criterion that depends on
      the rule and says so in its docstring ("not the criterion itself"). Kept, and passed
      to the reviewer as a point to judge.
8. The tester's stand-in server. To check that its tests fail only for the right reasons, the
   tester wrote a Python program outside the repository
   (`/private/tmp/claude-501/s/443704912906/scratchpad/fake/fake_fauxchange.py`, 273 lines)
   and ran its tests against it, including 17 runs with one deliberate fault each. It was
   not asked to. The orchestrator read the file: it is an HTTP server that parses the
   request as the spec says and answers a depth request with the first N entries of the
   expected-level lists that the tests' own module computes from design 6.4. It has no order
   book: no `add()`, no matching, no summing of quantities, no sorting. It is not committed,
   no expected value comes from it, and nothing in the repository refers to it. It is
   recorded here because the owner-written code rule forbids working around missing owner
   code with a substitute, and whether a test double of this kind falls under that rule is
   the owner's to say. The file was left where it is so the owner can read it.
   The orchestrator also checked the tester's 97 tool calls from the session's record of
   them: it read 15 files, all of them the ticket, the spec, `docs/COMPATIBILITY.md`, the
   example config, and files under `tests/compat`, `tests/conformance` and `tests/fixtures`;
   it made no search call; no command reads a file under `src`, `tests/unit`, `tools` or
   `bench`, or names the developer's worktree. One command names `src` and `tests/unit`: as
   path arguments of `git diff --name-only c37ea3b HEAD`, which lists the files its own
   commits changed there (none). Its other `git diff` calls also compare its own work with
   `c37ea3b`. The check covers what the tool calls name, which is all the record holds. The session scratch directory was shared by both agents, which the
   orchestrator had not thought of: the developer left copies of two CMake files and its
   test output there. The record shows no call of the tester that reads them.
9. Test round 1, on the combined branch (`e04cc24`: handoffs 5 and 6 merged into
   `ticket/0001-depth`), run by the orchestrator on macOS, 2026-12-28 about 03:37 UTC.
   Build with `-Werror`: clean. `ctest -LE "engine|feedspec"`: 197 of 197 passed. Label
   `engine`: 59 of 59 failed (45 of the engine specification, 14 waiting tests of this
   ticket); label `feedspec`: 101 of 101 failed; every failure line names `NotImplemented`,
   and the 14 waiting tests all stop at `OrderBook::add`. Sanitizer build (ASan and UBSan):
   clean, 197 of 197, no report. Black-box tests: `-m "not waits_for_engine"` 285 passed in
   `tests/conformance` and 10 in `tests/compat`, also against the sanitizer build; full run
   295 passed and 360 failed, none skipped. The 360 are exactly the tests marked
   `waits_for_engine`, and each failed because the seeded server exited at start-up with
   "OrderBook::add is not implemented yet". The orchestrator does not count this as a
   failed round under rule 6: the owner was told before approving the spec that these tests
   fail until `add()` and `depth()` are written.
   After that round the orchestrator sent the tester's question 4 to the architect
   (handoff 7). The spec was approved before U-18 existed; adding it corrects the list of
   unverified behaviors and changes no behavior, so the orchestrator did not go back to the
   owner first, and reports it at the end. The architect's four doubtful points, left as
   they are: other written forms of a number that `limit` refuses (`+5`, a space, `1e3`),
   covered by U-6 only through the error table; exact path matching, a `GET` with a body,
   and malformed HTTP, which are existing behavior this ticket does not change.
10. Before handoff 10 the orchestrator combined the two follow-ups (handoffs 8 and 9) on
   the ticket branch and ran every test again, on macOS, at commit `a0a4c5c`. The output is
   kept as `test-results.txt` in this directory. In short: build with `-Werror` clean;
   must-pass unit tests 197 of 197; sanitizer build clean, 197 of 197, no report; label
   `engine` 59 of 59 and label `feedspec` 101 of 101 failing, every failure line on
   `NotImplemented`; black-box tests that can pass today 285 and 10, all passed, also
   against the sanitizer build; full black-box run 295 passed, 360 failed, none skipped,
   the 360 being exactly the tests marked `waits_for_engine`, each because the seeded server
   exited at start-up with "OrderBook::add is not implemented yet". Nothing was run on
   Linux.
   The reviewer had only read access. The record of its tool calls shows 64 reads, 50
   searches and 7 file listings, and no call that writes or runs anything.
   Its one blocking issue cannot be closed by an agent: it asks for the owner's approval of
   the spec as it stands with U-18. The orchestrator stopped here and asked the owner. The
   orchestrator made the call the reviewer objects to (note 9, `docs/DECISIONS.md` entry
   58), and the reviewer is right that workflow rule 1 puts the owner's approval after every
   change by the architect.
   Changed after the reviewed commit, by the orchestrator: this log, `review-1.md` and
   `test-results.txt` were added, and two test counts were taken out of its own entry 59 in
   `docs/DECISIONS.md`, which the reviewer had noted. No file of an agent was changed.
11. After handoff 11 the orchestrator acted on two of the reviewer's new notes. Its own
   entry 58 in `docs/DECISIONS.md` said the U-18 addition would be reported to the owner at
   the end; it now says that the owner approved it. And the tester's stand-in server (note
   8), which existed only in the session's scratch directory, was copied to
   `../fauxchange-worktrees/qa-stand-in-server/fake_fauxchange.py`, beside the repository
   and outside it, so that it is still there when the owner rules on it. The other scratch
   files the reviews cite (the patch files, the JUnit report, the lists of failed tests)
   were not kept: they can be made again with `git diff c37ea3b a0a4c5c` and by running
   the commands in `test-results.txt`.
   Left for the owner, from the reviewer's notes: `review-1.md` and this log carry absolute
   paths of this machine, which matters before any push; `CLAUDE.md` still gives the plain
   `pytest tests/compat -v` command, which now reports 4 waiting failures; the CI workflow
   has no pytest step; the convention for tests of spec rules that belong to no criterion
   is not written down in the spec or in the tester's definition.
   State at the end of the run: branch `ticket/0001-depth` holds the ticket, the spec, the
   implementation, the tests, both reviews and this log. It is not merged, and nothing was
   pushed. `main` is at `2885e5e`. The two worktrees and their branches still exist.
12. On 2026-12-28 the owner asked for the suite to be run again and asked whether the
   project should be compiled with g++. The orchestrator ran everything again at commit
   `c842485`, on macOS. `OrderBook::add()` and `OrderBook::depth()` were still not written,
   so the results are those of note 10: must-pass unit tests 197 of 197; label `engine` 59
   of 59 and label `feedspec` 101 of 101 failing; black-box tests 295 passed, 360 failed,
   none skipped, every one of the 360 on "OrderBook::add is not implemented yet".
   It then built a second tree, `build-gcc/`, with Homebrew GCC 16.2.0, which was already
   installed (on this machine the command `g++` is Apple clang). Release build with
   `-Werror`: no warning and no error. Must-pass unit tests 197 of 197; labels `engine` and
   `feedspec` failing as above; black-box tests against that binary (`FAUXCHANGE_BIN`): 295
   passed, 360 failed, as above.
   This is GCC on macOS. It is not a Linux run: nothing was built or run on Linux, and
   AC-29 stays unproven. GCC 16 is also newer than the GCC of current Ubuntu releases, so
   it does not show that an older GCC accepts the code.
13. On 2026-12-28 the owner asked for three things outside the work of the ticket, so that
   the repository can be made public later. No code and no test changed. In the ticket and
   the spec one thing changed: the commit id quoted in `design.md`, line 11 (below, and
   note 14).
   The folder of the two worktrees was moved into the repository folder: they are now
   `.worktrees/0001-depth-dev` and `.worktrees/0001-depth-qa`, and the tester's stand-in
   server is `.worktrees/qa-stand-in-server/fake_fauxchange.py`. `.worktrees/` is ignored
   through `.git/info/exclude`. Notes 6 and 11 name the old place and were left as written.
   A private repository was created on GitHub and the four branches were pushed to it.
   "Nothing was pushed" in note 11 was true when it was written. Nothing was merged.
   The history was written again: the email address on every commit was replaced by the
   owner's GitHub no-reply address. That gives every commit a new id. In the same pass
   every id of a commit of this repository quoted in a tracked file or in a commit message
   was replaced by the new id of the same commit, in each commit that quotes it, so the
   ids in this log, in the reviews, in `test-results.txt`, in `design.md`, in
   `docs/PLAN.md` and in `docs/DECISIONS.md` are the new ones. The 72 commits were then
   compared with the originals one by one: names, dates and parents are the same, and no
   line of a file or a message differs by more than such an id.
   After that, in an ordinary commit, the path of the repository on the owner's machine was
   taken off the front of the file references in `review-1.md` and `review-2.md` (41
   places), which leaves them relative to the repository. With the commit ids replaced in
   the same two files by the rewrite, these are the only changes made to a reviewer's file
   by anyone else; note 11 had left the paths for the owner. The earlier text
   is still in the earlier commits. The three paths into the session's scratch directory
   (note 8 here, one in each review) were left: they name files that existed only there.
14. Later on 2026-12-28, up to the merge. Times are UTC.
   The first CI run. CI ran for the first time at the first push (16:02), on `main`. Both
   macOS jobs passed and both Linux jobs (Ubuntu 26.04, GCC 15.2) stopped in the build
   (`docs/PLAN.md`, Phase 0; `docs/DECISIONS.md`, entry 64). The orchestrator committed a
   fix on `main` (`744f426`) and merged `main` into this branch (`8a90e03`). The run on
   `744f426` was green on all four jobs.
   The repository on GitHub. The first push (16:02) was made before the history was written
   again (16:14), so GitHub held the old commits, and the forced push (16:15) did not remove
   them: asked for the old head of `main` by its id afterwards, GitHub still returned it,
   with the old address. The owner said "ok yeah fix the repo" and added the permission to
   delete to the login. The repository was deleted and created again at 16:39, private, and
   the four branches were pushed from the rewritten history only. After that GitHub answered
   "No commit found" for the four old branch heads, and its activity list for the
   repository holds four branch creations and nothing else. The workflow runs of the old
   commits went with the old repository. This is what was done about the first note of
   `review-3.md`; the reviewer had no way to see it.
   The pull request. Pull request 1 was opened as a draft from this branch to `main` at
   16:41 so that CI would build the branch: CI runs for pushes to `main` and for pull
   requests. Run 52339248393, at `20a8183`, is green on all four jobs. On Ubuntu 26.04 with
   GCC 15.2 and on macOS with Apple clang 21, in the Release and the sanitizer build, the
   must-pass unit tests are 197 of 197, label `feedspec` fails 101 of 101 and label `engine`
   59 of 59, as on macOS before. It is the first build of the ticket's code on Linux. CI has
   no step for the black-box tests, so the run says nothing about `tests/conformance` or
   `tests/compat` on Linux, and AC-29 stays unproven.
   Handoff 12. Like handoff 1, the reviewer did not run as the registered agent: this
   session was started in the folder above the repository and had not loaded
   `.claude/agents/`. A general-purpose agent was told to follow
   `.claude/agents/reviewer.md` and to keep to Read, Grep and Glob. The limit was an
   instruction, not enforced by the harness. It is not the run of rounds 1 and 2 and had
   only the files to go by. The session's record of its tool calls shows 51 reads, one
   look-up of the tools on offer and the call that returned its answer, and nothing that
   writes or runs anything. Every file read is in the repository or in the evidence the
   orchestrator wrote for it, except one Boost header on this machine; none is under
   `.worktrees/`. The harness reported 52 tool uses.
   What the orchestrator did about its notes, all in the commit that adds this note and so
   after the reviewed commit `20a8183`:
   - The GCC option. It no longer covers every target. It is set for the one file both
     reports come from, `tests/unit/feed/support/tls_test_server.cpp` (`CMakeLists.txt`), as
     the reviewer suggested, so a report of this kind in any other file stops a `-Werror`
     build again.
   - The spec. With git, the orchestrator compared `ticket.md`, `openapi.yaml` and
     `design.md` as they were before the rewrite with what they are now: one line differs,
     line 11 of `design.md`, where the id of the commit that holds the approved ticket is
     now `1a0e987`. Outside `docs` and `tickets`, the tree before the rewrite and the tree
     at `20a8183` differ in `CMakeLists.txt` and `.github/workflows/ci.yml` only. The owner
     was asked about the line and approved the spec as it stands ("Approvals").
   - The records. Two sentences of note 13, the headers of `review-1.md` and `review-2.md`,
     entries 63 and 64 of `docs/DECISIONS.md` and the Phase 0 paragraph of `docs/PLAN.md`
     were corrected where the reviewer found them wrong or short.
   - Left for the owner: the commands in `CLAUDE.md` that use a bare `--parallel` (lines 98
     and 113); CI has no pytest step, and its two specification steps cannot turn a run
     red; the evidence given to the reviewer in this round exists only in the session's
     scratch directory, though the CI run itself stays on GitHub for as long as its logs
     are kept; the rerun of note 12 has no output file; and the notes carried over from
     rounds 1 and 2.
   No fourth review round was run on these changes (`docs/DECISIONS.md`, entry 65). CI
   builds the commit that adds this note, and the branch is merged only if that run is
   green; the merge commit names the run.
   The merge. The owner chose to merge now ("Approvals"). The merge is made on the owner's
   machine with `git merge --no-ff` and pushed, not made with GitHub's button, so that the
   merge commit carries the no-reply address like every other commit. Nothing is deployed.
   The 29 criteria stay unproven, and the 374 waiting tests stay as they are, until the
   owner writes `OrderBook::add()` and `OrderBook::depth()`. The two worktrees and their
   branches still exist.
15. 2026-12-28, after the merge: the two methods. Times are UTC.
   The instruction. The owner asked for `OrderBook::add()` and `OrderBook::depth()` to be
   written ("Approvals"). `CLAUDE.md` lets an agent write owner-written code only when the
   owner asks for exactly that, so the orchestrator took the narrow reading: what section 8
   of `design.md` says this ticket depends on, and nothing else of the matching engine
   (`docs/DECISIONS.md`, entry 66). The ticket and the spec were not changed: where they say
   the owner writes both methods and that the tests wait, they record the earlier decision
   and the earlier state, and this note and the "Approvals" table record the change.
   Handoffs 13 to 15. As in handoff 12, the agents were general-purpose agents told to
   follow their definitions in `.claude/agents/`. The developer's definition forbids
   touching owner-written code; its handoff quoted the owner's words and named the two
   methods as the one exception. The limits were instructions, not enforced by the harness.
   What the orchestrator checked after handoff 13, with git: the three commits change files
   under `src`, `config`, `tests/unit` and `docs` and the README only; under `tests/unit`
   every changed line is a comment; in `src/engine/order_book.cpp` the bodies of `cancel()`,
   `best_bid()`, `best_ask()` and `state_hash()` are as they were; `fauxchange_engine` still
   links `fauxchange_common` alone. After handoff 15: the commit changes six files under
   `tests/conformance` and `tests/compat`, text only, and the session's record of the
   tester's tool calls (20 reads, 25 commands, 7 edits) holds no call that names `src`,
   `tests/unit`, `tools`, `bench` or `.worktrees`.
   The developer's three points. (1) In the engine specification, 116 of the 118 failed
   assertions report `NotImplemented`. The other two are one comparison in the two sections
   of one test, `tests/unit/engine/test_cancel.cpp:28`: `cancel()` throws in the section
   before it (line 18 or 23), so the order still rests and `depth()` now reports it. The
   test still fails because `cancel()` is not written; nothing was done about it. (This
   sentence first said "two lines above"; corrected after review round 4.) (2) The 14 seeded
   depth tests pass
   but carry the `[engine]` tag, which keeps them out of the must-pass set. The orchestrator
   gave CI a required step for them (below). (3) The status in `docs/COMPATIBILITY.md` was
   left for after the black-box run: handoff 14.
   The tester's three questions. (1) Its three docstrings that no longer say "the owner's
   code" were kept. (2) Whether `design.md` 7.5, which prescribes the old sentence for the
   README of `tests/conformance`, gets a dated correction is the architect's and the
   owner's; nothing was done. (3) Both READMEs say that no run was made on Linux; see CI
   below.
   Test round, run by the orchestrator on macOS at `d21d6e1`; the output is kept as
   `test-results-2.txt`. Build with `-Werror` clean; must-pass unit tests 197 of 197, also
   in the sanitizer build; the 14 seeded depth tests pass in both builds; the engine
   specification 1 passed and 44 failed of 45, label `engine` 44 failed of 59; label
   `feedspec` 101 of 101 failing, unchanged; formatting clean. Black-box tests: 655 passed
   of 655, the 360 marked `waits_for_engine` among them, also against the sanitizer build.
   CI. The orchestrator added two required steps to `.github/workflows/ci.yml`: the 14
   seeded depth unit tests, and the black-box tests of `tests/conformance` and
   `tests/compat` (entry 66). Until now CI ran no black-box test, so none had ever run on
   Linux, which AC-29 asks for. The pull request made from the commit that adds this note
   is their first run there; the next note gives the result.
   Left for the owner, because only the owner edits these files: `CLAUDE.md` still says the
   bodies in `src/engine/order_book.cpp` throw on purpose and that the engine tests are
   expected to fail (lines 42 to 48, 107 and 108), and the three agent definitions still
   say the `[engine]` tests fail as before (`backend-dev.md` 35 to 40 and 63 to 64,
   `reviewer.md` 31 to 35, `qa.md` 75 to 78).
16. 2026-12-28: the first CI run with black-box tests, and review round 4. Times are UTC.
   CI. Pull request 2 was opened from `95c0d6b`. Its run, 52357856163, passed in all four
   jobs: Ubuntu 26.04 with GCC 15.2.0 and macOS with AppleClang 21, each as a Release and
   as a sanitizer build. Each job shows 197 of 197 must-pass unit tests, the 14 seeded
   depth tests passing, and `655 passed` for the black-box tests, which is their first run
   on Linux. The outcome of every step and the result lines of the logs are kept as
   `ci-results-pr2.txt`, written by the orchestrator from `gh run view`.
   Review round 4 (handoff 16): `CHANGES_REQUESTED`. With round 1 that is the second failed
   review round of this ticket; rule 6 of the workflow stops at three.
   The blocking issue. Section 7.5 of `design.md` fixes the note of AC-40 in `docs/PLAN.md`
   word for word, under the owner's dated name. The developer's commit `df2cc85` (handoff
   13) had changed its last sentence to say that a coding agent wrote the two methods. The
   sentence was true, but it stood in the owner's note. The orchestrator's check after
   handoff 13 compared files and method bodies and did not catch it. The reviewer offered
   two ways out. The one that needs no change to the approved spec was taken (handoff 17,
   `docs/DECISIONS.md`, entry 67): the note is restored, and a paragraph of its own below
   it, marked as added by a coding agent on 2026-12-28, says what happened since. The
   orchestrator compared the restored note with the block quote of `design.md` by script:
   seven lines, equal line for line.
   AC-39 and AC-40, which note 15 did not name. AC-39 says that no agent of the ticket
   workflow writes or changes a method body under `src/engine`. Since `ca5f111` that is not
   met as written, and cannot be while these bodies stand: the owner's instruction
   ("Approvals") overrides it. The rest of AC-39 holds: levels go in through `add()` and
   come out through `depth()`, and nothing stands in for either. AC-40 holds again after
   handoff 17. Neither the ticket nor the spec was edited.
   The reviewer's other notes, and what was done.
   (1) Statements overtaken by the CI run ("no run was made on Linux", "on macOS"):
   handoffs 17 and 18.
   (2) The comment in `src/engine/order_book.cpp` that a call that throws leaves the book
   as it was: made exact in handoff 17. It holds for the six checks that end in
   `NotImplemented`, not for an allocation failure during the insertion.
   (3) Two errors in the orchestrator's records: note 15 and `test-results-2.txt` said
   `cancel()` throws "two lines above" line 28 of `test_cancel.cpp`; it throws at line 18
   or 23. Both are corrected in place. And note 15 pointed to a next note for the CI
   result, which is this one.
   (4) Two things the reviewer could not check, run by the orchestrator on macOS:
   `./build/bin/unit_tests "[no-such-tag-xyz]"` exits with status 2, so the CI step for the
   seeded depth tests cannot pass by matching no test; `./build/bin/bench` with its default
   workload still exits with status 1 and prints "No results: the matching engine is not
   implemented yet."
   (5) Left for the owner, nothing done: `depth()` lists every price in the two maps, which
   is right while nothing empties a level, so if `cancel()` and matching are built on the
   provisional members they must erase a level they empty; the sum of a level's quantities
   is unchecked 64-bit arithmetic, as everywhere in `src/common/fixed_point.hpp`, and a
   bound belongs to the owner's validation; a bench workload without a crossing order would
   now print timings that measure no matching; `docs/COMPATIBILITY.md` still defines the
   status `waiting`, which no row uses; the counts in `docs/PLAN.md`, `docs/DECISIONS.md`
   and the CI comment ("14", "one test case passes") go stale as the engine is written; the
   CI step pins the three Python packages but not what they depend on; the reviewer's
   definition says the `[engine]` tests fail on `NotImplemented` only, and two of 118
   assertions now fail otherwise (note 15).
   (6) The reviewer notes that the owner's instruction names commit and push and no merge.
   The orchestrator does not merge pull request 2 into `main` without the owner's word.
   Test round after handoffs 17 and 18, run by the orchestrator on macOS at `bd760bb`. Both
   builds clean with `-Werror`; must-pass unit tests 197 of 197 in both; the 14 seeded
   depth tests pass in both (1391 assertions); the engine specification 1 passed and 44
   failed of 45, 118 failed assertions; label `feedspec` 101 of 101 failing; every tracked
   source file clean under `clang-format`; black-box tests 655 passed of 655 against the
   Release build and against the sanitizer build.
   Next: the fix goes back to the reviewer (round 5). Its answer, and the CI run of the
   commit that adds this note, are in note 17.
17. 2026-12-28: review round 5, and what the CI runs show. Times are UTC.
   CI. Run 52367457891, on pull request 2 at `10a7a68`, passed in all four jobs with the
   counts of the run in note 16: 197 of 197 must-pass unit tests, the 14 seeded depth
   tests, `655 passed` for the black-box tests.
   Review round 5 (handoff 19): `APPROVE`, no blocking issue. AC-40 holds again.
   What the two CI runs show, which note 16 left out and `review-4.md` and `review-5.md`
   list. The tests written for these criteria now pass on macOS and on Ubuntu: AC-1 to
   AC-17, AC-21, AC-23, AC-26 to AC-29, AC-32, AC-33, AC-37, AC-41, AC-43, AC-44, and the
   seeded instances of AC-24. AC-29, the same strings on both platforms, is shown for the
   first time. AC-34 is still unproven: the tests pass with the loopback guard active, but
   no run with the network off is shown. Not met as written, by the owner's instruction:
   AC-39 (note 16), and the last clause of AC-31, that no engine specification test passes
   because of code the owner did not write. One does since `ca5f111`: "depth lists levels
   best first and stops at the requested count".
   For the owner, not asked yet. AC-36 says no measured result is added, and `CLAUDE.md`
   keeps measured results out of the README and the docs until the owner has measured
   them. `docs/COMPATIBILITY.md` (lines 110 to 112 and 125) now carries dated pass reports
   with a CI run number and the count `655 passed`, and the two READMEs of the black-box
   tests say that the first CI run passed. The reviewer has read a pass report as a test
   outcome and not a measurement in every round. Whether the owner reads it so is open.
   Records. Row 16 pointed to note 15 for how the reviewer ran; the row now says it. The
   test round at `bd760bb` (note 16) had no output file. It was run again at `10a7a68`,
   which differs from `bd760bb` in records only, and is kept as `test-results-3.txt`,
   together with the two checks of note 16, point (4). The reviewer corrects its own
   round-4 text: where `review-4.md` says "six throws", the method has seven `throw`
   statements in six checks. The file stays as it was returned.
   No sixth review round (`docs/DECISIONS.md`, entry 68): the commit that adds this note
   changes records only, which are this log, `review-5.md`, `test-results-3.txt` and
   `DECISIONS.md`. Its message carries `[skip ci]`, so no CI run is spent on it; the last
   run on code is the one above.
   State. `ticket/0001-depth` is pushed and pull request 2 is open. It is not merged: the
   owner's instruction names commit and push, and a merge into `main` waits for the owner's
   word.
18. 2026-12-28, about 20:17 UTC: the merge. The owner answered the orchestrator's question
   about pull request 2 with "merge pr 2 aswell" ("Approvals"). The orchestrator merges
   `ticket/0001-depth`, at the commit that adds this note, into `main` with a merge commit
   made locally and no fast-forward, as for pull request 1 (`docs/DECISIONS.md`, entry 65),
   and pushes `main`. The commit that adds this note changes this log only and carries
   `[skip ci]`; the push of `main` starts a CI run on the merge commit. The id of the merge
   commit and the result of that run are in git and on GitHub, not in this log, which is
   merged with them.
