# Ticket 0001-depth: an order book snapshot from `GET /api/v3/depth`

What the endpoint must do: scope, acceptance criteria, and the decisions behind them. The
design is in [design.md](design.md), the wire format in [openapi.yaml](openapi.yaml).

The book behind the endpoint is filled through `OrderBook::add()` and read through
`OrderBook::depth()`, and there is no stand-in for either (Q-1). Both exist: `add()` for
limit orders that rest without trading, and `depth()`. The criteria that once waited for them
are met; section 5 lists them.

## 1. Goal

`GET /api/v3/depth` returns a valid order book snapshot for one symbol. That covers at least:

- the documented response shape, with prices and quantities as strings;
- bids sorted high to low, asks sorted low to high, and no crossed book;
- default, valid, and out-of-range `limit` values;
- missing and unknown symbols, in Binance's error format;
- a deterministic, seeded book, so that tests are repeatable.

WebSockets, order placement, authentication and a frontend are out of scope.

Automated tests run offline. Nothing made up is ever presented as a recorded response. The
existing stack and book code are reused, and nothing is restructured.

## 2. Background

What the endpoint builds on, and what it added to it.

- **The server.** `src/main.cpp` wires an HTTP server to a router and nothing else. Before
  this endpoint, `src/api/rest/router.cpp` answered `GET /api/v3/ping` and
  `GET /api/v3/time`, and the router was built from a clock only: it had no symbols and no
  book to read. An unknown path gets 404 with a small HTML body; another method on a known
  path gets 405 with an `Allow` header.
- **Symbols.** `src/common/config.hpp` and `config.cpp` read `listen`, `symbols` (name, base
  and quote asset, tick size, step size) and `accounts` from a JSON config file. Unknown keys
  are errors. Started without `--config`, the server knows no symbol. The example,
  `config/fauxchange.example.jsonc`, lists `BTCUSDT` and `ETHUSDT`.
- **Numbers.** `src/common/fixed_point.hpp` has `Price` and `Quantity`, 64-bit integers in
  units of 1e-8, with exact parsing and a formatter that always prints eight decimals.
- **The book.** `src/engine/order_book.hpp` declares `OrderBook` with `add`, `cancel`,
  `best_bid`, `best_ask`, `depth(max_levels)` and `state_hash`. `depth()` is implemented, and
  `add()` for limit orders that rest without trading; everything else throws
  `NotImplemented`. `CLAUDE.md` forbids a substitute for engine logic. `src/engine/types.hpp`
  has the result type `DepthSnapshot`: bids and asks, no update ID. The repository's other
  two books cannot serve here: `src/feed/book_sync` keeps a local copy of a real exchange's
  book from its snapshot and diff stream, and `src/viewer/demo/placeholder_book.*` is
  confined to the viewer's DEMO mode by rule.
- **Tests.** Router unit tests are in `tests/unit/api/test_rest_router.cpp`. `tests/compat`
  runs ccxt 4.5.97 and python-binance 1.0.38 against the real binary on a free loopback port
  and fails any test that resolves a host other than loopback (`tests/compat/conftest.py`).
  Its basic `server` fixture uses a config that holds only `listen`.
- **Docs.** `docs/PLAN.md` lists this endpoint under Phase 2. `docs/COMPATIBILITY.md` has its
  row and an error-code table whose HTTP status is `UNVERIFIED` for every code this ticket
  uses.
- **Recorded data.** `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl` holds twelve depth
  responses recorded from Binance.US for the feed's tests. The server reads nothing from
  `tests/fixtures` (`tests/fixtures/README.md`).

## 3. Scope

The following is true for anyone talking to a fauxchange server over HTTP.

- A server started with a seed answers `GET /api/v3/depth?symbol=<symbol>` with a snapshot
  of that symbol's book in the response shape the official docs give: an update ID, and bids
  and asks as lists of price and quantity strings.
- Bids come highest price first, asks lowest price first, and the best bid is below the best
  ask.
- The optional `limit` parameter decides how many levels each side holds. Leaving it out
  gives the documented default. Values outside what the docs accept get the documented
  answer. One seeded symbol holds more levels on each side than the documented maximum, so
  that the maximum can be seen at work (Q-4).
- A request without a symbol, or for a symbol the server does not have, gets an error in the
  exchange's error format, with the documented code, message and HTTP status.
- The book is seeded (Q-3): the start-up input carries an integer seed, and the server
  builds its books from it by a procedure the spec defines exactly. The same start-up input
  gives the same book, so the same request gives the same answer on every run and on both
  supported platforms. A different seed gives a different book. Nothing changes a book after
  start-up.
- A server started without a seed holds no book and returns no price level (Q-3).
- The update ID is a constant that comes from the start-up input (Q-5).
- Unmodified ccxt and python-binance clients, with only the base URL changed, can fetch the
  order book.
