# Ticket 0001-depth: review, round 4

The reviewer's answer, word for word, as it returned it to the orchestrator on 2026-12-28.
It reviewed branch `ticket/0001-depth` at commit `95c0d6b`: the six commits made after the
merge into `main` at `ca653fa` (rounds 1 to 3 are `review-1.md` to `review-3.md`), in which
`OrderBook::add()` and `OrderBook::depth()` were written at the owner's request. It ran as a
general-purpose agent told to follow `.claude/agents/reviewer.md` and to keep to its tools.
The diff and the CI results it was given were written by the orchestrator outside the
repository; the CI results file it names is kept here as `ci-results-pr2.txt`. What was done
about the blocking issue and the notes is in `log.md`, note 16.

---

CHANGES_REQUESTED

One blocking issue, and it is a sentence in a document. The code needs no change: `add()` and `depth()` are correct for what they claim, the narrow scope was kept, no test was changed, and the two new CI steps passed on Linux and macOS.

Blocking issues

1. docs/PLAN.md:292-295: the note of AC-40 was reworded by an agent.
   - Breaks AC-40 (tickets/0001-depth/ticket.md:395-400: the note "says nothing that section 7 does not record under Q-1 and Q-2") and tickets/0001-depth/design.md:1117-1126 ("This text, word for word, and nothing added to it").
   - The note is headed "(owner, 2026-12-27)". Its approved ending was "which the owner writes." It now ends "Both were the owner's to write; on 2026-12-28 the owner asked for them, and a coding agent wrote that part of the engine and no other (see Phase 1)."
   - The new sentence agrees with the records, and the old ending had become false. The fault is where it stands: an agent's words under the owner's dated name, in a text the approved spec fixes word for word. Round 1 found it word for word. No record I read names the rewording. It is the same kind of issue as round 1's (U-18).
   - What must change, one of:
     - (a) Restore the approved ending and state the 2026-12-28 fact in a dated paragraph of its own directly below the note. The old ending then stands as the record of 2026-12-27, corrected by the next paragraph.
     - (b) Keep the new wording on the owner's word, recorded under "Approvals". A dated correction of design.md 7.5 and of the ticket's record under Q-1 would then make spec and file agree.
   - Owner: backend-dev for (a); architect and product-manager, with the owner's approval, for (b).

Notes (not blocking)

For the owner:
- tickets/0001-depth/ticket.md:392-393 (AC-39): "No agent of the ticket workflow writes or changes a method body under `src/engine`" is no longer met and cannot be while these bodies stand. The owner's instruction overrides it (tickets/0001-depth/log.md:34). log.md:306-308 says the ticket records the earlier decision, but names neither AC-39 nor the PLAN note.
- The instruction asks for commit and push. It does not mention a merge into `main` (CLAUDE.md, workflow rule 8).
- src/engine/order_book.cpp:113-125: `depth()` lists every key of the two maps. That is correct today because nothing empties a level. If `cancel()` and matching are later built on these provisional members, emptied levels must be erased, or `depth()` shows a level with quantity 0. "`depth()` is complete" (docs/PLAN.md:250) holds on that condition.
- src/engine/order_book.cpp:17-23: the per-level sum is unchecked 64-bit arithmetic, as src/common/fixed_point.hpp does everywhere. Resting quantity above 2^63-1 raw units at one price overflows, which is undefined behavior. A seeded book cannot reach it (one order per level). A bound belongs to the owner's validation.
- bench/bench_main.cpp:13-15 and docs/PLAN.md:52 say the bench reports the engine as unimplemented and exits 1. By reading, not run: that still holds for the default workload, but a workload with no crossing order (one order, for example) now completes and prints timings. Such numbers measure no matching.
- tests/unit/engine/test_cancel.cpp:28 is a literal exception to my definition's "fail on `NotImplemented` only" (two of 118 assertions). See "Checked", point 3. Only the owner edits that definition.

