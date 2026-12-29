# Mock exchange: what exists today

The mock exchange is the planned second half of fauxchange. The
[README](../README.md#planned-a-local-mock-exchange) says what it is meant to become and how
to start it; the [roadmap](PLAN.md) has the phases. This page describes the part that is
already there.

## The server

`./build/bin/fauxchange --config <file>` starts a REST server that answers three endpoints:

| Endpoint | Answer |
|---|---|
| `GET /api/v3/ping` | `{}` |
| `GET /api/v3/time` | the server's time |
| `GET /api/v3/depth` | an order book snapshot for one symbol, from a seeded book |

There is no matching engine, no orders, no balances, and no market data. The viewer does not
connect to this server.

ccxt 4.5.97 and python-binance 1.0.38 can call ping and time with only the base URL changed.
[COMPATIBILITY.md](COMPATIBILITY.md#client-libraries-tested) says how to point each library
at the server, which of their depth calls work, and what has not been verified.

## Seeded books

`GET /api/v3/depth` serves books that the server builds at start-up from the `seeded_books`
key of its config file. The key holds an integer seed, from which the same books are built
on every run, and the `lastUpdateId` to report. Nothing changes the books afterwards.

| Config file | `seeded_books` | Depth request for a configured symbol |
|---|---|---|
| `config/fauxchange.seeded.example.jsonc` | yes | the seeded book |
| `config/fauxchange.example.jsonc` | no | error `-1112`, "No orders on book for symbol." |

Without the key the server still starts; it holds no order book.

## What is written of the engine

The books are filled through `OrderBook::add()` and read through `OrderBook::depth()`, two
methods of the matching engine. Both exist for exactly this. `add()` takes a limit order
that rests without trading, which is what every seed order is, and stops with a `TODO`
message on every other kind of order. Nothing matches orders yet.

The rest of the engine is the project owner's to write.
[src/engine/README.md](../src/engine/README.md) says what is written and by whom.

## Tests

**C++ tests.** The CTest labels `feedspec` and `engine` hold the specifications of book
sync, the verifier and the matching engine. Almost every test in them describes code that is
not written yet and fails with a `TODO` message that says so. The exceptions are under the
`engine` label:

- It also holds the unit tests of `GET /api/v3/depth` that need a seeded order book. Those
  pass, because the two engine methods they go through exist.
- The one test of the engine specification that needs nothing but those two methods passes
  as well.

So `ctest --test-dir build -L engine` reports a mix of passes and failures.

**Python tests.** The [README](../README.md#planned-a-local-mock-exchange) has the commands.
Both directories start `build/bin/fauxchange` themselves:

- [`tests/compat`](../tests/compat/README.md) drives the server with ccxt and
  python-binance.
- [`tests/conformance`](../tests/conformance/README.md) holds black-box tests over plain
  HTTP, written from each ticket's spec.

In both, the tests marked `waits_for_engine` need a seeded order book. The marker dates from
before `OrderBook::add()` and `OrderBook::depth()` existed; a server can build such a book
now, so the marked tests are expected to pass. Add `-m "not waits_for_engine"` to either
command to run only the tests that need no seeded book.
