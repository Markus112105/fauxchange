# src/engine

The matching engine: order book, matching, and (from Phase 1) balances.

**Most of this is not implemented yet (Phase 1).** The interface and its tests exist. In
`order_book.cpp`, `depth()` is implemented and `add()` is implemented for one kind of order;
the other bodies are placeholders that throw `NotImplemented`.

What is implemented is what `GET /api/v3/depth` needs (ticket 0001-depth):

- `add()` handles one kind of order: a GTC limit order that does not cross, with a positive
  price, a positive quantity and an id the book has not accepted before. It answers with
  `OrderAccepted` and the order rests behind the earlier orders at its price.
- `depth()` is complete.
- The data members (one ordered map per side from price to the orders at that price in
  arrival order, and the set of accepted ids) are provisional. Choosing the data structure
  is still an open Phase 1 question.

What is not implemented, and throws `NotImplemented`: every other call of `add()` (a
market order, an IOC or FOK order, a limit order that crosses, a price or quantity that is
not positive, an id used before), and `cancel()`, `best_bid()`, `best_ask()` and
`state_hash()`. No order is matched and no order is rejected anywhere yet.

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