- The docs say what the server does, and what is still `UNVERIFIED`. `docs/PLAN.md` notes
  that this endpoint was taken ahead of its phase as a one-off exception (Q-2), and the docs
  describe `tests/conformance` as the place of the offline black-box tests (Q-6).

**Constraints.** The work reuses the existing stack (C++20, the existing HTTP server and
router, the fixed-point types, the config loader, Catch2, pytest with the pinned client
libraries) and restructures nothing. The book behind the endpoint is the engine's
`OrderBook`, filled through `add()` and read through `depth()` (Q-1).

**What the endpoint needs from the engine.** `OrderBook::add()` for orders that do not cross,
and `OrderBook::depth()`. The `[book]` tests in `tests/unit/engine/test_resting_orders.cpp`
specify them. It depends on no other part of the engine.

**What the spec's test contract provides,** so that the criteria below can be observed from
outside ([design.md](design.md), section 6):

- a documented way to start the server with a seed, which is an integer in the start-up
  input (Q-3), and a start-up input that names at least one symbol and carries no seed
  (AC-42);
- the procedure that builds each symbol's book from the seed, defined exactly: no step whose
  result depends on the platform or the standard library, and only orders that do not
  cross, since that is all `add()` is asked to take here (Q-1);
- the seeded levels given by the spec itself, so that expected values come from the spec and
  never from a server's answer or from the implementation. One book is longer than MAX levels
  on each side (Q-4), so the spec writes part of it out and defines the rest by the
  procedure, and says which levels are written out;
- the value of `lastUpdateId` that the start-up input gives (AC-3, Q-5);
- at least two seeds, and the book each of them gives for the same symbol (AC-41);
- at least two seeded symbols with different books (AC-23);
- at least one seeded symbol with more levels on each side than the documented default limit
  (AC-10), and with a different number of levels on its two sides;
- one seeded symbol with more than MAX levels on each side (AC-43, AC-44, Q-4). It may be
  the symbol of the line above;
- at least one case where an accepted limit is larger than the number of levels held
  (AC-12), which needs a seeded symbol with fewer levels on a side than some accepted limit.

## 4. Out of scope

- WebSockets: no depth diff stream, no stream server, nothing from Phase 3.
- Order placement: no `POST /api/v3/order`, no cancel, no matching. No request changes a book.
- Authentication: no API key, no signature, no `timestamp` or `recvWindow` check.
- A frontend of any kind.
- A stand-in for the book: any store of price levels for the mock exchange other than the
  engine's `OrderBook`, temporary or not (Q-1).
- Any other item of Phases 1 to 6. The exception is for this endpoint alone, and the order
  of work in `docs/PLAN.md` does not change (Q-2).
- A book loaded from a list of levels, and a default book for a server started without a
  seed (Q-3).
- The Testnet comparison scripts and the subdirectory they will get (Q-6).
- Recording any new response from any exchange, and any use of the market-data-only host of
  `docs/DECISIONS.md` entry 1 (Q-7).
- Any part of the engine other than the two methods named above: matching, orders that
  cross, cancel, best bid and best ask, the state hash, balances, validation. The endpoint
  needs none of it.
- Any change to `src/replay`, `src/feed/book_sync` or `src/feed/verifier`, and any weakening
  of the tests that specify them or the engine.
- The other Phase 2 endpoints: `exchangeInfo`, `trades`, `ticker/bookTicker`, and every signed
  endpoint.
- Rate limiting, request weights and the `x-mbx-used-weight` headers (item 6 under
  "Unverified" in `docs/COMPATIBILITY.md`).
- Any request parameter the official docs list for this endpoint other than `symbol` and
  `limit`. The design lists them and says what the server answers when one is sent (F-11).
- A meaning for the update ID beyond this endpoint. It is a constant here (Q-5). Lining it up
  with a diff stream is Phase 3, and open decision 7 in `docs/DESIGN.md` stays open.
- A seeded book that is empty on one or both sides. No seed can produce one (design 6.6, P9);
  what the real API answers is F-13. A server started without a seed is a different case and
  is in scope (AC-42).
- Replay mode, fault injection, TLS, and pointing the viewer at the mock exchange.
- Settling the existing `UNVERIFIED` items for unknown paths and wrong methods.

## 5. Acceptance criteria

Terms used below:

- **The server**: the `fauxchange` binary, started the way the spec's test contract says,
  listening on loopback.
- **Start-up input**: everything the server is given when it starts: config file and command
  line. It can carry a seed.
- **Seed**: an integer in the start-up input, from which the server builds its books by the
  procedure the spec defines (Q-3). A server started without one holds no book.
- **Seeded symbol**: a symbol the server holds a book for after start-up. `S` stands for one.
- **Seeded book of S**: the bid levels and ask levels the spec's test contract fixes for `S`
  and a given seed, best level first on each side: the levels it writes out and, where it
  does not write a book out in full, the levels its procedure gives.