Statements overtaken by the CI run on this same commit (true when committed):
- tests/conformance/README.md:80-81 and tests/compat/README.md:31-32 ("no run was made on Linux"); tests/conformance/conftest.py:25 and tests/compat/conftest.py:131 ("run on macOS"). Owner of the update: qa.
- docs/COMPATIBILITY.md:108-109 and :120 ("passed ... on macOS on 2026-12-28"). Owner of the update: backend-dev.
- These are dated pass reports in a README and in docs. I do not read a pass report as a "measured result" under CLAUDE.md's convention; the owner may read it otherwise.

Smaller:
- src/engine/order_book.cpp:30-31: "a call that throws leaves the book as it was" is true of the six `NotImplemented` throws. An allocation failure at :79-83 could leave the id recorded or an empty level.
- docs/COMPATIBILITY.md:25: the status `waiting` is still defined and no row uses it.
- .github/workflows/ci.yml:61, docs/DECISIONS.md:148, docs/PLAN.md:49 and :255: the counts ("14", "one test case passes") go stale as the engine is written.
- .github/workflows/ci.yml:73: the three packages are pinned, their dependencies are not, so the step can turn red without a change in the repository. The 14 tests also run a second time in the step at :89.

Records, wrong or short:
- tickets/0001-depth/log.md:323-324 and tickets/0001-depth/test-results-2.txt:33-34: "`cancel()` throws two lines above" is wrong. `cancel()` is at tests/unit/engine/test_cancel.cpp:18 and :23. Lines 26-27 are `best_bid()` and `best_ask()`. docs/PLAN.md:256-258 has it right.
- tickets/0001-depth/log.md:343-344: "the next note gives the result". There is no next note at `95c0d6b`; the CI result is not yet in the repository.
- Not checkable by me:
  - log.md:34 and docs/DECISIONS.md:148: that the owner was told of the narrow reading and offered more.
  - log.md:318-320: the tester's tool calls.
  - log.md:21-23: times, tokens, tool uses, "It ran no test", "655 collected before and after".
  - test-results-2.txt: summary lines only, so its results are claimed, not shown. CI shows the same counts independently.
- Everything else in rows 13 to 15, the last "Approvals" row, note 15 and entry 66 agrees with the diff and the evidence.

Unproven criteria

- Now shown, unproven in round 3: AC-1 to AC-17, AC-21, AC-23, AC-26 to AC-29, AC-32, AC-33, AC-37, AC-41, AC-43, AC-44, and the seeded instances of AC-24.
  - Basis: 655 of 655 black-box tests pass with none skipped, on macOS (test-results-2.txt:55-63) and in CI run 52357856163 on Ubuntu 26.04 with GCC 15.2 and on macOS with AppleClang 21, Release and sanitizer builds.
  - AC-29 is shown on both platforms for the first time.
  - "Shown" means the tests written for each criterion pass. I read those tests against the criteria in round 1 and did not re-read them now.
- AC-34: still unproven. No run with the network off is shown, and CI runners are online.
- AC-39: not met as written, by the owner's instruction (above). The rest of it holds: levels go in through `add()` and out through `depth()`, nothing stands in for either, and no other engine operation is used.
- AC-40: broken by blocking issue 1.

Checked

By reading, in the checkout at `95c0d6b`, plus the whole patch (966 lines):
1. The code (src/engine/order_book.cpp, order_book.hpp, types.hpp, events.hpp, src/common/fixed_point.hpp, src/api/books.cpp).
   - `add()`, accepted case: returns exactly `OrderAccepted` and rests the order behind earlier ones at its price (:79-88), as design.md:1268-1270 asks.
   - Crossing test: right on both sides, and equal prices cross (:64-74), as tests/unit/engine/test_matching.cpp:41 expects.
   - All six throws come before the first change (:38-74), so a refused order leaves nothing in the book or the id set.
   - `depth()` (:107-128): bids highest first, asks lowest first, quantities summed per price, limit per side. `max_levels` 0 gives two empty sides; a value above the book's size gives every level; nothing is reserved from it.
   - No clock, I/O, float, `std::hash` or unordered container. src/CMakeLists.txt:16-20 is not in the patch.
