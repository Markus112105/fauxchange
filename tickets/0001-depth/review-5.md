# Ticket 0001-depth: review, round 5

The reviewer's answer, word for word, as it returned it to the orchestrator on 2026-12-28.
It reviewed branch `ticket/0001-depth` at commit `10a7a68`: the three commits made after
round 4 (`review-4.md`, at `95c0d6b`), which fix that round's blocking issue. It was the
agent of round 4, resumed, and so a general-purpose agent told to follow
`.claude/agents/reviewer.md` and to keep to its tools. The diff and the CI results it was
given were written by the orchestrator outside the repository. What was done about its notes
is in `log.md`, note 17.

---

APPROVE

The blocking issue of round 4 is closed and AC-40 holds again. The three commits change no line of code, no test and no `UNVERIFIED` mark, and I found nothing in them that is new and wrong. One note below is a miss of my own in round 4 (AC-31).

Blocking issues

None.

Notes (not blocking)

For the owner:
- tickets/0001-depth/ticket.md:343-345 (AC-31, last clause): no engine specification test "passes because of code the owner did not write". One does since `ca5f111` ("depth lists levels best first and stops at the requested count"), at the owner's request. It stands as AC-39 does: not met as written, overridden by the owner's instruction. I did not name it in round 4, and tickets/0001-depth/log.md:374-379 names AC-39 and AC-40 only.
- tickets/0001-depth/ticket.md:372 (AC-36, "No measured result is added"): docs/COMPATIBILITY.md:110-112 and :125 now carry a CI run number and the count `655 passed`. Round 4 put dated pass reports in a README and in docs to the owner. log.md:395-405 leaves that note out of its list, and `bd760bb` adds to it. I still read a pass report as a test outcome and not a measurement, as in every round. The owner has not been asked.

Records, short:
- tickets/0001-depth/log.md:355-415 (note 16) does not say which criteria the CI run moved, or that AC-34 is still unproven. That is in tickets/0001-depth/review-4.md:60-68 only.
- tickets/0001-depth/log.md:24: row 16 points to note 15 for how the reviewer ran. Note 15 speaks of handoffs 13 to 15. tickets/0001-depth/review-4.md:6-7 has it.
- tickets/0001-depth/log.md:408-413: the test round at `bd760bb` has no output file, unlike the two before it, so it is claimed, not shown. CI run 52367457891 shows the same counts at `10a7a68` in all four jobs.
- tickets/0001-depth/log.md:414-415 points to a note 17 that does not exist yet.

A correction to my own round-4 text:
- tickets/0001-depth/review-4.md:45 and :76 say "six throws". The method has seven `throw` statements in six checks; the crossing check has one per side (src/engine/order_book.cpp:71, :76). The new comment's "six checks" (:30-31) and log.md:383-385 have it right.

Unproven criteria

- AC-40: holds again (Checked, point 1).
- AC-34: still unproven, as in round 4. The 655 tests pass with the loopback guard active, but no run with the network off is shown.
- AC-39 and the last clause of AC-31: not met as written, by the owner's instruction.
- The 29 criteria shown in round 4 stay shown: `655 passed` again in all four jobs at `10a7a68`.

Checked

By reading, in the checkout and in the whole patch (509 lines):

1. The blocking issue.
   - docs/PLAN.md:287-293 against tickets/0001-depth/design.md:1120-1126: seven lines, equal line for line, ending "which the owner writes." Nothing is added to the note.
   - The note stands directly after the list of work items and before "Done when", as design.md:1117-1118 asks.
   - docs/PLAN.md:295-301 is a paragraph of its own after a blank line. Its heading says who added it, when, and that it is not part of the note.
   - Its statements agree with the records: the owner's request of 2026-12-28 (log.md:37), an agent wrote that part of the engine and no other (round 4), and the three places it names exist (docs/PLAN.md:246, log.md note 15, docs/DECISIONS.md:148).
   - AC-40 holds again. This rests on reading the paragraph as outside the note, which its heading states and which was remedy (a) of round 4.

