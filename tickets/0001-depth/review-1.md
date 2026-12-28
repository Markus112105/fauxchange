# Ticket 0001-depth: review, round 1

The reviewer's answer, word for word, as it returned it to the orchestrator on 2026-12-28.
It reviewed branch `ticket/0001-depth` at commit `a0a4c5c`. The diff and the test results it
was given were written by the orchestrator outside the repository; the test results are
kept as `test-results.txt` in this directory. Paths in the text are as the reviewer wrote them.

---

VERDICT: CHANGES_REQUESTED

One blocking issue, and it is procedural: the spec was amended after approval and the amendment has no approval from the owner. I found no blocking issue in the code, the tests or the docs. 29 criteria are unproven because they wait for the owner's `OrderBook::add()` and `OrderBook::depth()`; the ticket is not done.

Blocking issues
1. /Users/markus/code/projects/fauxchange/tickets/0001-depth/design.md:7: the spec was changed after the owner approved it, and the owner has not approved the change. U-18 was added by commit 2c0ee86, after both merges of round 1 (reflog of `ticket/0001-depth`). The other places are design.md:504, :1197, :1458, :1469 and /Users/markus/code/projects/fauxchange/tickets/0001-depth/openapi.yaml:345. /Users/markus/code/projects/fauxchange/tickets/0001-depth/log.md:144-147 and /Users/markus/code/projects/fauxchange/docs/DECISIONS.md:140 record that the orchestrator "did not go back to the owner first". This breaks reviewer check 5 (ticket and spec unchanged since approval) and `CLAUDE.md`, ticket workflow rule 1 (architect, then the owner's approval). An orchestrator's decision is not the owner's approval, and it is not mine to waive.
   - **What it changes:** nothing in behavior. In diff-tickets.patch, design.md is +8/−3 and openapi.yaml +2/−1, all of it U-18 text. Row 5.2 already said `007` is read as 7 when the owner approved. The content is right: architecture rule 7 needs the mark.
   - **Remedy:** the owner's decision, with no agent rework. Do not close this by reverting, which would leave an unverified behavior unmarked. If the owner approves the spec as it stands at a0a4c5c, the issue is closed with no file changed, and nothing else in this review needs redoing.
   Owner: architect (this goes back to the project owner)

Notes (not blocking)
- /private/tmp/claude-501/s/443704912906/scratchpad/fake/fake_fauxchange.py:195: the tester's stand-in server, which I read in full. It answers a depth request by slicing level lists precomputed by the tests' own `depth_spec` (`book.bids[:limit]`). It has no `add()`, no matching, no sorting and no summing. It is not in the diff, and nothing in the repository refers to it except log.md:111. No expected value and no result in test-results.txt comes from it. AC-39 speaks of "the change", and this is not in the change. Whether a scratch test double falls under "do not work around missing owner code with a substitute" is the owner's to say.
- Question 6, filing of tests for spec rules that have no criterion: acceptable. Design 4.1 E-1, 5.1, 5.5 and 6.3 have no criterion of their own, each such test names the criterion that depends on the rule plus the spec section, and every criterion has separate tests of the criterion proper. I did not count any of them as proof of a criterion.
  - The wording is uneven. /Users/markus/code/projects/fauxchange/tests/conformance/test_depth_startup.py:139, :170, :196, :219, :242 say "not the criterion itself".
  - /Users/markus/code/projects/fauxchange/tests/conformance/test_depth_startup.py:105, /Users/markus/code/projects/fauxchange/tests/conformance/test_depth_query_string.py:86, :99, :111, :124, :136, :146 and /Users/markus/code/projects/fauxchange/tests/conformance/test_depth_repeatable.py:225, :287 say only "AC-n (design 5.x)".
  - test_depth_query_string.py:135 files the -1101 duplicate test under AC-24, but AC-24 lists only the errors of AC-13 to AC-22 and AC-25, so E-1 is in no criterion.
  - Tests such as `test_ac41_seed_outside_its_form_or_range_is_a_config_error` pass today while AC-41 waits, so a reader scanning names can miscount. The convention belongs in design 6.8 or `.claude/agents/qa.md`. Owner: architect, for the project owner.
- Question 7, the developer's own calls:
  - (a) /Users/markus/code/projects/fauxchange/docs/PLAN.md:66-71, :254-259, :288-293 repeat all four AC-45 statements. That is what design 7.5 asks of each passage; verbose, correct.
  - (b) /Users/markus/code/projects/fauxchange/docs/DESIGN.md:338-339 and /Users/markus/code/projects/fauxchange/README.md:106-108 are outside 7.5's list. Both are true, and AC-36 needs them. Acceptable.
  - (c) /Users/markus/code/projects/fauxchange/src/api/books.cpp:38-43 (design 5.5, last row) has no test at any level. A unit test would need a fake book, which 7.3 rules out, and no black-box test can provoke it. Read: it names the symbol and the order number and ends in the `catch` at /Users/markus/code/projects/fauxchange/src/main.cpp:97-99 with status 1. The pure helper `is_accepted_alone` is tested. Acceptable, and that row stays proven by reading only.
  - (d) /Users/markus/code/projects/fauxchange/src/common/config.cpp:90-93 accepts `"seed": -0` as seed 0. Design 6.3 is silent on a sign, and -0 is not "below 0". Untested. For `last_update_id` it is rejected by the range.
  - (e) /Users/markus/code/projects/fauxchange/src/api/seed_orders.cpp:12, :27, :34 add three pure functions beyond the 7.1 sketch. 7.1 calls its names a sketch; the router does not use them, and none calls `OrderBook`. Acceptable.
  - (f) The `[engine]` tag is not the developer's call: design 7.3 prescribes it. The consequence is the next note.
- /Users/markus/code/projects/fauxchange/.github/workflows/ci.yml:69-71: once `add()` and `depth()` exist, the 14 `[depth][engine]` tests can pass but still sit in the step that is allowed to fail, until the whole engine is done. The workflow has no pytest step, so no black-box test runs in CI. For the owner.
- /Users/markus/code/projects/fauxchange/tests/compat/test_depth_ccxt.py:45 and /Users/markus/code/projects/fauxchange/tests/compat/test_depth_python_binance.py:32: the plain command `pytest tests/compat -v`, as in `CLAUDE.md` "Build and test" and /Users/markus/code/projects/fauxchange/docs/DESIGN.md:348, now reports 4 failures until the engine exists. README.md:180-182 and /Users/markus/code/projects/fauxchange/tests/compat/README.md:24-34 say so; `CLAUDE.md` does not, and only the owner edits it.
- /Users/markus/code/projects/fauxchange/tests/unit/api/test_depth_seeded.cpp:86-95: the expected full level lists in the waiting unit tests come from the implementation's own `seed_orders()`. That function is checked against all 127 rows of design 6.5 in test_seed_orders.cpp, and the black-box tests use an independent Python procedure, so I do not read it as a bent test. The file says it openly at lines 11-14.
- /Users/markus/code/projects/fauxchange/src/common/config.cpp:84-86: an integer too large for 64 bits gets "expected an integer, written without a fraction or an exponent", not the range message. Design 5.5 says only "config error", and the field is named.
- /Users/markus/code/projects/fauxchange/src/api/rest/router.cpp:232: `last_update_id.value()` would throw on a hand-built `Books` that has a book and no id. `make_books` always sets it (books.cpp:27), so it cannot happen on the server.
- /Users/markus/code/projects/fauxchange/docs/DECISIONS.md:141: entry 59 (the orchestrator's) carries test counts (14 and 360). They are counts, not a benchmark or a match rate, and they will go stale. The owner may want to judge it against "no measured result".
- /Users/markus/code/projects/fauxchange/docs/DECISIONS.md:139 and log.md:94-96, :147-150: spec gaps settled without the owner. Which field a config error names for a missing or extra member of `seeded_books` is one; the code gives `seeded_books.seed: missing` and `seeded_books: unknown key`, and the tests accept either. The architect's four doubtful points are the others. No test depends on a choice. Owner: architect, for the project owner's information.
- /Users/markus/code/projects/fauxchange/tests/compat/conftest.py:119-122: `tests/compat` now imports `depth_spec` from `tests/conformance` through `sys.path`. It works, and it ties the two directories together.

Unproven criteria
- AC-1 to AC-12, AC-23, AC-26, AC-27, AC-28, AC-32, AC-33, AC-37, AC-41, AC-43: wait for the owner's `OrderBook::add()` and `OrderBook::depth()`. Every test of them fails at server start on `NotImplemented` and for no other reason.
- AC-13, AC-44: the same. Today's passing tests show only that a limit above the maximum is not refused as a limit (design 6.7).
- AC-14 to AC-17, AC-21: the criterion proper, sent with a seeded symbol, waits. The same errors are shown today on N0 and N1 as extra evidence only.
- AC-29: waits, and nothing was run on Linux. The criterion needs both platforms.
- AC-34: the guard passes and the server opens no outbound connection by my reading. No run with the network off is in the output, and the criterion is met in full only when the waiting tests pass.
- AC-24: shown for all six error bodies observable today (E-1 to E-5 on N0 and N1, E-6 on N1). Its instances on a seeded server wait with AC-14 to AC-17 and AC-21.
- AC-39: the structure is shown on the diff. "Read through the owner's `depth()` as the owner wrote it" can only be observed once it exists.

Checked
- **Inputs read in full:** ticket.md, design.md, openapi.yaml, log.md, the five diffs, changed-files.txt and test-results.txt. In the checkout I read every changed file under `src`, `src/engine/order_book.*`, `types.hpp` and `not_implemented.hpp`, `ci.yml`, both test READMEs and the doc passages cited here.
- **Q1, criteria shown today** (285 conformance and 10 compat tests passed with `-m "not waits_for_engine"`):
  - AC-18: `test_ac18_no_symbol_gets_minus_1102`.
  - AC-19: `test_ac19_empty_symbol_gets_minus_1102`.
  - AC-20: `test_ac20_unknown_symbol_gets_minus_1121`.
  - AC-22: `test_ac22_symbol_with_a_hyphen_or_a_slash_gets_minus_1121`.
  - AC-24 (observable part): `test_ac24_form_of_the_error_responses_that_need_no_book` and `..._for_a_symbol_without_a_book`.
  - AC-25: `test_ac25_no_symbol_and_limit_zero_gets_one_error_the_missing_symbol`.
  - AC-30: `test_ac30_other_methods_get_405_and_allow_get`.
  - AC-31: `test_ac31_ping_is_answered_as_before`, `test_ac31_time_is_answered_as_before` and `test_ac31_paths_near_the_new_one_are_still_unknown_paths`; also 197 of 197 must-pass unit tests, and the existing compat files are not in the changed list (`conftest.py` is +101/−0).
  - AC-42: `test_ac42_configured_symbol_without_a_seed_gets_minus_1112`.
  - In failed2.txt only the `input-A` parameters of these tests fail.
- **Q1, criteria met by my reading:** AC-35, AC-36, AC-38, AC-40, AC-45, AC-46 (details under Q3).
- **Q1, waiting tests:** junit2.xml has 655 tests, 360 failures, 0 errors, 0 skipped. All 360 failure texts contain "OrderBook::add is not implemented yet"; none contains `AssertionError`, `OrderBook::depth`, a refused connection or a port in use. The 14 `[depth][engine]` unit tests fail the same way. A grep of the test sources finds no skip, no xfail and no assertion that `NotImplemented` is thrown.
- **Q1, tests behind each waiting criterion:**
  - AC-1 to AC-9: `test_depth_snapshot.py`, the whole module.
  - AC-10 to AC-17, AC-43, AC-44: `test_depth_limit.py`.
  - AC-21, AC-23: `test_depth_symbol.py`.
  - AC-26: `test_depth_errors.py`.
  - AC-27, AC-28, AC-29, AC-41: `test_depth_repeatable.py`.
  - AC-37: `test_depth_startup.py`.
  - AC-32, AC-33: the two compat files.
- **Q2, owner-written code and AC-39:**
  - No file under `src/engine`, `src/replay`, `src/feed`, `src/viewer`, `tests/unit/engine` or `tests/unit/feed` is in changed-files.txt, and every body in order_book.cpp still throws.
  - Levels are held only in `engine::OrderBook` (books.hpp:45). The seed order vector is local to the loop (books.cpp:34-35).
  - `make_books` calls only `add()` and `depth(1)`. The router calls only `depth()` (router.cpp:230) and does no sorting, cutting, summing or padding. There is no try/catch and no fallback.
  - No unit test builds a fake book. The one literal `DepthSnapshot` is input to the pure formatter, which design 7.3 allows.
  - The config loader rejects duplicate symbols (config.cpp:197-199), so `try_emplace` never reuses a book.
- **Q3, reader-only criteria:**
  - AC-40: PLAN.md:261-267 is word for word design 7.5 and points 1 to 4 of ticket.md:587-595. It sits after the work items and before "Done when", and the Phase 2 box at :244 is unticked.
  - AC-45: the four statements are in /Users/markus/code/projects/fauxchange/tests/conformance/README.md:3-14 and :89-101, PLAN.md (three passages), DESIGN.md:94, :100-103, :349-350 and /Users/markus/code/projects/fauxchange/docs/COMPATIBILITY.md:360-377. A grep for "conformance" finds no passage that says otherwise, no Testnet subdirectory exists or is named, and the HTTP 451 record stays.
  - AC-35, AC-46: no file under `tests/fixtures` changed. The fixture holds 12 snapshot records. One test uses it for keys and types only and names its source.
  - AC-36: the depth row, the status `waiting`, the six error rows, the README and the start-up message (main.cpp:81-92) are true. No benchmark or match rate was added.
  - AC-38: only `M` and `A` entries, no new dependency, and interface changes only where 7.1 and 7.2 say.
- **Q4, code against spec:** no disagreement found.
  - Order of checks: router.cpp:199-232 is design 4.2 step for step.
  - Error bodies: the six at router.cpp:57-74 match 4.1 character for character, all sent with status 400 and the JSON Content-Type.
  - Query string: depth.cpp:41-79 is rules 1 to 4 of 5.1, splitting before decoding.
  - Limit: depth.cpp:81-101 is 5.2 with no overflow path.
  - Bytes: `depth_body` writes compact text in the order `lastUpdateId`, `bids`, `asks`, with 8 decimals from `format_decimal`.
  - Config: config.cpp:162-171 and :222-236 are 6.3 and 5.5 with the contract's field names.
  - Generating procedure: seed_orders.cpp is 6.4; the largest product is about 2.02e18, below 2^63.
  - Where the spec is silent and the code chose: `-0`; the message for integers too large for 64 bits; which field a missing or extra member names; `+` stays `+` (5.1 leaves it open); a piece with an empty name is ignored; no handling if `depth()` throws while serving (7.1 leaves it undefined).
- **Q5, UNVERIFIED:** all of U-1 to U-18 are marked at the code (24 marks in depth.hpp, depth.cpp, router.cpp, config.hpp and config.cpp) and listed as items 14 to 31 of COMPATIBILITY.md, each naming the code.
- **Q6, black-box tests:** expected values come from `depth_spec.py` (an independent Python version of 6.4) and `depth_spec_tables.py` (the 6.5 rows, compared with design.md on every run). None comes from a server.
- **Q8, project rules:**
  - `fauxchange_engine`'s link line is untouched (/Users/markus/code/projects/fauxchange/src/CMakeLists.txt:16-20).
  - No `float` or `double` in the new code.
  - No host is hard-coded. The one literal exchange host in the tests is inside the guard test, which raises before resolving.
  - The server code has no resolver or connect call.
  - No credentials. Nothing about getting around a regional block.
  - Phase rule: covered by the owner's recorded exception (PLAN.md:261-267).
- **Ownership:** the dev worktree holds no QA file and no marker text under `tests/compat` or `tests/conformance`. The qa worktree has no change under `src`, `tests/unit`, `config` or `docs`. ticket.md is not in the changed list.
- **Test results on macOS at a0a4c5c:** Release and sanitizer builds with `-Werror` exit 0. Must-pass 197 of 197 in both. `engine` 59 of 59 and `feedspec` 101 of 101 fail on `NotImplemented` as before. clang-format is clean.

Not checked
- Anything on Linux or with GCC. The new C++ has only been compiled by Apple clang, so `-Werror` on Linux and AC-29 are open.
- A run with the network switched off (AC-34).
- How the 374 waiting tests behave once the owner's methods exist. Their test logic has never executed past server start-up against the real server.
- The architect's quotations from the official docs, and whether the docs still read that way. I have no network tool.
- Per-commit file lists and authorship. All commits carry one git identity and I cannot run git; ownership rests on the worktree contents as found on disk, the reflogs and the combined diff.
- That the venv has exactly the pinned ccxt 4.5.97 and python-binance 1.0.38.
- That the worktrees and the checkout were clean and at the stated commits, beyond what the files show.
