# fauxchange

[![CI](https://github.com/Markus112105/fauxchange/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Markus112105/fauxchange/actions/workflows/ci.yml)

A terminal order-book viewer, in progress. The goal: follow a live crypto exchange's public
feed, check the local book against the exchange, and never show a stale book as if it were
live. Today it replays a recording; live mode is not finished.

> fauxchange is an independent open-source project. It is not affiliated with, endorsed by,
> or connected to Binance, Binance.US, or any other exchange. It reads public market data
> only: no account, no API key, no orders, no real funds.

![The viewer in DEMO mode: order book ladder on the left, trades on the right](docs/img/viewer-demo.png)

*DEMO mode, not live: a recorded BTCUSDT session replayed through a placeholder book. The
SYNCED label is scripted, and nothing here has been verified against the exchange.*

<!-- Replace with a live-mode picture once live mode works. -->

## Status

**The viewer runs in DEMO mode only. Live mode is waiting on two pieces of logic that are
specified by tests and not yet written.**

What works today:

- **The viewer in DEMO mode.** A depth ladder with asks above and bids below, size bars and
  running totals, the spread and mid price, a trade tape colored by which side took, and a
  status bar. It replays a recorded session through a temporary placeholder book, and every
  frame says DEMO.
- **The feed clients.** A TLS WebSocket client that reconnects with backoff and a REST
  client for depth snapshots, both with the exchange's address taken from the config file.
  Tested against a local TLS server, and used to record the fixture below.
- **A capture tool** that records raw depth diffs, trades and snapshots into a fixture file.
- **Fixtures.** Two minutes of BTCUSDT recorded from Binance.US, and seven hand-written
  scenarios (a snapshot that is too old, a gap, duplicates, and so on).
- **The specification of the missing logic.** 76 tests that say what book sync and the
  verifier must do, and 25 more for the glue that calls them. They compile, and each fails
  with a `TODO(phase-V)` message.

What does not work yet:

- **Live mode.** `viewer --config ...` exits with a message naming what is missing: applying
  the exchange's snapshot and diff stream to a local book (`src/feed/book_sync`), and
  verifying that book (`src/feed/verifier`: the sync state machine, reconciliation against
  fresh snapshots, invariant checks).
- **Any measured result.** No match rate has been measured, so none is claimed here.

The [roadmap](docs/PLAN.md) has the details, under "Phase V".

## Quickstart

Requirements: a C++20 compiler, CMake 3.20 or newer, Boost 1.83 or newer, and OpenSSL 3.0 or
newer.

```sh
brew install boost openssl                 # macOS
sudo apt install libboost-dev libssl-dev   # Debian or Ubuntu
```

The other dependencies are downloaded by CMake.

```sh
cmake -S . -B build
cmake --build build --parallel
./build/bin/viewer --demo tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl
```

| Key | Action |
|---|---|
| `q` | quit |
| `+` / `-` | more or fewer depth levels |
| `s` | switch to the next configured symbol (live mode; at most once every 5 seconds) |
| `r` | force a resync (live mode acts on it at most once every 10 seconds) |

The size bars beside the ladder need a terminal wider than 80 columns.

In DEMO mode the sync states are scripted: the book starts INITIALIZING, becomes SYNCED,
and goes OUT_OF_SYNC when the recording ends, then starts over. Press `r` to see what a
book that cannot be trusted looks like: dimmed, under a STALE banner.

### Live mode (not available yet)

```sh
./build/bin/viewer --config config/viewer.example.jsonc
```

The config file names the exchange. Its REST and WebSocket base URLs are settings, not
constants, and the example points at Binance.US. Use an exchange that serves your location.

### Recording a fixture

```sh
./build/bin/capture --config config/viewer.example.jsonc --symbol BTCUSDT --seconds 120 \
    --out my_fixture.jsonl
```

This connects to the configured exchange. See `./build/bin/capture --help`.

### Tests

```sh
ctest --test-dir build -LE "engine|feedspec" --output-on-failure   # everything that must pass today
ctest --test-dir build -L feedspec                                 # book sync and verifier specification
ctest --test-dir build -L engine                                   # matching engine specification
```

The last two fail on purpose. Almost every test in them describes code that is not written
yet and fails with a `TODO` message that says so. The exceptions are under the `engine`
label. It also holds the unit tests of `GET /api/v3/depth` that need a seeded order book (see
below), and those pass: the two engine methods they go through, `OrderBook::add()` for limit
orders that rest without trading and `OrderBook::depth()`, exist. The one test of the engine
specification that needs nothing but those two passes as well.

## How it is meant to work

The exchange publishes a procedure for keeping a local order book: buffer the stream of
changes, fetch a snapshot, drop the changes the snapshot already contains, and apply the
rest in order, starting over if one goes missing. Following it gives a book that should
match the exchange. The viewer's premise is that "should" is worth checking:

- A state machine (INITIALIZING, SYNCED, OUT_OF_SYNC, RESYNCING) says at every moment
  whether the book on screen can be trusted, and the ladder is dimmed and marked when it
  cannot.
- Every few seconds the local book is compared with a fresh snapshot from the exchange, and
  the share of matching levels is shown, for bids and asks separately.
- Invariants are checked continuously: the book is not crossed, the stream has not gone
  quiet, the number of levels is not growing without bound.

Network threads only parse and enqueue. One thread owns the book. The screen is redrawn at a
fixed rate from the latest published copy and never waits on the feed. The book logic reads
no clock and does no I/O, so tests replay recorded sessions through it and get the same
answer every time. [DESIGN.md](docs/DESIGN.md#feed-and-viewer) has the details.

## Planned: a local mock exchange

The second half of the project, not built yet: a local exchange that speaks the Binance Spot
REST and WebSocket API, so that a trading bot can change its base URL to localhost and run
unmodified.

- **Sandbox.** A price-time-priority matching engine with fake balances, where local clients
  trade against each other.
- **Replay.** Recorded market data played back on a virtual clock, with your orders filling
  against it.
- **Fault injection** on top of both: latency, dropped WebSocket messages, disconnects,
  rate-limit errors, sequence gaps.

What exists of it today is a server skeleton: `./build/bin/fauxchange --config
config/fauxchange.example.jsonc` answers `GET /api/v3/ping` and `GET /api/v3/time`, and
ccxt 4.5.97 and python-binance 1.0.38 can call both with only the base URL changed. There is
no matching engine, no orders, no balances, and no market data. The viewer does not connect
to it.

The server also has a handler for `GET /api/v3/depth`, an order book snapshot for one
symbol. It serves books that the server builds at start-up from the `seeded_books` key of its
config file: an integer seed, from which the same books are built on every run. The command
that starts a server with seeded books is:

```sh
./build/bin/fauxchange --config config/fauxchange.seeded.example.jsonc
```

That command starts a server that answers `GET /api/v3/depth?symbol=BTCUSDT` with the seeded
book. The books are filled through `OrderBook::add()` and read through `OrderBook::depth()`,
two methods of the matching engine. Both exist for exactly this: `add()` takes a limit order
that rests without trading, which is what every seed order is, and stops with a `TODO`
message on every other kind of order. Nothing matches orders yet; the rest of the engine is
the project owner's to write (`src/engine/README.md` says what is written and by whom). Without
the key the server starts, holds no order book, and answers a depth request for a configured
symbol with error `-1112`, "No orders on book for symbol."

Client-library tests for that skeleton (needs Python 3):

```sh
python3 -m venv tests/compat/.venv
tests/compat/.venv/bin/pip install -r tests/compat/requirements.txt
tests/compat/.venv/bin/python -m pytest tests/compat -v
```

Black-box tests of the server over plain HTTP, written from each ticket's spec, run in the
same Python environment:

```sh
tests/compat/.venv/bin/python -m pytest tests/conformance -v
```

In both directories the tests marked `waits_for_engine` need a seeded order book, which a
server can build now that `OrderBook::add()` and `OrderBook::depth()` exist; add
`-m "not waits_for_engine"` to either command to run only the tests that need no seeded book.

## Documentation

- [Roadmap](docs/PLAN.md): the phases, and how each one is judged done
- [Design](docs/DESIGN.md): architecture rules, the feed's threading rule, decisions, and
  open questions
- [Compatibility](docs/COMPATIBILITY.md): which exchange endpoints the feed reads, which
  endpoints the mock exchange implements, and what has not been verified
- [Decisions](docs/DECISIONS.md): judgment calls made while building, each with its reason
- [Fill model](docs/FILL_MODEL.md): how replay is planned to fill orders, and its limits

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Some parts of the code are reserved for the project
owner. Report vulnerabilities as described in [SECURITY.md](SECURITY.md).

## License

[MIT](LICENSE)