2. The rest of the three commits.
   - Tester, `998b47b`: five files, text only.
     - tests/compat/README.md:31-34, tests/conformance/README.md:80-84, tests/compat/conftest.py:131-134, tests/conformance/conftest.py:25-28, tests/conformance/test_depth_repeatable.py:8-9.
     - Each says CI runs the black-box tests on Linux and macOS and that the first such run passed. That agrees with .github/workflows/ci.yml:3-6 and :70-74 and with tickets/0001-depth/ci-results-pr2.txt:64-104.
     - The conftest changes are inside the marker description strings. The fifth is the module docstring.
   - docs/COMPATIBILITY.md:108-116 and :125: the run number, the four jobs, the compilers and `655 passed` per job agree with ci-results-pr2.txt. Both `UNVERIFIED` statements are kept (:115-116, :125).
   - src/engine/order_book.cpp:28-35: comment only. The code below it is as in round 4, four lines lower. The comment is true: six checks, and the `std::bad_alloc` cases it lists match :83-92 (the id, the level, the order, the result).
   - The ticket, the spec and `ci.yml` are not in the patch.
   - tickets/0001-depth/review-4.md:14-111 against the answer I returned: read side by side, no difference found. Its header (:3-10) is accurate.
   - tickets/0001-depth/ci-results-pr2.txt against the CI results file I read in round 4: 104 lines, read side by side, the same.

3. The records.
   - Rows 16 to 18 (log.md:24-26), note 16 (:355-415), the corrected sentence of note 15 (:326-329), tickets/0001-depth/test-results-2.txt:33-36 and docs/DECISIONS.md:149 agree with the diff and the evidence, apart from the notes above. Both corrections say in place that they were corrected.
   - Note 16's list of my round-4 notes (:395-407) misreports none. It omits the one named above.
   - The two runs of note 16 (:390-394): I cannot run them. Reading the sources agrees with both; that the commands were run with these results I take as claimed.
     - Catch2: cmake/Dependencies.cmake:51-54 pins v3.16.1 by hash. In the fetched copy of the local build tree (untracked), build/_deps/catch2-src/src/catch2/catch_session.cpp:421-424 returns `NoTestsRunExitCode` when no test case ran, and catch_session.hpp:21 sets it to 2. Line 26 there sets 42 for failed tests, the exit code of the two specification steps.
     - bench: bench/bench_main.cpp:245-248 prints that message and returns 1 on `NotImplemented`. The default workload is 100,000 random GTC limit orders on both sides of one price band (:52, :88-108), so an order that crosses is certain.

From the evidence files:
- /private/tmp/claude-501/s/724374776230/scratchpad/review5/ci-results.txt, in full: run 52367457891 at `10a7a68`, all four jobs and every step succeeded; each job shows 197 of 197, 1391 assertions in 14 test cases, `655 passed`, and for `[engine]` 44 failed of 59 with 118 failed assertions.
- /private/tmp/claude-501/s/724374776230/scratchpad/review5/ci-raw.log, in part: :111 (the run checked out the merge of `10a7a68` into `ca653fa`) and :2236-2295 (`655 passed` in the Linux Release job at :2253, with the same three deprecation warnings as before, so both markers still register).
- /private/tmp/claude-501/s/724374776230/scratchpad/review5/files-changed.txt and /private/tmp/claude-501/s/724374776230/scratchpad/review5/files-per-commit.txt: 13 files, in the three commits as described.

Not checked

- Nothing was built or run.
- The comparisons above (the note, review-4.md, ci-results-pr2.txt) were made by reading, not by a tool. The orchestrator's script comparison (log.md:372-373) is claimed; my reading agrees with it.
- That the patch is the complete diff of `95c0d6b..10a7a68` and that the checkout is clean. I cannot run git.
- ci-raw.log outside the lines named: the other three jobs' test sections and the pip output.
- That the Catch2 copy in the build tree is the pinned version, and that `unit_tests` uses Catch2's own `main`.
- In rows 16 to 18: times, durations, tokens, tool uses, retries, "It built nothing and ran no test", and the tester's runs on macOS.
- The black-box test files beyond the changed lines. README.md and docs/DESIGN.md were not re-read this round.
- Any repository-wide search. Grep and Glob were not offered, so I used Read only. Other passages that still say "on macOS" or "no run on Linux" may exist.
- The owner's instruction itself. I see only the records.
- Anything under `.worktrees/`, as instructed.
