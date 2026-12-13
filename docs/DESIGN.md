# Design

fauxchange is a local mock exchange with a Binance-compatible Spot API. It has two modes:

- **Sandbox.** A price-time-priority matching engine with fake balances. Local clients trade
  against each other.
- **Replay.** Recorded market data (depth diffs and trades) is played back on a virtual
  clock, and user orders fill against it.

Fault injection (latency, dropped messages, disconnects, rate-limit errors, sequence gaps)
sits on top of both.

This document records the rules the code must follow and the decisions made so far. The
roadmap is in [PLAN.md](PLAN.md). At the time of writing only Phase 0 exists: the build, the
common types, the engine interface, and two REST endpoints. Sections below say which parts
are built and which are planned.

## Architecture rules

These are the project's fixed rules. A change that breaks one needs the rule changed here
first, with a reason.

1. **The engine is single-threaded and deterministic.** The same input sequence always
   produces the same trades and the same final state.
2. **No wall-clock reads inside the engine.** Time comes in through the `Clock` interface,
   which has two implementations: a real clock for sandbox mode and a virtual clock for
   replay.
3. **All I/O lives at the edges.** Network, disk, and logging stay out of the engine. The
   engine takes commands and returns events; it knows nothing about HTTP or JSON.
4. **One sequenced event log.** Every state-changing command goes through a single sequenced
   log, so any run can be replayed exactly.
5. **Fixed-point integers.** Prices and quantities are integers inside the engine, never
   floats. They are converted to and from decimal strings at the API layer, respecting each
   symbol's tick size and step size.
6. **A state hash exists.** A hash function over the order book and balances backs the
   determinism tests.
