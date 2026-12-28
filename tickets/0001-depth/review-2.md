# Ticket 0001-depth: review, round 2

The reviewer's answer, word for word, as it returned it to the orchestrator on 2026-12-28,
after the owner had approved the spec with U-18. It reviewed branch `ticket/0001-depth` at
commit `29540fa`. Round 1 is `review-1.md`. Paths in the text are as the reviewer wrote
them.

---

VERDICT: APPROVE

The round-1 blocking issue is closed on the record: the log now carries the owner's approval of the spec as it stands with U-18. I found nothing new that blocks. The ticket is still not done: 29 criteria are unproven until the owner's `OrderBook::add()` and `OrderBook::depth()` exist. I cannot see the owner's conversation, so the approval rests on your record and your word; see "Not checked".

Blocking issues
None.
- Round-1 issue 1 (/Users/markus/code/projects/fauxchange/tickets/0001-depth/design.md:7, spec amended after approval without the owner's approval): closed. /Users/markus/code/projects/fauxchange/tickets/0001-depth/log.md:26 records the question put to the owner and the reply "i approve it" (2026-12-28, 04:12 UTC), for `design.md` and `openapi.yaml` at `2c0ee86`. That is the remedy I named, and no file had to change.

Notes (not blocking)
New in round 2:
- /Users/markus/code/projects/fauxchange/docs/DECISIONS.md:140: entry 58 still ends "Reported to the owner at the end of the ticket." That is now out of date, since log.md:26 records the approval. It is the orchestrator's entry; one clause pointing to the Approvals table would make it true again.
- /Users/markus/code/projects/fauxchange/tickets/0001-depth/design.md:7: the spec header still reads "Correction after the approval" and does not mention the 04:12 approval, which lives only in log.md:26. I ask for no change: recording it in the spec would be another edit after approval and would need the owner again.
- /Users/markus/code/projects/fauxchange/tickets/0001-depth/review-1.md:16: my round-1 text cites evidence that exists only in the session scratch directory (`junit2.xml`, `failed2.txt`, the diff patches, the tester's stand-in server). A reboot or cleanup can remove it. Only `test-results.txt` was kept in the repository. If the owner wants the review to stay checkable, those files need a durable place.
- /Users/markus/code/projects/fauxchange/tickets/0001-depth/review-1.md:16 and log.md:113: both carry absolute local paths with the home directory name. That is the owner's call before any push.
- Round-1 note on DECISIONS.md entry 59 (test counts): resolved. Line 141 no longer has the two counts.

From round 1, unchanged (full text in review-1.md):
- The tester's stand-in server outside the repository is for the owner to judge against the owner-written code rule. It is not in the change.
- Filing tests of design 4.1 E-1, 5.1, 5.5 and 6.3 under a dependent criterion is acceptable. The docstring wording is uneven, and the convention belongs in design 6.8 or `.claude/agents/qa.md` (architect, for the owner).
- The developer's calls (a) to (f) are acceptable. Two of them are untested: the throw path at /Users/markus/code/projects/fauxchange/src/api/books.cpp:38-43 and `"seed": -0` at /Users/markus/code/projects/fauxchange/src/common/config.cpp:90-93.
- /Users/markus/code/projects/fauxchange/.github/workflows/ci.yml:69-71: the 14 `[depth][engine]` tests sit in the step that is allowed to fail, and CI has no pytest step.
- Plain `pytest tests/compat -v`, as in `CLAUDE.md`, now reports 4 waiting failures. Only the owner edits `CLAUDE.md`.
- /Users/markus/code/projects/fauxchange/tests/unit/api/test_depth_seeded.cpp:86-95 takes its expected full lists from the implementation's `seed_orders()`. I do not read that as a bent test.
- config.cpp:84-86 gives the "expected an integer" message for integers too large for 64 bits.
- /Users/markus/code/projects/fauxchange/src/api/rest/router.cpp:232 would throw on a hand-built `Books` with a book and no id. `make_books` cannot produce one.
- Spec gaps settled without the owner (DECISIONS.md:139) are for the owner's information.
- `tests/compat` imports `depth_spec` from `tests/conformance`.

Unproven criteria
Unchanged from round 1.
- AC-1 to AC-12, AC-23, AC-26, AC-27, AC-28, AC-32, AC-33, AC-37, AC-41, AC-43: wait for the owner's `OrderBook::add()` and `OrderBook::depth()`.
- AC-13, AC-44: the same.
- AC-14 to AC-17, AC-21: the criterion proper, sent with a seeded symbol, waits. Today's passing tests are extra evidence only.
- AC-29: waits, and nothing was run on Linux.
- AC-34: no run with the network off is shown, and it is met in full only when the waiting tests pass.
- AC-24: shown for the six error bodies observable today. Its instances on a seeded server wait.
- AC-39: the structure is shown on the diff. Reading through the owner's `depth()` can only be observed once it exists.

Checked
- **The diff since my review:** /private/tmp/claude-501/s/443704912906/scratchpad/review/diff-since-review.patch, read in full (318 lines). It has four files: `docs/DECISIONS.md` (entry 59, one line), `log.md` (row 10, the approval row, note 10), `review-1.md` (new) and `test-results.txt` (new). Nothing under `src`, `tests`, `config` or the spec is in it.
- **Branch position:** the reflog of `ticket/0001-depth` shows two commits after `a0a4c5c`: `e17034a` (review and test results) and `29540fa` (the owner's approval in the log). `HEAD` points at the branch.
- **Spec unchanged:** in the checkout, the U-18 text is at the same lines as in round 1 (design.md:7, :504, :1197, :1458, :1469; openapi.yaml:345), and design.md:1-12 reads as before.
- **Code unchanged, by spot check:** router.cpp:40 and :230, books.cpp:37, config.cpp:198, and order_book.cpp:12 and :32 (both still throw `NotImplemented`) are where they were.
- **Test results:** /Users/markus/code/projects/fauxchange/tickets/0001-depth/test-results.txt is line for line the file I was given in round 1 (135 lines, both read in full). The results I read in round 1 still describe the code, given that no code changed.
- **review-1.md:** reads as my round-1 answer. I compared it by eye, not byte for byte.
- **log.md, row 10 and note 10:** they describe my round-1 verdict correctly and say what the orchestrator changed afterwards. That agrees with the patch.

Not checked
- The owner's approval itself. I cannot see the conversation. log.md:26 and your message are all I have, as with the two earlier approvals in the same table. If that row does not give the owner's words, this verdict does not stand.
- That the patch is the complete diff from `a0a4c5c` to `29540fa`. I cannot run git; I checked the reflog and spot-checked files.
- Everything listed in round 1 stays unchecked:
  - anything on Linux or with GCC;
  - a run with the network off;
  - how the 374 waiting tests behave once the owner's methods exist;
  - the architect's quotations from the official docs;
  - per-commit authorship;
  - the installed versions of ccxt and python-binance;
  - whether the worktrees and the checkout were clean.
- No test was run again after `a0a4c5c`. None was needed if only the four files changed.