- **`D`**: a seeded symbol that holds more than MAX levels on each side (Q-4).
- **DEFAULT** and **MAX**: the default `limit` and the largest `limit` the official docs give
  for this endpoint: 100 and 7500 (F-4). `docs/COMPATIBILITY.md` recorded them on 2026-12-13
  against docs commit `bbc11e7`; the docs were read again on 2026-12-27 (design, section 1).
- **Accepted limit**: a `limit` value the official docs say this endpoint accepts (F-4).
- **As the official docs specify**: the value the spec records together with its source. If
  the docs do not settle it, the spec marks it `UNVERIFIED` and states what fauxchange does;
  the test then checks the stated value and is tagged as covering an unverified behavior.
  No recorded response is used to settle such a value (Q-7).

Requests are `GET` with query parameters and no body unless a criterion says otherwise.
Prices and quantities are compared as decimal numbers, not as text, except where a criterion
says "string for string" or "byte for byte".

**Criteria that need a seeded book**

Every book is filled through `OrderBook::add()` and read through `OrderBook::depth()` (Q-1),
so a criterion that needs seeded levels depends on both.

| Criteria | Seeded book |
|---|---|
| AC-1 to AC-12, AC-23, AC-26 to AC-29, AC-32, AC-33, AC-37, AC-41, AC-43 | Needed. Each needs a response that carries seeded levels. AC-27 and AC-28 are worded for any request; they count as met only when shown for a request that returns levels. |
| AC-13 to AC-17, AC-21, AC-44 | Needed. Each is sent with a seeded symbol. For AC-14 to AC-17 and AC-21 the answer is an error, and design 6.7 says how the same error shows on a server that holds no book. |
| AC-18 to AC-20, AC-22, AC-24, AC-25, AC-30, AC-31, AC-34 to AC-36, AC-38 to AC-40, AC-42, AC-45, AC-46 | Not needed. |

The first two groups could not be met while the two methods threw `NotImplemented`. Both
methods exist, and these criteria are met. No test is skipped, weakened, or made to pass by
other means.

**Response shape**

- **AC-1.** `GET /api/v3/depth?symbol=S` is answered with HTTP status 200, the header
  `Content-Type: application/json;charset=UTF-8`, and a body that parses as one JSON object.
- **AC-2.** That object has exactly the members the official docs specify for this response,
  no more and no fewer, each with the documented JSON type (F-1): `lastUpdateId`, `bids`,
  `asks`.
- **AC-3.** `lastUpdateId` is a JSON integer (digits only: no quotes, no fraction, no
  exponent) and equals the value the spec's test contract gives for the start-up input (Q-5:
  a constant that comes from the start-up input).
- **AC-4.** `bids` and `asks` are JSON arrays. Every element of either is a JSON array of
  exactly two JSON strings: the price first, the quantity second (F-2).
- **AC-5.** Every price string and every quantity string is plain decimal notation: digits,
  optionally followed by a point and digits. No sign, no exponent, no spaces, no digit
  grouping. The number of digits after the point is as the official docs specify (F-2).
- **AC-6.** Every price and every quantity in the response is greater than zero.

**Order of levels**

AC-7 to AC-9 apply to every response with status 200, whatever the `limit`.

- **AC-7.** In `bids`, each price is lower than the price before it. The highest bid is
  first and no price appears twice.
- **AC-8.** In `asks`, each price is higher than the price before it. The lowest ask is first
  and no price appears twice.
- **AC-9.** When `bids` and `asks` both have elements, the first bid price is lower than the
  first ask price. Equal prices count as crossed.

**The `limit` parameter**

- **AC-10.** No `limit`: `GET /api/v3/depth?symbol=S` returns as `bids` the first DEFAULT
  levels of the seeded bids of `S`, and as `asks` the first DEFAULT levels of its seeded
  asks: the same prices, the same quantities, the same order. Checked on a symbol with more
  than DEFAULT levels on each side.
- **AC-11.** An accepted limit `N`: `GET /api/v3/depth?symbol=S&limit=N` returns the first
  `N` levels of each side of the seeded book of `S`, or the whole side where it holds fewer
  than `N`. Checked at least at the smallest accepted limit, one accepted value below
  DEFAULT, DEFAULT, one accepted value above DEFAULT, and MAX.
- **AC-12.** An accepted limit larger than the number of levels a side holds: status 200,
  and that side holds every seeded level once, with nothing added to fill it up.
- **AC-13.** A limit above the maximum: `limit=` MAX plus one, and `limit=` a 30-digit
  number, each get the answer the official docs specify for a limit above the maximum (F-5).
  The spec states which it is: status 200 with at most MAX levels on each side, or an error
  response as in AC-24 with the documented code.
