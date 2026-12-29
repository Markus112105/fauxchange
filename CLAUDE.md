# CLAUDE.md

Guidance for coding agents working in this repository.

## What this project is

fauxchange is two things in one codebase:

- A **terminal order-book viewer on a verified feed**: it follows a real exchange's public
  market data, keeps a local book, checks it against the exchange, and shows on screen
  whether the book can be trusted. This is built first (Phase V).
- A **local mock crypto exchange** with a Binance-compatible Spot REST and WebSocket API. A
  trading bot changes its base URL to localhost and runs unmodified. Two modes are planned:
  **sandbox** (a real matching engine with fake balances) and **replay** (recorded market
  data on a virtual clock), with **fault injection** on top of both. Phases 1 to 6, after
  the viewer.

It is also the owner's portfolio project for systems and quant engineering roles.
Correctness, determinism, tests, and measured benchmarks matter more than feature count.

Current state: Phase 0 (scaffolding) is done. Phase V has met its goal: the viewer runs live on a
verified book, and `docs/PLAN.md` lists what is left. The mock exchange answers ping, time and
depth; its matching engine is not implemented yet (Phase 1). Read `docs/PLAN.md` before
starting work; it says what each phase contains and how it is judged done.

## Hard rule: protected code

Four pieces of logic change only when the owner asks for exactly that:

- the **matching logic in `src/engine`**: mostly not implemented yet,
- the **fill logic in `src/replay`**: not implemented yet,
- the **book sync in `src/feed/book_sync`**: applying the snapshot and diff stream to a
  local book,
- the **verifier in `src/feed/verifier`**: the sync state machine, snapshot reconciliation
  and match-rate calculation, ghost-level pruning, invariant checks, and the history.

For all four:

- Do not implement, complete, rewrite, refactor, or "fix" that logic unasked.
- The bodies in `src/engine/order_book.cpp` that throw `NotImplemented` do so on purpose. The
  engine tests in `tests/unit/engine` (tag `[engine]`) specify them and are expected to fail
  until Phase 1. Do not make them pass by other means, and do not weaken or delete them.
- The feed specification in `tests/unit/feed` (tag `[feedspec]`) must pass. Do not weaken it.
- Do not work around missing code with a substitute. The one existing substitute,
  `src/viewer/demo/placeholder_book.*`, exists only so the viewer's DEMO mode can run; it is
  temporary, must stay outside `src/feed`, and must never be used by live mode or grow
  update-ID logic.
- Allowed without asking: reading that code, reviewing it when asked, writing interfaces and
  tests that specify behavior when asked, and build or tooling changes around it.
- If a task seems to need a change there, stop and ask.

Docs and comments describe the code, not who wrote it.

## Architecture rules

Full text and rationale in `docs/DESIGN.md`. Judgment calls are logged in
`docs/DECISIONS.md`; add to it when you make one.

1. The engine is single-threaded and deterministic: the same inputs give the same trades and
   the same final state.
2. No wall-clock reads inside the engine. Time comes through the `Clock` interface
   (`SystemClock` for sandbox, `VirtualClock` for replay and tests).
3. All I/O (network, disk, logging) lives at the edges. The engine takes commands and
   returns events and knows nothing about HTTP or JSON. `fauxchange_engine` links only
   `fauxchange_common`; keep it that way.
4. Every state-changing command goes through one sequenced event log.
5. Prices and quantities are fixed-point integers (`Price`, `Quantity`). No `float` or
   `double` in the engine. Decimal strings are converted at the API layer.
6. A state hash over the book and balances exists for determinism tests. It must not depend
   on pointers, unordered-container iteration order, or `std::hash`.
7. API-compatibility facts (paths, field names, error codes, behaviors) are checked against
   the current official API docs, never written from memory: Binance's Spot API docs for
   the mock exchange, and the docs of the exchange the feed reads (currently
   `docs.binance.us`) for `src/feed`. If something cannot be verified, mark it `UNVERIFIED`
   in a comment and add it to `docs/COMPATIBILITY.md#unverified`.

Rules for the feed and viewer (Phase V):

8. Network threads enqueue; one thread owns the book. The WebSocket and REST clients parse
   and push onto the queue and never touch `BookSync` or the verifier.
9. Book sync, the verifier and `FeedDriver` follow rules 1, 2, 3 and 5: single-threaded,
   deterministic, no clock reads (time is passed in), no I/O, fixed-point only.
   `fauxchange_feed_core` links only `fauxchange_common`; keep it that way.
10. The exchange's REST and WebSocket base URLs are config values. Never hard-code a host.
11. A book that is not SYNCED is never drawn as if it were live, in live mode or DEMO mode.
12. Rendering runs at a fixed frame rate and never blocks on the feed.
13. If an exchange does not serve a location, the answer is a different exchange in the
    config. Do not suggest or document VPNs, proxies, or other ways around a regional block.

## Build and test

