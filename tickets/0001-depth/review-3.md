# Ticket 0001-depth: review, round 3

The reviewer's answer, word for word, as it returned it to the orchestrator on 2026-12-28.
It reviewed branch `ticket/0001-depth` at commit `20a8183`: what the orchestrator had
changed since round 2 (`review-2.md`, at `29540fa`), and the first CI run of the branch. It
ran as a general-purpose agent told to follow `.claude/agents/reviewer.md` and to keep to
its tools. The diff and the CI results it was given were written by the orchestrator outside
the repository. What was done about its notes, the first one above all, is in `log.md`,
note 14.

---

VERDICT: APPROVE

No blocking issue. The patch since round 2 touches seven files. None is under `src`, `tests` or `config`, none is the ticket or the spec, and no owner-written code was implemented or worked around. The ticket is still not done: 29 criteria are unproven until the owner's `OrderBook::add()` and `OrderBook::depth()` exist, and the CI run proves none of them. The decision to merge in that state is the owner's, and I do not judge it.

Three notes are for the owner personally: the old history was pushed before it was rewritten, the rewrite touched the text of the spec file, and a build gate was loosened for every target. The verdict also rests on a comparison of the old and new history that I could not repeat; see "Not checked".

Blocking issues
None.

Notes (not blocking)

For the owner, before the repository is made public (about publication, not the ticket):
- .git/logs/refs/remotes/origin/main:1-2 and .git/logs/refs/remotes/origin/ticket/0001-depth:1-2 (local, untracked): the history from before the rewrite was pushed to GitHub first.
  - Both branches were first pushed at about 16:02 UTC with heads from before the rewrite. The rewrite is at 16:14 UTC in the local reflogs, and the remote was force-updated at 16:15 UTC.
  - So the commits carrying the old address were on GitHub for about 12 minutes. As far as I know from GitHub's guidance on removing sensitive data (not checked this session), a forced push does not delete them: they can stay reachable by id until GitHub removes them on request.
  - If CI ran on that first push, as docs/PLAN.md:55-56 and docs/DECISIONS.md:146 say, its run record names an old commit.
  - tickets/0001-depth/log.md:211-220 gives the push and the rewrite in this order. docs/DECISIONS.md:145 does not say the old history had already been pushed.
  - Remedies are the owner's: a new repository pushed only from the rewritten history, or removal by GitHub Support plus deleting the workflow runs of the old commits.
  - I have no network tool and did not look at the remote. I name no old id here on purpose. The owner may prefer this note not to be in the published file.
  - The local reflogs under `.git/logs` also still carry the old address and ids. They are not pushed.

The spec and the rewrite:
- tickets/0001-depth/design.md:11: this line quotes a commit id, and log.md:216-218 says the rewrite replaced the ids quoted in `design.md`. The spec text is therefore no longer byte for byte what the owner approved.
  - docs/DECISIONS.md:145 records the renumbering as chosen without the owner.
  - I do not raise it as blocking. Round 1's issue was a statement added to the spec. This is the name of a commit replaced by the new name of the same commit, after a rewrite the owner asked for; no sentence of the spec says anything different.
  - If the owner reads it as a change to the spec, it falls under reviewer check 5 and the remedy is the owner's word, as in round 1.
  - I could not verify that an id is all that changed.