- **AC-14.** `limit=0` gets the answer the official docs specify (F-5).
- **AC-15.** `limit=-1` gets the answer the official docs specify (F-5).
- **AC-16.** A limit that is not a whole number: `limit=abc` and `limit=1.5` each get the
  answer the official docs specify (F-5).
- **AC-17.** An empty limit, `limit=`, gets the answer the official docs specify (F-5).

**The `symbol` parameter**

- **AC-18.** No `symbol`: `GET /api/v3/depth` and `GET /api/v3/depth?limit=5` each get an
  error response as in AC-24, with the status, `code` and `msg` the official docs specify
  for a mandatory parameter that was not sent (F-6).
- **AC-19.** An empty symbol, `symbol=`, gets the answer the official docs specify (F-6).
- **AC-20.** An unknown symbol: `symbol=NOSUCHPAIR`, upper-case letters only and not a seeded
  symbol, gets an error response as in AC-24 with the status, `code` and `msg` the official
  docs specify for a symbol the exchange does not list (F-7).
- **AC-21.** A seeded symbol written in lower case gets the answer the official docs specify
  (F-7). The spec states which it is: the same response as for the upper-case spelling, or
  an error with a stated code.
- **AC-22.** A symbol with a character that is neither a letter nor a digit: `symbol=BTC-USDT`
  and `symbol=BTC%2FUSDT` each get the answer the official docs specify (F-7).
- **AC-23.** With two seeded symbols `S1` and `S2` whose seeded books differ, a request for
  `S1` returns the levels of `S1` and a request for `S2` returns the levels of `S2`.

**Error responses**

- **AC-24.** Every error response named in AC-13 to AC-22 and AC-25 has: the HTTP status the
  official docs specify for that error (F-8); the `Content-Type` of AC-1 (F-9); and a body that
  parses as one JSON object with exactly the members the official docs specify for an error
  (F-9): `code`, a negative JSON integer, and `msg`, a JSON string. `code` is the documented
  code for the case, and `msg` is the documented text, character for character.
- **AC-25.** A request with two faults, no `symbol` and `limit=0`, gets exactly one error
  response: the one for the fault that the spec's stated order of checks puts first (F-10).
- **AC-26.** After each request of AC-13 to AC-22 and AC-25, `GET /api/v3/depth?symbol=S`
  sent to the same server is answered as in AC-10.

**Seeded and repeatable**

- **AC-27.** The same request sent twice to one running server gets two bodies that are
  equal byte for byte.
- **AC-28.** After the server is stopped and started again with the same start-up input,
  the same request gets a body equal byte for byte to the one from before the restart.
- **AC-29.** For the start-up input in the spec's test contract, the levels returned equal
  the levels the test contract writes down, string for string, on Linux and on macOS. Not
  checkable by one HTTP test: it is checked by running the black-box tests, whose expected
  values are written in the spec, on both platforms. A run on one platform shows it for that
  platform only.

**What stays as it is**

- **AC-30.** `POST`, `PUT` and `DELETE` on `/api/v3/depth` each get what the server gives for
  another method on any known path: status 405 and the header `Allow: GET`. This is item 2
  under "Unverified" in `docs/COMPATIBILITY.md`; the ticket keeps it and does not settle it.
- **AC-31.** `GET /api/v3/ping`, `GET /api/v3/time` and unknown paths are answered as before.
  Checked by running the tests that existed before this ticket: the must-pass unit tests and
  the `tests/compat` test cases pass with their assertions unchanged. No engine or feed
  specification test is changed, skipped or deleted.

**Client libraries**

- **AC-32.** ccxt, at the version pinned in `tests/compat/requirements.txt` and with only its
  base URL changed, asked through its own order-book call for `S` with a limit of `N`,
  returns without raising, and its bids and asks equal, as numbers, the first `N` levels of
  each side of the seeded book of `S`. Which ccxt call that is: design, section 9, OQ-2.
- **AC-33.** The same for python-binance at its pinned version.

**Tests and fixtures**

- **AC-34.** Every automated test added by this ticket passes with no network other than
  loopback. Not checkable over HTTP: the test harness fails any test that tries to resolve
  a host other than loopback, as `tests/compat/conftest.py` does, and the server's source
  opens no outbound connection. Running the suites with the network switched off confirms
  both.
- **AC-35.** Nothing in the change is presented as a recorded exchange response unless it
  was recorded, and every recorded file says which exchange it came from, when, and with
  which tool.

**Docs and running it**

- **AC-36.** The docs say what is true. The `GET /api/v3/depth` row in
  `docs/COMPATIBILITY.md` has the status and notes that apply. Everything the spec marks
  `UNVERIFIED` is in that file's "Unverified" list and marked at the code it affects.
  `README.md`, `docs/PLAN.md` and the server's start-up message say nothing this change made
  untrue. No measured result is added.
- **AC-37.** The documented command for starting the server with a seeded book, run as
  written from the repository root after a build, gives a server that answers as in AC-1.