```sh
# Configure and build (Release by default)
cmake -S . -B build -DFAUXCHANGE_WERROR=ON
cmake --build build --parallel

# Tests that must pass
ctest --test-dir build -LE engine --output-on-failure

# Feed specification only (part of the must-pass set): book sync, verifier, driver
ctest --test-dir build -L feedspec
./build/bin/unit_tests "[book_sync]"       # one group; tags: book_sync verifier feed_driver

# Engine specification: fails until Phase 1 is implemented
ctest --test-dir build -L engine
./build/bin/unit_tests "[matching]"        # one group; tags: book matching market tif cancel determinism

# Sanitizers (ASan + UBSan), separate build tree
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DFAUXCHANGE_SANITIZE=ON -DFAUXCHANGE_WERROR=ON
cmake --build build-san --parallel
ctest --test-dir build-san -LE engine --output-on-failure

# Client-library tests (starts build/bin/fauxchange itself)
python3 -m venv tests/compat/.venv
tests/compat/.venv/bin/pip install -r tests/compat/requirements.txt
tests/compat/.venv/bin/python -m pytest tests/compat -v

# Run the viewer: DEMO mode replays a fixture, live mode connects to the exchange in the config
./build/bin/viewer --demo tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl
./build/bin/viewer --config config/viewer.example.jsonc

# Record a fixture (connects to the exchange named in the config)
./build/bin/capture --config config/viewer.example.jsonc --seconds 120 --out fixture.jsonl

# Run the mock exchange server and the benchmark
./build/bin/fauxchange --config config/fauxchange.example.jsonc
./build/bin/bench

# Format before committing
clang-format -i $(git ls-files '*.cpp' '*.hpp')
```

Binaries land in `build/bin/`.

## Conventions

- C++20, built on Linux and macOS. `-Wall -Wextra -Wpedantic` must stay clean; CI builds
  with `-Werror`.
- Stay inside the current phase of `docs/PLAN.md`. Do not add features that are not on the
  plan; if the plan looks wrong or outdated, say so instead of guessing.
- New REST endpoints get a router unit test and a compat test with a real client library,
  and their row in `docs/COMPATIBILITY.md` is updated.
- Compat tests never reach the real exchange. `tests/compat/conftest.py` enforces this.
- Unit tests never reach a real exchange either. Feed tests use a loopback TLS server and
  the files in `tests/fixtures`. Only `viewer` in live mode and `tools/capture` connect out,
  and only when someone runs them.
- Do not put a match rate or any other measured result in the README or docs until the
  owner has measured it.
- The project is "Binance-compatible". Do not use the name or logo of Binance or any other
  exchange in the project name or branding, and do not imply affiliation.
- No real credentials anywhere. Config files hold made-up keys.
- Small, logical commits with clear messages. No attribution in commit messages or pull
  requests: no `Co-Authored-By` line and no "Generated with" line. Do not create a remote repository or push
  without asking the owner.
- Before installing anything on the owner's machine, say what and wait for an OK.

## Ticket workflow

Work on the mock exchange goes through tickets. Each ticket is handled by five subagents,
defined in `.claude/agents/`. The main session is the orchestrator: it starts each agent,
hands work from one to the next, runs the tests, and keeps the log. Everything above this
section applies to every agent, the protected code rule first of all.

| Agent | Produces | Must not |
|---|---|---|
| `product-manager` | `tickets/<id>/ticket.md`: scope, out of scope, and numbered, testable acceptance criteria | write code |
| `architect` | `tickets/<id>/openapi.yaml` and `tickets/<id>/design.md`: data types, error cases, edge cases, with links to the official doc pages used and `UNVERIFIED` on anything not confirmed | write implementation code |
| `backend-dev` | the implementation of the approved spec, with unit tests | change the ticket, the spec, or QA's tests |
| `qa` | black-box conformance tests written from the ticket and spec only; every test names the criterion it covers | read the implementation |
| `reviewer` | `APPROVE` or `CHANGES_REQUESTED`, with file and line for each blocking issue | change any file |

Rules for the orchestrator:

1. Order: product-manager, then the owner's approval; architect, then the owner's approval;
   backend-dev and qa in parallel; run all tests; reviewer.
2. Agents communicate only through files and the orchestrator's handoffs.
3. Commit the approved ticket and spec to a ticket branch, `ticket/<id>`. Create separate git
   worktrees for backend-dev and qa from that commit, so qa cannot see new implementation
   code. Combine them on the ticket branch only when both have finished.
4. If a test fails, decide from the spec whether the code or the test is wrong, and send it
   to the agent that owns it. Never weaken a test to make it pass.
5. If the spec is ambiguous, stop and ask the owner.
6. After 3 failed rounds of tests or review, stop and give the owner a summary.
7. Log each handoff in `tickets/<id>/log.md`, which stays out of git, as do reviews and test
   output: agent, result, retries, time, and token usage if available. Do not estimate missing
   numbers; write "not available".
8. Never push, merge to main, deploy, use real API keys, or place real orders.