The two build changes:
- CMakeLists.txt:48-55 (`-Wno-error=maybe-uninitialized` for GCC): I agree with how both reports were read, with one refinement, and I would weigh the reach differently.
  - Report in Boost (ci-raw.log:560-575): the read is at Boost's `websocket/detail/mask.ipp:26`, the object is declared at Boost's `websocket/impl/stream_impl.hpp:916`, and every frame of the inlining chain is Beast's idle-ping path. No line of fauxchange is in it; the test server only names the stream type (tests/unit/feed/support/tls_test_server.hpp:79-80). In the Boost copy on this machine (not CI's 1.90), `write_ping` assigns `fh.key` under `if(fh.mask)` and reads it under the same condition. I read it as a false report.
  - Report in the test server (ci-raw.log:550-556): the use is at tests/unit/feed/support/tls_test_server.cpp:201, the closing brace of the loop body. GCC's note places the object at :193 column 95, the closing parenthesis of `acceptor_.async_accept(...)`. So it is the unnamed awaitable that call returns, destroyed at the end of the loop body in the coroutine code GCC generates. "The temporary the binding is initialized from" is closer than the comment's wording. Line 193 is the first statement of the loop body and nothing reaches 201 without it, so I find no object in the source that can be used uninitialized. Read as false, not proven, which is what entry 64 says.
  - The Debug sanitizer job prints neither (ci-raw.log:1828-1849), which fits a report made after inlining.
  - Reach: both reports come from one test-support file, but the option sits on `fauxchange_warnings`, which every target links, `fauxchange_engine` and `fauxchange_feed_core` included (src/CMakeLists.txt:18-20, :45-47). Under GCC a true report of this kind in the owner's future engine or book-sync code no longer stops CI. Putting the option on that one source file would give the same green run.
  - `CLAUDE.md:140-141` says the three warning groups "must stay clean" and CI builds with `-Werror`. With GCC 15.2 the Release build now prints two warnings. Relaxing that convention is the owner's call.
  - Not blocking for the ticket: no file of the ticket produces a diagnostic, the change is recorded as the owner's to reverse, and it is already on `main` (744f426).
- .github/workflows/ci.yml:51-54 (one compile per core): a sound change that alters no test step. The cause the comment gives (125 compiles, runner shut down) is from a run whose log I was not given.
- CLAUDE.md:98 and :113: the documented local commands still use a bare `--parallel`. If entry 64's cause is right, they have the same exposure with the Makefile generator. Only the owner edits `CLAUDE.md`.

Records that the files contradict or leave short:
- docs/DECISIONS.md:146: "CI runs for `main` only, so the fix had to be on `main` to be checked" is not what .github/workflows/ci.yml:3-6 says. The workflow runs on pushes to `main` and on every pull request, and the run I was given is a pull-request run.
  - The fix could have been checked from a branch. Instead a commit was made directly on `main` and pushed (.git/logs/refs/heads/main:37, .git/logs/refs/remotes/origin/main:3), and entry 64 says this was chosen without the owner.
  - `CLAUDE.md:188` (rule 8) and `CLAUDE.md:155-156` make a push the owner's to have asked for. I cannot see the conversation. This is not in the agents' work, and no change to the branch undoes it.
- tickets/0001-depth/log.md:206: "No code, test or spec file changed" is contradicted by log.md:216-218, which says the ids in `design.md` and `test-results.txt` were replaced.
- tickets/0001-depth/log.md:223-224: "That is the one change made to a reviewer's file by anyone else" leaves out the commit ids in both reviews, which log.md:216-217 says were replaced too.
- tickets/0001-depth/review-1.md:3-6 and tickets/0001-depth/review-2.md:3-6: both headers still say "word for word" and "Paths in the text are as the reviewer wrote them". Neither is true now: the path was taken off in 41 places and the ids are the renumbered ones. The headers are the orchestrator's text; one clause pointing to log.md note 13 would make them true. They stand over my words, so I ask for it.
- docs/DECISIONS.md:145: the reason lists "the log, the reviews, PLAN.md and five commit messages". log.md:216-218 also names `test-results.txt`, `design.md` and `docs/DECISIONS.md`. The spec file is the one the owner needs to see named.
- docs/PLAN.md:59: "Commit `744f426` answers both" reads as if the two reports were fixed. They are still printed (CMakeLists.txt:51-52).
- tickets/0001-depth/log.md:205-226: the log ends before the first CI run. It has no note of the merge of `main` into the branch (8a90e03), of pull request 1, or of the CI run at 20a8183. A reader of the log alone does not learn that `CMakeLists.txt` and `ci.yml` changed on the branch after round 2.
- tickets/0001-depth/log.md:191-204 (note 12): the rerun at c842485 and the GCC 16.2 build have no output file, so by check 3 they are claimed, not shown. Nothing in the verdict depends on them.