**Constraint**

- **AC-38.** Nothing is restructured: no existing file is moved or renamed, no existing
  dependency is replaced, no third-party dependency is added, and existing interfaces change
  only where the spec says this endpoint needs it. Not checkable over HTTP: it shows in the
  diff.

**From the decisions of section 7**

Each of AC-39 to AC-46 puts one decision into a form that can be checked, and names it.

- **AC-39.** The book code is reused and not replaced (Q-1). Every level a response carries
  was placed in the engine's order book through its `add()` operation and read from it
  through its `depth()` operation. Price levels for the mock exchange are held nowhere else,
  and nothing stands in for either operation. The endpoint depends on no other operation of
  the engine. Not checkable over HTTP: it shows in the source.
- **AC-40.** `docs/PLAN.md` notes that `GET /api/v3/depth` was taken ahead of its place in
  Phase 2 as a one-off exception, that the order of work is otherwise unchanged, and that no
  other item of Phases 1 to 6 is opened by it (Q-2). Not checkable over HTTP.
- **AC-41.** Two different seeds give two different books (Q-3). Take two different seeds
  `A` and `B` from the spec's test contract, and two servers whose start-up inputs differ in
  the seed only. `GET /api/v3/depth?symbol=S` returns from the first the levels the contract
  gives for `A` and from the second the levels it gives for `B`, and the two responses
  differ in at least one price or quantity.
- **AC-42.** No seed, no book (Q-3). A server whose start-up input names a symbol `X` and
  carries no seed answers `GET /api/v3/depth?symbol=X` with the answer the spec states for a
  symbol the server holds no book for (F-7, F-13). The spec states which answer that is, and
  whether it is the answer of AC-20. Whichever it is, the body carries no price level, and
  if it is an error it is an error response as in AC-24.
- **AC-43.** The largest accepted limit on a book that is deeper (Q-4).
  `GET /api/v3/depth?symbol=D` with `limit=` MAX returns exactly MAX levels in `bids` and
  exactly MAX levels in `asks`: the first MAX levels of each side of the seeded book of `D`.
- **AC-44.** A limit above the maximum on that book (Q-4). `GET /api/v3/depth?symbol=D` with
  `limit=` MAX plus one gets the answer of AC-13. Where that answer has status 200, each side
  holds exactly MAX levels: the same levels, in the same order, as in AC-43.
- **AC-45.** `tests/conformance/README.md` and the passages about that directory in
  `docs/PLAN.md`, `docs/DESIGN.md` and `docs/COMPATIBILITY.md` each describe it as the place
  of the offline, automated black-box tests, this ticket's among them (Q-6). Each describes
  the comparison against the Spot Testnet as separate work: run by hand, not written yet, and
  due a subdirectory of its own when it is written. Not checkable over HTTP.
- **AC-46.** No new recordings (Q-7). The change adds no recorded exchange response and
  changes none. Where the spec or a test uses a recorded response, it is one of the twelve
  depth snapshots in `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl`, it is named there
  as recorded from Binance.US, a separate service, and it is used as evidence of the shape
  of a 200 response only: its keys and JSON types, not its values, which is how
  `docs/COMPATIBILITY.md` uses the word. No expected value in a test comes from it, and
  nothing it shows is entered as verified for the API the mock targets. Not checkable over
  HTTP: it shows in the diff, the spec and the tests.

## 6. Traceability

| Point of the goal (section 1) | Criteria |
|---|---|
| A valid snapshot for one symbol | AC-1 to AC-9, AC-23 |
| The documented response shape, prices and quantities as strings | AC-1, AC-2, AC-3, AC-4, AC-5, AC-6 |
| Bids sorted high to low | AC-7 |
| Asks sorted low to high | AC-8 |
| No crossed book | AC-9 |
| Default `limit` | AC-10 |
| Valid `limit` values | AC-11, AC-12, AC-43 |
| Out-of-range `limit` values | AC-13, AC-14, AC-15, AC-44; AC-16 and AC-17 go one step further (Q-8) |
| Missing symbol | AC-18; AC-19 goes one step further (Q-8) |
| Unknown symbol | AC-20; AC-21 and AC-22 go one step further (Q-8) |
| Binance's error format | AC-24, AC-25, AC-26 |
| A deterministic, seeded book, so that tests are repeatable | AC-27, AC-28, AC-29, AC-41, AC-42, and the expected values of AC-10 to AC-12 and AC-43 |
| Out of scope | Section 4. No criterion. |
| Automated tests run offline | AC-34 |
| Nothing made up is presented as recorded | AC-35 and AC-46 (Q-7) |
| The existing stack is reused, nothing is restructured | AC-31, AC-38 |
| The book code is reused | AC-39 |

