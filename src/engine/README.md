# src/engine

The matching engine: order book, matching, and (from Phase 1) balances.

**This directory is written by the project owner.** The interface and the failing tests
exist; the method bodies in `order_book.cpp` are placeholders that throw `NotImplemented`.
Contributors and coding agents must not implement or rewrite the matching logic unless the
owner asks for it. See `CLAUDE.md` at the repository root.

| File | Contents |
|---|---|
| `types.hpp` | `Order`, `Trade`, `Side`, `OrderType`, `TimeInForce`, `PriceLevel`, `DepthSnapshot` |
| `events.hpp` | The events a command can produce, and the `Event` variant |
| `order_book.hpp` | The `OrderBook` interface and the contract the tests check |
| `order_book.cpp` | Placeholder bodies |
| `not_implemented.hpp` | The exception the placeholders throw |

Rules for this directory, from `docs/DESIGN.md`:

- Single-threaded and deterministic.
- No clock reads, no I/O, no logging, no JSON, no HTTP. The build enforces the last two: the
  `fauxchange_engine` target links only `fauxchange_common`.
- Fixed-point integers only. No `float` or `double`.

The behavior to implement is specified by `tests/unit/engine/`. Run it with:

```sh
./build/bin/unit_tests "[engine]"
```
