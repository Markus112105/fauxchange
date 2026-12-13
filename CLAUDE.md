# CLAUDE.md

Guidance for coding agents working in this repository.

## What this project is

fauxchange is a local mock crypto exchange with a Binance-compatible Spot REST and WebSocket
API. A trading bot changes its base URL to localhost and runs unmodified. Two modes are
planned: **sandbox** (a real matching engine with fake balances) and **replay** (recorded
market data on a virtual clock), with **fault injection** on top of both.

It is also the owner's portfolio project for systems and quant engineering roles.
Correctness, determinism, tests, and measured benchmarks matter more than feature count.

Current state: Phase 0 (scaffolding) is done. Read `docs/PLAN.md` before starting work; it
says what each phase contains and how it is judged done.

## Hard rule: owner-written code

The **matching logic in `src/engine`** and the **fill logic in `src/replay`** are written by
the human owner, who needs to be able to explain every line of them.

- Do not implement, complete, rewrite, refactor, or "fix" that logic unless the owner asks
  for exactly that.
- This includes the placeholder bodies in `src/engine/order_book.cpp`. They throw
  `NotImplemented` on purpose.
- The engine tests in `tests/unit/engine` are expected to fail until the owner implements
  Phase 1. Do not make them pass by other means, and do not weaken or delete them.
- Allowed without asking: reading that code, reviewing it when asked, and build or tooling
  changes around it.
- If a task seems to need a change there, stop and ask.

## Architecture rules

Full text and rationale in `docs/DESIGN.md`.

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
   Binance's current official Spot API docs, never written from memory. If something cannot
   be verified, mark it `UNVERIFIED` in a comment and add it to
   `docs/COMPATIBILITY.md#unverified`.

## Build and test

```sh
# Configure and build (Release by default)
cmake -S . -B build -DFAUXCHANGE_WERROR=ON
cmake --build build --parallel

# Tests that must pass
ctest --test-dir build -LE engine --output-on-failure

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

# Run the server and the benchmark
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
- The project is "Binance-compatible". Do not use Binance's name or logo in the project
  name or branding, and do not imply affiliation.
- No real credentials anywhere. Config files hold made-up keys.
- Small, logical commits with clear messages. Do not create a remote repository or push
  without asking the owner.
- Before installing anything on the owner's machine, say what and wait for an OK.
