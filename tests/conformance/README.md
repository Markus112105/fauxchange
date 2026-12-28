# Conformance tests

This directory holds the **offline, automated black-box tests** of the mock exchange. Each
set is written from a ticket and its spec (`tickets/<id>/ticket.md`, `design.md`,
`openapi.yaml`) by someone who has not read the server's source, so that the tests check what
was specified and not what happened to be built. They start the real `fauxchange` binary on a
free loopback port and talk to it over HTTP. They reach no other host.

Tests that drive a real client library (ccxt, python-binance) are not here. They are in
[`tests/compat`](../compat/README.md).

The comparison against the Binance Spot Testnet is separate work and is not in this
directory. See [The Testnet comparison](#the-testnet-comparison-separate-work-not-written-yet)
below.

## What is here

| Ticket | Tests | Spec |
|---|---|---|
| 0001-depth, `GET /api/v3/depth` | `test_depth_*.py`, `test_loopback_guard.py` | [`tickets/0001-depth`](../../tickets/0001-depth) |

Files that are not tests:

| File | What it is |
|---|---|
| `conftest.py` | The fixtures, the two markers, and the guard that fails any test which resolves a host other than loopback. |
| `fauxchange_harness.py` | Starts and stops the server and sends requests, as `design.md` section 6.1 says. |
| `depth_spec.py` | What the spec of 0001-depth fixes: the start-up inputs (6.2), the procedure that builds a book from a seed (6.4), the error bodies (4.1). |
| `depth_spec_tables.py` | The levels the spec writes out (6.5), copied row for row. |
| `depth_checks.py` | Checks the depth tests share. |

Every test names the acceptance criterion it covers, in its name and at the start of its
docstring: `test_ac10_...` covers AC-10. A docstring that begins "Extra evidence for AC-n,
not the criterion" marks a test that shows something related on a server without a book; it
does not show that the criterion is met.

**Where the expected values come from.** From the spec, never from a server's answer.
`depth_spec.py` is the spec's generating procedure written in Python, and
`test_depth_spec_selfcheck.py` checks it against every level the spec writes out, without a
server. The same file compares `depth_spec_tables.py` with the tables in `design.md` on every
run. The one recorded file the tests read, `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl`,
was recorded from Binance.US, a separate service. One test uses it as evidence of the shape
of a success response (keys and JSON types) and takes no value from it.

## Run

Build the server first. The tests use the Python environment of `tests/compat` and need no
other package:

```sh
python3 -m venv tests/compat/.venv
tests/compat/.venv/bin/pip install -r tests/compat/requirements.txt
tests/compat/.venv/bin/python -m pytest tests/conformance -v
```

The tests start `build/bin/fauxchange` themselves. Set `FAUXCHANGE_BIN` to test a binary
somewhere else. One test, for the documented start command of 0001-depth (AC-37), does not
use `FAUXCHANGE_BIN`: it runs `./build/bin/fauxchange --config
config/fauxchange.seeded.example.jsonc` as written, from the repository root, and so needs
port 8080 to be free.

A server is started by the first test that sends it a request. If the process exits before
its port accepts a connection, that test fails and the failure shows the server's output. It
is not skipped and it is not an expected failure.

## The two markers

| Marker | On |
|---|---|
| `waits_for_engine` | Every test that needs a server holding a seeded book. |
| `unverified` | Every test whose expected value rests on a choice the official API docs do not settle. The docstring names the `UNVERIFIED` entry of the spec. A failure there may mean the choice was wrong, not the code. |

**The tests marked `waits_for_engine` could not pass until `OrderBook::add()` and
`OrderBook::depth()` existed, and they pass since.** Every book is filled through the first
and read through the second. Until 2026-12-28 both were placeholders that threw
`NotImplemented` (`design.md`, section 6.1): a server whose config has `seeded_books` and a
symbol exited at start-up, so none of these tests could pass. That was the expected state.
The tests were not skipped, weakened, or made to pass by other means, and no test asserts
that such a server fails to start. Both methods were written on 2026-12-28. A seeded server
starts now. CI runs this directory and `tests/compat` on Linux and on macOS, each with a
Release build and a sanitizer build, for every pull request and every push to `main`
([`.github/workflows/ci.yml`](../../.github/workflows/ci.yml), step "Black-box tests"). The
first run with that step, on 2026-12-28, passed in all four jobs, every test passing, the
marked ones included. The marker keeps its name, which the spec gives it (`design.md`,
section 6.8), and marks the tests that need a server holding a seeded book.

What must pass today is the whole directory:

```sh
tests/compat/.venv/bin/python -m pytest tests/conformance -v
```

A marker selects. It never skips a test inside a full run and never turns a failure into a
pass. Add `-m waits_for_engine` to run only the tests that need a seeded book, or
`-m "not waits_for_engine"` to run only the others.

## The Testnet comparison: separate work, not written yet

The plan also has a comparison against the Binance Spot Testnet: send the same request to the
Testnet and to a local fauxchange server, then compare the *shapes* of the two responses,
meaning keys and value types but not values. A difference is either a bug in fauxchange or a
documented exception in [`docs/COMPATIBILITY.md`](../../docs/COMPATIBILITY.md).

That comparison is not the tests above, and nothing of it exists yet:

- It is run by hand, never as part of the normal test suite or CI, because unlike everything
  else in this repository it talks to a real external service.
- It is not written yet. It is Phase 2 work; see [`docs/PLAN.md`](../../docs/PLAN.md).
- When it is written it gets a subdirectory of its own. None exists now.

Before writing it:

- The Testnet (`https://testnet.binance.vision`) returned **HTTP 451, "Service unavailable
  from a restricted location"** from the machine this project was started on (2026-12-13).
  If it does not serve the place the scripts would run from, the scripts are not run from
  there. This project does not use or document ways around a regional block; how the
  signed-endpoint check gets done in that case is the owner's decision.
- Signed endpoints need Testnet API keys. Read them from environment variables and never
  commit them.