7. **API facts are checked, not remembered.** Endpoint paths, field names, and error codes
   are verified against Binance's current official Spot API docs. Anything that could not
   be verified is marked `UNVERIFIED` in a comment and listed in
   [COMPATIBILITY.md](COMPATIBILITY.md#unverified).

How each rule is enforced today:

| Rule | Enforcement in Phase 0 |
|---|---|
| 1 Deterministic | `tests/unit/engine/test_determinism.cpp` replays command streams and compares events and hashes. Fails until the engine exists. |
| 2 No clock in the engine | The `OrderBook` interface takes no clock and no timestamps. `SystemClock` is the only code that reads `std::chrono::system_clock`. |
| 3 I/O at the edges | The build: `fauxchange_engine` links only `fauxchange_common`, so it cannot include Boost, JSON, or logging headers. |
| 4 Event log | Not built yet (Phase 1/2). The interface is already command in, events out. |
| 5 Fixed point | `Price` and `Quantity` in `src/common/fixed_point.hpp`. The config loader rejects JSON numbers for decimal fields. |
| 6 State hash | `OrderBook::state_hash()` is declared with its requirements; the body is Phase 1. |
| 7 Checked API facts | Sources are cited in comments next to the code; open items carry `UNVERIFIED`. |

## Repository layout

```
src/common/         fixed-point types, Clock interface, config
src/engine/         order book, matching, balances        (owner-written; interface only so far)
src/api/rest/       REST handlers, signature checking, error mapping
src/api/ws/         WebSocket stream server                (Phase 3)
src/replay/         recorder, log format, fill model       (Phase 4; fill model is owner-written)
src/faults/         fault injection                        (Phase 5)
src/main.cpp        wiring only
tests/unit/         Catch2 tests
tests/compat/       Python tests running real client libraries against the server
tests/conformance/  scripts diffing response shapes against the Spot Testnet (Phase 2)
bench/              benchmark harness calling the engine directly, no network
docs/               PLAN.md, DESIGN.md, FILL_MODEL.md, COMPATIBILITY.md
config/             example config file
```

Each directory under `src/` builds as one static library, and the link lines are the
dependency rules:

```
fauxchange (main.cpp) ──> fauxchange_api ──> fauxchange_common
                                    └─────> Boost (Asio, Beast), nlohmann/json
bench ──────────────────> fauxchange_engine ──> fauxchange_common
unit_tests ─────────────> all of the above
```

`fauxchange_common` uses nlohmann/json privately, for the config loader only. Nothing that
links `fauxchange_common` can see JSON headers through it.

The server binary does not link the engine yet. That wiring arrives with the order endpoints
in Phase 2.

## Data flow

Built today:

```
HTTP request ──> HttpServer ──> Router ──> HTTP response
                                  │
                                Clock
```

Planned, once the engine and the order endpoints exist:

```
REST / WS request
      │  parse, authenticate, convert decimal strings to fixed point
      ▼
   command ──> sequencer: assign sequence number and timestamp (from Clock), append to log
      │
      ▼
   engine (single thread): order book, balances ──> events
      │
      ▼
   API layer: events become REST responses, depth diffs, trades, execution reports
```

The sequencer is the only place that reads the clock on behalf of the engine. A logged
command carries its timestamp, so replaying the log does not need the original clock.

## Time

`Clock` (in `src/common/clock.hpp`) has one method, `now()`, returning a `Timestamp` in
microseconds since the Unix epoch.

- `SystemClock` reads the wall clock. Sandbox mode uses it.
- `VirtualClock` stands still until it is advanced. Replay will drive it from recorded
  timestamps, and tests set it by hand. It refuses to move backwards.

Microseconds were chosen because the Binance API reports milliseconds by default and
microseconds on request (`X-MBX-TIME-UNIT: MICROSECOND`), and its public spot data files
have used microseconds since 2025.

"Time" in price-time priority is arrival order, not a timestamp. Two orders can never tie,
and the book needs no clock at all.

## Fixed-point numbers

`Price` and `Quantity` are distinct types wrapping an `int64_t` that counts units of 1e-8.

- Eight decimals matches the precision of the decimal strings in Binance's API responses.
- The range is 0 to 92,233,720,368.54775807.
- `Price` and `Quantity` cannot be mixed: adding or comparing one with the other does not
  compile.
- Parsing is exact. Input that would need rounding (a non-zero ninth decimal) is an error,
  not a silently different number. Signs, exponents and whitespace are rejected.
- Formatting always prints eight decimals, as the API does.
- `is_multiple_of` implements the tick-size and step-size checks.

One thing to know before writing balance code: `price * quantity` does not fit in 64 bits
when both are scaled by 1e8. Notional values need a 128-bit intermediate (`__int128` on
GCC and Clang) before dividing the scale back out.

## Threading

The server runs one thread: `main` calls `io_context::run()`, and every connection is a
coroutine on that context. Requests are therefore handled one at a time, which is exactly
what a single-threaded engine needs, and there are no locks anywhere.

If I/O ever needs its own threads, the rule stays the same: only one thread touches the
engine, and other threads hand it commands through a queue.

## Configuration format: JSON

The config file is JSON, parsed with comments allowed. The reasons:

- **No new dependency.** nlohmann/json is already required for the API layer. YAML would add
  a second parser to fetch, build, and trust.
- **Explicit types.** Tick sizes and balances must reach the fixed-point parser as strings.
  In JSON, `"0.10"` is a string and `0.10` is a number, and the loader rejects the number.
  YAML's implicit typing makes that distinction easy to get wrong: an unquoted `0.10` is a
  float, and unquoted `no` or `on` can become booleans.
- **Comments are available anyway.** JSON's usual weakness for config files is the lack of
  comments. The parser accepts `//` and `/* */`, and the example file uses the `.jsonc`
  extension so editors and GitHub highlight it correctly.

The cost is more punctuation than YAML. For a file this small that is acceptable.

Unknown keys are errors, so a misspelled option fails at startup instead of being ignored.

## Dependencies

| Dependency | Version | How it is obtained |
|---|---|---|
| Boost (Asio, Beast) | 1.83 or newer; tested with 1.83 and 1.92 | system package, header-only use |
| nlohmann/json | 3.12.0 | fetched at configure time, pinned by SHA-256 |
| spdlog | 1.17.0 | fetched at configure time, pinned by SHA-256 |
| Catch2 | 3.16.1 | fetched at configure time, pinned by SHA-256 |
| OpenSSL | not linked yet | system package; needed from Phase 2 for HMAC-SHA256 |

Python (pytest, ccxt, python-binance) is used only under `tests/compat`, in its own virtual
environment.

## Testing

| Suite | What it checks | Command |
|---|---|---|
| Unit tests | `src/common`, the REST router, and the HTTP server over a loopback socket | `ctest --test-dir build -LE engine` |
| Engine specification | The behavior Phase 1 must implement. Fails until then. | `ctest --test-dir build -L engine` |
| Compat tests | Unmodified ccxt and python-binance against the running server | `pytest tests/compat` |
| Conformance (Phase 2) | Response shapes against the real Spot Testnet | — |
| Sanitizers | All of the above under ASan and UBSan | configure with `-DFAUXCHANGE_SANITIZE=ON` |

## Decisions made in Phase 0

These shaped the engine interface and its tests. They are defaults, not rules: the owner can
change any of them in Phase 1 by changing the tests and the contract in
`src/engine/order_book.hpp` together.

- **The caller assigns order ids.** The book never generates one, so a replayed command log
  carries its ids with it.
- **The book has no notion of time.** No timestamps on orders, trades, or events. The
  sequencer stamps commands, and events inherit the stamp of the command that caused them.
- **One event type for every non-fill exit.** `OrderCanceled` carries a reason: user
  request, IOC remainder, FOK not fillable, or market order out of liquidity. The API layer
  maps the first to order status `CANCELED` and the rest to `EXPIRED`, following Binance's
  enum definitions.
- **IOC and FOK orders that cannot trade are accepted and then canceled, not rejected.**
  This follows Binance's enums: such orders reach status `EXPIRED`, which means they were
  accepted first.
- **A market order on an empty book follows the general rule:** accepted, then canceled in
  full. See [COMPATIBILITY.md](COMPATIBILITY.md#unverified) for why this one is marked
  unverified.
- **`add` and `cancel` return a `std::vector<Event>`.** Simple to test. It allocates per
  call; if the benchmark shows that matters, switch to a caller-owned buffer.
- **Test orders never share an account.** The engine tests give every order its own account
  id, so they hold under any self-trade rule.

## Open decisions

For the owner, mostly in Phase 1.

1. **Self-trade handling.** Binance offers `NONE`, `EXPIRE_MAKER`, `EXPIRE_TAKER`,
   `EXPIRE_BOTH`, `DECREMENT` and `TRANSFER`. Which does the sandbox implement, and is it
   configurable?
2. **Where validation lives.** Tick size, step size, min notional, zero quantity, duplicate
   ids: in the book, or in a layer in front of it? This decides what `RejectReason` holds.
3. **Trade ids and timestamps.** The API needs both. The book could number trades itself, or
   the sequencer could number them as it stamps events.
4. **Balances and the state hash.** Rule 6 says the hash covers the book and balances. Is
   that one function over a combined engine object, or two hashes combined above the book?
5. **Query order.** `GET /api/v3/order` must answer for filled and canceled orders, which
   the book has already forgotten. Where is order history kept?
6. **Server time in replay.** If `/api/v3/time` reports virtual time, a bot's signed
   requests, stamped with its own wall clock, will fail the `recvWindow` check unless the
   bot syncs its clock offset from `/time`. Many do; some do not. Decide before Phase 4.
7. **Depth update ids.** Phase 3 needs a `lastUpdateId` that lines up between the depth
   snapshot and the diff stream. The book does not track one yet.