AC-30, AC-32, AC-33, AC-36 and AC-37 come from this repository's rules, not from a point of
the goal: `CLAUDE.md` asks for a client-library test and an updated compatibility row for
every new endpoint, and a documented command has to work as written. AC-40 and AC-45 are
about the plan and the test directories (Q-2, Q-6).

| Decision (section 7) | Criteria | Also carried in |
|---|---|---|
| Q-1: A | AC-39; the criteria that need a seeded book, listed in section 5 | Sections 3 and 4 |
| Q-2: A | AC-40 | Sections 3 and 4 |
| Q-3: A, with i | AC-41, AC-42 | Sections 3 and 4, the terms, F-13 |
| Q-4: A | AC-43, AC-44 | Section 3, the terms, F-4, F-5 |
| Q-5: A | AC-3 | Sections 3 and 4, F-12 |
| Q-6: A | AC-45 | Sections 3 and 4 |
| Q-7: no new recordings | AC-46, beside AC-35 | Section 4, the terms, section 8 |
| Q-8: all five readings kept | No criterion of its own | |

## 7. Questions and decisions

Every question is decided. Each keeps the options worth recording, the decision, and the
reason for it.

### Q-1. Which book the endpoint reads

The only book for the mock exchange is `OrderBook` in `src/engine`, and `CLAUDE.md` rules out
a substitute for engine logic that is missing.

- **A. The engine's own book.** The least that serves is `add()` for limit orders that do not
  cross, and `depth()`: step 1 of the Phase 1 order of work in `docs/PLAN.md`
  (`tests/unit/engine/test_resting_orders.cpp`, "No matching"). The endpoint seeds the book
  through `add()` and serves `depth()`, and the server binary links the engine.
- **B. Write the endpoint against the `OrderBook` interface before the two methods exist.**
  Seeding then throws `NotImplemented`, and every criterion that needs a 200 response fails
  until they do.
- **C. A temporary stand-in.** A read-only table of seeded levels outside `src/engine`, to be
  replaced by the engine. What a client sees is the same as under A. The stand-in would
  store, order and cut off levels, which is what `depth()` is specified to do, so it would
  duplicate engine logic, need an exception to the rule against substitutes, and have to be
  removed later.

**Decision: A.** The endpoint seeds the book through `add()` and reads it through `depth()`
(AC-39), and depends on no other part of the engine. There is no stand-in: one book, with one
implementation of level ordering and aggregation, is what a client sees.

What follows from it is settled in the design: a server whose books cannot be built does not
start, and serves no level from anywhere else (design 6.1); unit tests that go through the
two methods carry the engine label (design 7.3); how seeding stands with architecture rule 4
is OQ-1 (design, section 9).

### Q-2. The phase

`docs/PLAN.md` puts `GET /api/v3/depth` in Phase 2, after Phase 1, while the current phase is
Phase V, whose "Not in this phase" list names further work on the mock exchange.

- **A. A stated one-off exception,** noted in `docs/PLAN.md`. The plan and the work agree, and
  nothing else from Phases 1 to 6 is opened by it.
- **B. Change the order of work** so that mock-exchange tickets run alongside Phase V.
- **C. Wait** until Phase V and Phase 1 are done.

**Decision: A.** The endpoint needs only `OrderBook::add()` for orders that do not cross and
`OrderBook::depth()` (Q-1), so it can be built without the rest of Phase 1. The order of work
is otherwise unchanged: the "Order of work" paragraph and the Phase V list in `docs/PLAN.md`
stay as they are. AC-40 is the criterion.

### Q-3. What "seeded" means, and how the seed reaches the server

- **A. Generated from a number.** The start-up input carries an integer seed, and the server
  builds the book from it by a procedure the spec defines exactly. A deep book costs nothing
  to describe (Q-4). The procedure must give the same book on every platform, which rules out
  anything that differs between standard libraries, the same constraint rule 6 puts on the
  state hash.
- **B. Loaded from a list.** The start-up input lists the levels of each symbol. Nothing is
  generated, but a book of thousands of levels is impractical to write by hand, and the spec
  would have to say what happens to a list that is crossed, repeats a price, has a zero
  quantity, or is off the symbol's tick size.

And for a server started without any seed:

- **i. No book.** The seed is opt-in.
- **ii. A built-in default.** Every configured symbol gets a default seeded book.

**Decision: A, with i.**

- The procedure gives the same book on every platform, and two different seeds give two
  different books (AC-41).
- A server started without a seed holds no book. The command that runs the server with a book
  names a start-up input that has one (AC-37).
- What a depth request to a server without a seed gets is stated by the spec (AC-42, F-7,
  F-13).
- No book is loaded from a list of levels, and there is no default book. An explicit seed
  keeps the config the only source of what the server holds.

Expected values come from the spec: a table for the written-out levels, and the procedure for
the rest.

### Q-4. How deep the seeded book is, against the documented maximum

AC-10 needs a book with more than DEFAULT levels on each side, or "the default" cannot be
told apart from "everything". The same holds at the top: a limit above MAX is cut down to
MAX, and only a book with more than MAX levels on a side can show it.

