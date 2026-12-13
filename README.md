# fauxchange

A local mock crypto exchange that speaks the Binance Spot REST and WebSocket API, so a
trading bot can point its base URL at localhost and run unmodified.

> fauxchange is an independent open-source project. It is not affiliated with, endorsed by,
> or connected to Binance. It involves no real funds: every balance, order, and trade is
> fake and exists only on your machine.

## Status

**Early scaffold. Not usable for trading tests yet.**

What works today:

- The server builds on macOS and starts from a JSON config file.
- `GET /api/v3/ping` returns `{}`.
- `GET /api/v3/time` returns `{"serverTime": <milliseconds>}`.
- ccxt 4.5.97 and python-binance 1.0.38 can call both endpoints with only the base URL
  changed.

What does not exist yet: the matching engine, orders, balances, market data, WebSocket
streams, replay, and fault injection. The Linux build has not been run yet; CI will be its
first test. See the [roadmap](docs/PLAN.md) for the order these arrive in.

## What it is for

fauxchange is planned to run in two modes:

- **Sandbox.** A price-time-priority matching engine with fake balances, where local clients
  trade against each other.
- **Replay.** Recorded market data played back on a virtual clock, with your orders filling
  against it.

On top of both: fault injection (latency, dropped WebSocket messages, disconnects,
rate-limit errors, sequence gaps), so you can see how a bot behaves on a bad day.

Binance offers two test environments of its own. The Spot Testnet is reset about once a
month and has its own prices and order books. Spot Demo Mode uses market data similar to the
live exchange. Both need an account and a network connection, neither can replay a day you
choose, and neither can inject failures on demand. Those gaps are what fauxchange is for.

## Quickstart

Requirements: a C++20 compiler, CMake 3.20 or newer, and Boost 1.83 or newer
(`brew install boost` on macOS, `apt install libboost-dev` on Debian or Ubuntu). The other
dependencies are downloaded by CMake.

```sh
cmake -S . -B build
cmake --build build --parallel
./build/bin/fauxchange --config config/fauxchange.example.jsonc
```

In another terminal:

```sh
curl http://127.0.0.1:8080/api/v3/ping    # {}
curl http://127.0.0.1:8080/api/v3/time    # {"serverTime":1797195234557}
```

### Tests

```sh
ctest --test-dir build -LE engine --output-on-failure   # everything that passes today
ctest --test-dir build -L engine                        # the engine specification
```

The second command fails on purpose. Those tests describe the matching engine, which is not
written yet, and each one fails with a `TODO(phase-1)` message.

Client-library tests (needs Python 3):

```sh
python3 -m venv tests/compat/.venv
tests/compat/.venv/bin/pip install -r tests/compat/requirements.txt
tests/compat/.venv/bin/python -m pytest tests/compat -v
```

## Documentation

- [Roadmap](docs/PLAN.md): the phases, and how each one is judged done
- [Design](docs/DESIGN.md): architecture rules and decisions
- [Compatibility](docs/COMPATIBILITY.md): which endpoints and streams work, and what has not
  been verified against the real API
- [Fill model](docs/FILL_MODEL.md): how replay is planned to fill orders, and its limits

## License

[MIT](LICENSE)
