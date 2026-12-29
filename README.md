# fauxchange

[![CI](https://github.com/Markus112105/fauxchange/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Markus112105/fauxchange/actions/workflows/ci.yml)

A terminal order-book viewer, in progress. It follows a live crypto exchange's public feed,
checks its local book against the exchange, and marks the book when it can no longer be
trusted. Live mode has run against Binance.US for a full hour and has recovered from every
forced disconnect tried.

> fauxchange is an independent open-source project. It is not affiliated with, endorsed by,
> or connected to Binance, Binance.US, or any other exchange. It reads public market data
> only: no account, no API key, no orders, no real funds.

![The viewer following BTCUSDT live: order book ladder on the left, trades on the right](docs/img/viewer.png)

*Live mode, following BTCUSDT on Binance.US on 2026-12-29.*

## Status

**The viewer runs against a live exchange. The mock exchange is at an early stage.**

What works today:

- **Live mode.** The viewer builds a local book from the exchange's snapshot and diff stream
  (`src/feed/book_sync`) and checks it with a state machine, fresh snapshots and invariants
  (`src/feed/verifier`). On 2026-12-29 it ran against Binance.US for a full hour. It also
  recovered from every fault tried: the connection cut, an outage, a frozen stream, and depth
  updates dropped from the stream. A lost connection is marked STALE at once. A stream that
  goes silent while connected is noticed only after a limit: 30 seconds by default.
- **A measured match rate: 100%.** In that hour the local book was compared with a fresh
  snapshot from the exchange about every 10 seconds, roughly 360 times. The match rate on
  screen, read every 5 seconds, was 100% for bids and asks every time, over the top 20 levels
  of each side. This is one symbol, on one exchange, for one hour.
- **The viewer's screen.** A depth ladder with asks above and bids below, size bars and
  running totals, the spread and mid price, a trade tape colored by which side took, and a
  status bar.
- **DEMO mode.** It replays a recorded session through a temporary placeholder book, and
  every frame says DEMO.
- **The feed clients.** A TLS WebSocket client that reconnects with backoff and a REST
  client for depth snapshots, both with the exchange's address taken from the config file.
  Tested against a local TLS server, and used to record the fixture below.
- **A capture tool** that records raw depth diffs, trades and snapshots into a fixture file.
- **Fixtures.** Two minutes of BTCUSDT recorded from Binance.US, and seven synthetic
  scenarios (a snapshot that is too old, a gap, duplicates, and so on).
- **The feed specification.** The tests that say what book sync, the verifier and the driver
  that calls them must do. All of them pass.

What does not work yet:

- **An automated test of the live threads and sockets together.** The parts are tested; the
  code that joins them (`src/feed/live_feed.*`) is only checked by running it.
- **DEMO mode on the real book.** It still uses the placeholder.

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

### Live mode

```sh
./build/bin/viewer --config config/viewer.example.jsonc
```

The config file names the exchange. Its REST and WebSocket base URLs are settings, not
constants, and the example points at Binance.US. Use an exchange that serves your location.
[Status](#status) says what has been checked in live mode and what has not.

### Recording a fixture

```sh
./build/bin/capture --config config/viewer.example.jsonc --symbol BTCUSDT --seconds 120 \
    --out my_fixture.jsonl
```

This connects to the configured exchange. See `./build/bin/capture --help`.

### Tests

```sh
ctest --test-dir build -LE engine --output-on-failure
```

This must pass. It includes the feed specification, which `-L feedspec` runs by itself. The
label it leaves out, `engine` (the matching engine), is expected to fail: it specifies code
that is not implemented yet. A few tests under `engine` do pass;
[MOCK_EXCHANGE.md](docs/MOCK_EXCHANGE.md#tests) says which and why.

## How it works

The exchange publishes a procedure for keeping a local order book: buffer the stream of
changes, fetch a snapshot, drop the changes the snapshot already contains, and apply the
rest in order, starting over if one goes missing. Following it gives a book that should
match the exchange. The viewer's premise is that "should" is worth checking:

- A state machine (INITIALIZING, SYNCED, OUT_OF_SYNC, RESYNCING) says at every moment
  whether the book on screen can be trusted, and the ladder is dimmed and marked when it
  cannot.
- Every few seconds a fresh snapshot is fetched from the exchange and compared with the local
  book as it was at the snapshot's update ID. The share of matching levels is shown, for bids
  and asks separately.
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

What exists today is a small REST server. It answers `GET /api/v3/ping`, `GET /api/v3/time`,
and `GET /api/v3/depth` from order books it generates at start-up. There is no matching
engine, no orders, no balances, and no market data. The viewer does not connect to it.

Start it with generated ("seeded") books:

```sh
./build/bin/fauxchange --config config/fauxchange.seeded.example.jsonc
```

Then, in another terminal:

```sh
curl "http://127.0.0.1:8080/api/v3/depth?symbol=BTCUSDT&limit=5"
```

The books come from the `seeded_books` key of the config file and are the same on every run.
Without that key, a depth request for a configured symbol gets error `-1112`.
[MOCK_EXCHANGE.md](docs/MOCK_EXCHANGE.md) has the details: how the books are built, how much
of the engine exists, and which client libraries have been tried.

The server's tests need Python 3. The first `pytest` command runs real client libraries
against it, the second plain HTTP requests:

```sh
python3 -m venv tests/compat/.venv
tests/compat/.venv/bin/pip install -r tests/compat/requirements.txt
tests/compat/.venv/bin/python -m pytest tests/compat -v
tests/compat/.venv/bin/python -m pytest tests/conformance -v
```

## Documentation

- [Roadmap](docs/PLAN.md): the phases, and how each one is judged done
- [Design](docs/DESIGN.md): architecture rules, the feed's threading rule, decisions, and
  open questions
- [Mock exchange](docs/MOCK_EXCHANGE.md): what the server does today, its seeded books, and
  its tests
- [Compatibility](docs/COMPATIBILITY.md): which exchange endpoints the feed reads, which
  endpoints the mock exchange implements, and what has not been verified
- [Decisions](docs/DECISIONS.md): the decision log, each entry with its reason
- [Fill model](docs/FILL_MODEL.md): how replay is planned to fill orders, and its limits

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md); it also names the parts that are not open to pull
requests. Report vulnerabilities as described in [SECURITY.md](SECURITY.md).

## License

[MIT](LICENSE)