CI and evidence:
- .github/workflows/ci.yml:58-73: unchanged, and the round-1 note carries more weight now. There is no pytest step, so a green run says nothing about `tests/conformance` or `tests/compat` on either platform.
  - The two specification steps read "success" in ci-results.txt while their commands exited with 42 (ci-raw.log:1149, :1256, :2415, :2522). That is `continue-on-error`, not passing tests.
  - Once `add()` and `depth()` exist, a regression in the 14 `[depth][engine]` tests will not turn CI red until ci.yml:72 is removed.
- `ci-results.txt` and `ci-raw.log` exist only in the session's scratch directory, as with the round-1 evidence. The run itself (52339248393, ci-results.txt:1) is on GitHub for as long as its logs are kept.

From rounds 1 and 2, unchanged (full text in review-1.md and review-2.md): the tester's stand-in server, now under `.worktrees/`, is for the owner to rule on; the convention for tests filed under a dependent criterion is not written down; the throw path at src/api/books.cpp:38-43 and `"seed": -0` are untested; plain `pytest tests/compat -v` reports 4 waiting failures and `CLAUDE.md` does not say so.

Unproven criteria
Unchanged from round 2. The CI run moves no criterion from unproven to proven.
- AC-1 to AC-12, AC-23, AC-26, AC-27, AC-28, AC-32, AC-33, AC-37, AC-41, AC-43: wait for the owner's `OrderBook::add()` and `OrderBook::depth()`.
- AC-13, AC-44: the same.
- AC-14 to AC-17, AC-21: the criterion proper, sent with a seeded symbol, waits.
- AC-29: waits. The CI run does not change it: tickets/0001-depth/ticket.md:329-333 asks for the black-box tests on both platforms, and CI ran none on Linux.
- AC-34: no run with the network off is shown, and it is met in full only when the waiting tests pass.
- AC-24: shown for the six error bodies observable today. Its instances on a seeded server wait.
- AC-39: the structure was shown in round 1 and nothing under `src/engine` is in this patch. Reading through the owner's `depth()` can only be observed once it exists.

Checked
- **Inputs:** my definition, `CLAUDE.md`, `ticket.md`, `review-1.md`, `review-2.md`, `log.md`, `docs/DECISIONS.md`, `test-results.txt`, `CMakeLists.txt`, `src/CMakeLists.txt`, `ci.yml`, and both test-server files, all in full. The evidence is in /private/tmp/claude-501/s/724374776230/scratchpad/review3/: the patch (299 lines), `files-changed.txt`, `commits-since-29540fa.txt` and `ci-results.txt` in full, and parts of `ci-raw.log` (4878 lines) as listed below.
- **The patch, file by file:**
  - `.github/workflows/ci.yml`: the Build step and its comment only. The three test steps are as before.
  - `CMakeLists.txt`: one option for GCC under `FAUXCHANGE_WERROR`. It changes whether a diagnostic stops the build, not what is built.
  - `docs/DECISIONS.md` (entry 58 reworded, entries 62 to 64), `docs/PLAN.md` (two passages), `log.md` (row 11, notes 11 to 13): records only.
  - `review-1.md`: 29 path prefixes removed, and I compared each changed line pair: nothing else differs. `review-2.md` is new in this range; it holds 12 references that are now relative, which makes the 41 of log.md:222.
