# src/engine

The matching engine: order book, matching, and (from Phase 1) balances.

**This directory is written by the project owner.** The interface and its tests exist. In
`order_book.cpp`, `depth()` is written and `add()` is written for one kind of order; the
other bodies are placeholders that throw `NotImplemented`. Contributors and coding agents
must not implement or rewrite the matching logic unless the owner asks for it. See
`CLAUDE.md` at the repository root.

What is written, and by whom: on 2026-12-28 the owner asked for `OrderBook::add()` and
`OrderBook::depth()`, which `GET /api/v3/depth` needs (ticket 0001-depth), and a coding agent
wrote them with the data members they use. The request was read narrowly:

- `add()` handles one kind of order: a GTC limit order that does not cross, with a positive
  price, a positive quantity and an id the book has not accepted before. It answers with
  `OrderAccepted` and the order rests behind the earlier orders at its price.
- `depth()` is complete.
- The data members (one ordered map per side from price to the orders at that price in
  arrival order, and the set of accepted ids) are provisional. Choosing the data structure
  is still the owner's Phase 1 decision.

What still waits for the owner, and throws `NotImplemented` until then: every other call of
`add()` (a market order, an IOC or FOK order, a limit order that crosses, a price or quantity
that is not positive, an id used before), and `cancel()`, `best_bid()`, `best_ask()` and
`state_hash()`. No order is matched and no order is rejected anywhere yet. The owner may
rewrite the two methods above.

| File | Contents |
|---|---|
| `types.hpp` | `Order`, `Trade`, `Side`, `OrderType`, `TimeInForce`, `PriceLevel`, `DepthSnapshot` |
| `events.hpp` | The events a command can produce, and the `Event` variant |
| `order_book.hpp` | The `OrderBook` interface, its status, and the contract the tests check |
| `order_book.cpp` | `add()` for resting limit orders, `depth()`, and placeholder bodies for the rest |
| `not_implemented.hpp` | The exception thrown for everything that is not written yet |

Rules for this directory, from `docs/DESIGN.md`:

- Single-threaded and deterministic.
- No clock reads, no I/O, no logging, no JSON, no HTTP. The build enforces the last two: the
  `fauxchange_engine` target links only `fauxchange_common`.
- Fixed-point integers only. No `float` or `double`.

The behavior to implement is specified by `tests/unit/engine/`. Run it with:

```sh
./build/bin/unit_tests "[engine]"
```