- **A. One seeded symbol holds more than MAX levels on each side.** With the maximum of 7500
  that is more than 15000 levels. The cap is observable and AC-11 at MAX returns exactly MAX
  levels; responses at that limit are large; in practice this needs the generated seed of Q-3.
- **B. The deepest seeded book holds more than DEFAULT and fewer than MAX levels on a side.**
  The default is observable, the cap is not.

**Decision: A,** so that the cap can be observed. AC-43 and AC-44 observe it.

### Q-5. What `lastUpdateId` is

The response carries an update ID (AC-3). Nothing in the server produces one:
`engine::DepthSnapshot` has bids and asks only, and open decision 7 in `docs/DESIGN.md`
("Depth update ids") notes that the book does not track one.

- **A. A constant set by the start-up input.** The same number on every request while the
  server runs, since nothing changes a book. It needs no engine change. Phase 3 will have to
  give the number its real source.
- **B. Settle open decision 7 first,** saying what counts as an update and what numbers it.
  The ID would already have its Phase 3 meaning, at the price of an engine design decision
  taken ahead of Phase 1.

**Decision: A.** `lastUpdateId` is a constant that comes from the start-up input: the same
number on every request while the server runs. A book that never changes needs no counter.
AC-3 is the criterion. Open decision 7 in `docs/DESIGN.md` stays open for Phase 3, and
nothing is added to the engine for it.

### Q-6. What "conformance tests" are, and where the black-box tests live

Two different things could go by that name: offline, automated tests of the server against
the spec, and scripts run by hand that send the same request to the Spot Testnet and to
fauxchange and compare the shapes.

- **A. `tests/conformance` takes the offline black-box tests,** and the planned Testnet
  comparison gets a subdirectory of its own later.
- **B. The black-box tests go to a new directory,** and `tests/conformance` is kept for the
  Testnet scripts.
- **C. The black-box tests go into `tests/compat`,** beside the client-library tests whose
  harness they would share. "Compat" would then cover both raw HTTP and client libraries.

**Decision: A.** The offline tests run automatically and the Testnet scripts do not exist yet,
so the directory goes to the tests that exist. This ticket creates no subdirectory for
the Testnet comparison, names none, and writes no Testnet script. Client-library tests stay
in `tests/compat`. The four documents of AC-45 say so.

### Q-7. Real responses for comparison

On 2026-12-27, from the development machine, `https://api.binance.com/api/v3/ping` answered
HTTP 451 and `https://api.binance.us/api/v3/ping` answered HTTP 200. That agrees with what
the repository recorded on 2026-12-13 (`docs/COMPATIBILITY.md`, "Endpoints the feed reads";
`docs/PLAN.md`, Phase V findings; `docs/DECISIONS.md`, entry 1). The main exchange's public
REST API is therefore blocked from there, and no way around the block is proposed
(`CLAUDE.md`, rule 13). The market-data-only host of `docs/DECISIONS.md` entry 1 is not used,
for the reason given there.

- **A. No recorded responses.** The spec rests on the official docs alone, and the tests
  compare against the spec. Whatever the docs leave unsaid stays `UNVERIFIED`.
- **B. Recorded responses from Binance.US, as evidence of shape only.** Either the twelve
  depth responses already committed in `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl`,
  which show only the success shape, or new recordings that include errors. Binance.US is a
  separate service with its own docs, and `docs/COMPATIBILITY.md` notes the two are not
  identical (maximum `limit` 5000 there, 7500 on the main exchange). Its responses can support
  a choice and cannot verify a fact about the API the mock targets. `docs/DECISIONS.md` entry
  26 notes the open point about redistributing recorded market data.

**Decision: no new recordings. Of option B, its first form only.**

- No response is recorded for this ticket, from any exchange. New Binance.US recordings could
  not settle a fact about the API the mock targets.
- The twelve committed depth snapshots may be used as evidence of the shape of a success
  response, and of nothing else. They are named as coming from Binance.US, a separate
  service, wherever they are used.
- Whatever the official docs do not settle stays `UNVERIFIED`.
- AC-46 is the criterion, beside AC-35.

### Q-8. Readings of the goal

**Decision: all five are kept.**

1. "For one symbol" is read as one symbol per request. The server may hold several, and
   AC-23 checks that the parameter selects among them.
2. A best bid equal to the best ask counts as crossed (AC-9). The feed uses the same rule
   (`docs/DESIGN.md`, "Decisions made in Phase V").
3. AC-16, AC-17, AC-19, AC-21 and AC-22 go past the words "out-of-range", "missing" and
   "unknown": a limit that is not a number, an empty limit, an empty symbol, a lower-case
   symbol, a symbol with other characters. The server has to answer them somehow, and a bot
   can send them.