- **Tests not bent:** no test file is in the patch. Counts on Linux equal those at a0a4c5c (below).
- **Owner-written code:** nothing under `src/engine`, `src/replay` or `src/feed` is in the patch. Every body in src/engine/order_book.cpp still throws (:12, :17, :22, :27, :32, :37).
- **Spec and code, by spot check in the checkout:** the U-18 text is where rounds 1 and 2 found it (design.md:7, :504, :1197, :1458, :1469; openapi.yaml:345). src/api/books.cpp:27, :37-43 and src/api/rest/router.cpp:230-232 read as before.
- **Branch position:** the last entry of .git/logs/refs/heads/ticket/0001-depth is 20a8183. CI checked out the merge of 20a8183 into 744f426 (ci-raw.log:127). `main` at 744f426 is already merged into the branch (8a90e03), so the tested tree is the branch head's.
- **What the CI run covers on Linux** (Ubuntu 26.04.1, GCC 15.2.0, Boost 1.90, OpenSSL 3.5.5; ci-raw.log:13-17, :241-252):
  - Release build with `-Werror`: I read every line of it (ci-raw.log:267-583). The only diagnostics are the two reports. The ticket's sources compile without one (:295, :477-500, :523-531).
  - Must-pass unit tests: 197 of 197 in Release (:984) and in the sanitizer build (:2250). A sanitizer report would have failed a test (CMakeLists.txt:37).
  - `[feedspec]`: 101 of 101 fail, 149 of 259 assertions (:1145-1146, :2411-2412), the numbers of test-results.txt:37-38. The 134 failure lines I read in the Release job all carry a "not implemented yet" TODO.
  - `[engine]`: 59 of 59 fail, 96 assertions (:1252-1253, :2518-2519), equal to 45 + 14 and 82 + 14 in test-results.txt:27-33. I read all 96 lines in both Linux jobs (:1156-1251, :2422-2517); every one is `NotImplemented` from an `OrderBook` method.
  - The 14 waiting tests of this ticket: 14 lines from tests/unit/api/test_depth_seeded.cpp in each Linux job, each on "OrderBook::add is not implemented yet", and no other failure from that file.
- **What it does not cover on Linux:** `tests/conformance` and `tests/compat` (the 360 waiting black-box tests among them), clang-format, the documented server command of AC-37, and a run with the network off.
- **macOS jobs:** from ci-results.txt only: all steps succeeded, 197 of 197, and the same failing counts (ci-results.txt:28-75).
- **Records that agree with what I saw:**
  - Entry 62: `.git/info/exclude:9` ignores `/.worktrees/`, `.gitignore` does not, and `.git/worktrees/0001-depth-dev/gitdir` points into `.worktrees/`.
  - Entry 64 and PLAN.md:55-63: Ubuntu 26.04 and GCC 15.2, the two reports and where they are, that they are still printed, the one-compile-per-core step, and 744f426 committed on `main` then merged into the branch.
  - The commit list matches the reflog. Note 13's order of push and rewrite matches the remote reflogs.

Not checked
- **The old history against the new.** I cannot run git or read git objects. That the rewritten commits differ from the originals only by the email and by quoted ids rests on the orchestrator's comparison (log.md:218-220). Rounds 1 and 2 reviewed the tree before the rewrite. If that comparison does not hold, this verdict does not stand. The local reflogs still name the old heads, so the comparison can be repeated with git.
- That the patch is the complete `git diff 29540fa 20a8183`, and that the checkout is clean.
- That review-2.md is my round-2 answer apart from the recorded changes. I have no copy.
- The first CI run and the run on 744f426. No log was given, so these are claimed, not shown: both Linux jobs stopping, the 125 compiles, the runner shutting down, "green on all four jobs" at 744f426. What I saw green is pull request 1 at 20a8183.
- GCC 13.3 and GCC 16.2 reporting neither warning (docs/DECISIONS.md:146, log.md:197-199).
- The raw log of the two macOS jobs, and ci-raw.log:720-974 and :1560-1805 (lists of passing tests and third-party compiles).
- CI's Boost 1.90 source. I read `write_ping` in this machine's Boost copy.
- The GitHub remote: whether the replaced commits are still retrievable, what pull request 1 contains, who opened it.
- Anything under `.worktrees/`, as instructed, including entry 62's one changed line in the stand-in server.
- Any repository-wide search. Grep and Glob were not offered in this session, so I used Read only. I did not search for other quoted ids, remaining absolute paths, or doc passages that still say CI has never run.
- From rounds 1 and 2, still open: a run with the network off; how the 374 waiting tests behave once the owner's methods exist; the architect's quotations from the official docs; per-commit authorship; the installed versions of ccxt and python-binance.
- The owner's requests and approvals themselves. I see only the records.