2. The scope.
   - `cancel()`, `best_bid()`, `best_ask()` and `state_hash()` still throw (:92-105, :130-133).
   - Nothing under `src/replay`, `src/feed`, `tests/unit/engine` or `tests/unit/feed` is in the patch.
   - Under `tests/` only comments, docstrings, marker descriptions and READMEs changed. No assertion, expected value, marker or skip changed.
   - Every unhandled case of `add()` throws `NotImplemented` and names the case.
   - The narrow reading is defensible: the rule says "exactly that", and too narrow costs a second request while too wide breaks the hard rule.
   - It is recorded at log.md:34 and :301-308, docs/DECISIONS.md:148, docs/PLAN.md:246-259 and src/engine/order_book.hpp:5-25.
3. tests/unit/engine/test_cancel.cpp:28.
   - The explanation is right in substance: `cancel()` throws inside a `CHECK`, the test goes on, the order still rests, and `depth()` reports it truthfully.
   - Leaving it is right. The test still fails because `cancel()` is unwritten. Changing the test or hiding the order would be wrong, and writing `cancel()` is out of scope.
4. Docs and comments: README.md, docs/PLAN.md, docs/DESIGN.md, docs/COMPATIBILITY.md, src/engine/README.md, both test READMEs and the changed comments.
   - True at `95c0d6b` apart from the blocking issue and the notes.
   - No `UNVERIFIED` mark is lost (docs/COMPATIBILITY.md:111, :120).
   - No benchmark figure or match rate was added.
5. .github/workflows/ci.yml:61-74: both steps are required (no `continue-on-error`), placed after the unit tests, with `permissions: contents: read` and no secret.
6. The engine specification, counted by me from its six test files: 45 cases, 1 passes, 118 failed assertions (32 `best_bid`, 30 `best_ask`, 19 crossing, 12 IOC or FOK, 9 `cancel`, 9 market, 5 `state_hash`, 2 others). That equals test-results-2.txt:21-34.

From the evidence files:
- /private/tmp/claude-501/s/724374776230/scratchpad/review4/ci-results.txt, in full. All four jobs succeeded, and each shows 197 of 197, "All tests passed (1391 assertions in 14 test cases)", "655 passed", and for `[engine]` 44 failed of 59 with 118 failed assertions.
- /private/tmp/claude-501/s/724374776230/scratchpad/review4/ci-raw.log, in part: the Linux sanitizer job at :952-1003 (both new steps, "655 passed" at :1003) and :1166-1296 (all 118 failure lines; every one is `NotImplemented` except test_cancel.cpp:28 twice, at :1185 and :1191; exit code 42 at :1296), part of the Linux Release job (:3850-3861), and the end of the macOS sanitizer job (:5000-5136, the same two lines).

Not checked

- Nothing was built or run. Every test result is from test-results-2.txt or the CI evidence.
- ci-raw.log outside the ranges above: the pip output (so not the installed versions), and the pytest and engine sections of the other jobs.
- That the patch is the complete diff of `ca653fa..95c0d6b` and that the checkout is clean. I cannot run git.
- The black-box test files beyond the changed lines; the 655 tests against their criteria (done in round 1, not repeated).
- Whether Catch2 fails a run in which `[depth][engine]` matches no test.
- The bench behavior (reasoned from the source, not run), `src/main.cpp`, `openapi.yaml`, and docs/DECISIONS.md outside entries 56 to 66.
- `backend-dev.md` and `qa.md`, so the line numbers log.md:347-349 gives for them.
- The owner's instruction and what the owner was told. I see only the records.
- Any repository-wide search. Grep and Glob were not offered in this session, so I used Read only. Other passages that still describe the earlier state may exist.
- Anything under `.worktrees/`, as instructed.