4. No book changes while the server runs, because nothing in scope can change one.
5. AC-32 and AC-33 are included because `CLAUDE.md` requires a client-library test for every
   new REST endpoint.

## 8. Facts to verify

The facts about the real API that this ticket rests on, to be checked against the official
Binance Spot API docs. The findings, each with its page, section and date, are in
[design.md](design.md), section 1.3; the docs were read on 2026-12-27. The baseline before
that was commit `bbc11e7` (2026-12-11), checked on 2026-12-13. The last column is what this
repository had recorded before the check.

By the decision on Q-7, no response is recorded for this ticket. The twelve Binance.US depth
snapshots already in `tests/fixtures` may be cited as evidence of the shape of a success
response (F-1), named as Binance.US and not as a check of the Spot docs. They settle no
fact below. A fact the docs do not settle is marked `UNVERIFIED`, with what fauxchange does.

| # | Fact | Recorded before the check |
|---|---|---|
| F-1 | The members of the 200 response of `GET /api/v3/depth`, their JSON types, and whether any others can appear | `lastUpdateId`, `bids`, `asks`, from docs.binance.us for the feed (`docs/COMPATIBILITY.md`, "Endpoints the feed reads"). Not recorded for the mock's own baseline. |
| F-2 | The form of one level, and how many digits follow the decimal point in prices and quantities | `["price", "quantity"]` as decimal strings, same source as F-1. `src/common/fixed_point.hpp` prints eight decimals and says the API does; the first depth diff in the committed Binance.US recording shows eight. Neither is a check against the Spot docs. |
| F-3 | The order of `bids` and of `asks` as the docs state it | Not recorded for the mock. The goal states it. |
| F-4 | `limit`: the default, the maximum, the minimum, and whether every whole number in between is accepted or only certain values. The maximum also fixes how deep the deepest seeded book has to be (Q-4, AC-43) | Default 100, maximum 7500, raised on 2026-11-24 (`docs/PLAN.md`, Phase 2 findings; `docs/COMPATIBILITY.md`, REST endpoints). Minimum and accepted set: not recorded. |
| F-5 | What the API answers for a `limit` above the maximum, for 0, for a negative number, for text, for a decimal, for an empty value, and for a number too large for 64 bits: adjusted and served, or an error with which status, code and message. For a limit above the maximum, the answer is observed on a book deeper than the maximum (AC-44) | Not recorded. |
| F-6 | The status, `code` and exact `msg` for a request with no `symbol`, and for `symbol=` empty. If the message contains the parameter's name, the filled-in text | `-1102 MANDATORY_PARAM_EMPTY_OR_MALFORMED`, "A mandatory parameter was not sent, was empty/null, or malformed.", copied from `errors.md` (`docs/COMPATIBILITY.md`, "Error codes"). Which request returns it: not recorded. |
| F-7 | The status, `code` and exact `msg` for a symbol the exchange does not list, for a listed symbol in lower case, and for a symbol with characters other than letters and digits. Also bears on AC-42 | `-1121 BAD_SYMBOL`, "Invalid symbol." and `-1100 ILLEGAL_CHARS`, "Illegal characters found in a parameter.", same source. Which applies to which case: not recorded. |
| F-8 | The HTTP status that goes with each error code used | `UNVERIFIED` (`docs/COMPATIBILITY.md`, "Error codes" and item 5 under "Unverified"). The docs give only the general rule: 4XX for malformed requests. |
| F-9 | The members of an error body, whether any besides `code` and `msg` can appear, and the `Content-Type` of an error response | Body `{"code": <negative int>, "msg": "..."}` (`docs/PLAN.md`, Phase 2). `Content-Type: application/json;charset=UTF-8` was observed on ping and time responses only (`docs/COMPATIBILITY.md`, "Verified behavior"). |
| F-10 | Which error is returned when a request is wrong in more than one way | Not recorded. |
| F-11 | Every parameter the docs list for this endpoint besides `symbol` and `limit`, and what the API does with a parameter it does not know | `symbol` and `limit` only, from docs.binance.us for the feed. Not recorded for the mock. |
| F-12 | What the docs say `lastUpdateId` is: its type, its range, and its relation to the depth diff stream. The constant of Q-5 has to be a value the documented type and range allow | It "has to line up with the `U`/`u` ids of the diff events" (`docs/COMPATIBILITY.md`, "WebSocket market streams"). Open decision 7 in `docs/DESIGN.md`, which stays open (Q-5). |
| F-13 | What the API answers for a listed symbol whose book is empty on one or both sides. AC-42 relies on it: a server without a seed can name symbols and holds no book for them, and the spec says whether such a symbol is answered as one the exchange does not list (F-7) or as a listed symbol with an empty book (this fact) | `-1112 NO_DEPTH`, "No orders on book for symbol.", status "undecided"; the docs "do not say which requests return it" (item 4 under "Unverified"). |
