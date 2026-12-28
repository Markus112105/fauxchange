# Ticket 0001-depth: an order book snapshot from `GET /api/v3/depth`

Status: approved by the owner on 2026-12-27. Written 2026-12-27 by `product-manager`, and
revised the same day to record the owner's decisions.

The owner answered all eight open questions on 2026-12-27. Each decision is recorded under
its question in section 7 and carried through the other sections. No question is open.

One decision governs how results on this ticket are read. The book is seeded through
`OrderBook::add()` and read through `OrderBook::depth()`. The owner writes both, nobody else
does, and there is no stand-in (Q-1). Until those two methods exist, the criteria listed
under "Criteria that wait for the owner's code" in section 5 cannot pass. That is the
expected state, not a defect of this ticket.

What the revision changed: the decisions in section 7; their consequences in sections 3, 4,
6 and 8 and in the terms of section 5; the pointer at the end of AC-3; and eight new
criteria, AC-39 to AC-46. AC-1 to AC-38 are otherwise as the owner approved them.

## 1. Goal

> Goal: GET /api/v3/depth returns a valid order book snapshot for one symbol.
> It should cover at least:
> - the documented response shape, with prices and quantities as strings
> - bids sorted high to low, asks sorted low to high, and no crossed book
> - default, valid, and out-of-range limit values
> - missing and unknown symbols, using Binance's error format
> - a deterministic, seeded book so tests are repeatable
> Out of scope: WebSockets, order placement, authentication, and a frontend.
>
> Automated tests must run offline. If you need real responses for comparison,
> record a few from Binance's public market data endpoint as fixtures. If the
> endpoint is blocked, tell me instead of inventing fixtures.

About the work as a whole the owner also said:

> Reuse the existing stack and book code. Don't restructure.

## 2. Background

What exists today that this ticket builds on or runs into.

- **The server.** `src/main.cpp` wires an HTTP server to a router and nothing else.
  `src/api/rest/router.cpp` answers `GET /api/v3/ping` and `GET /api/v3/time`. An unknown
  path gets 404 with a small HTML body; another method on a known path gets 405 with an
  `Allow` header. The router is built from a clock only (`src/api/rest/router.hpp`): it has
  no symbols and no book to read.
- **Symbols.** `src/common/config.hpp` and `config.cpp` read `listen`, `symbols` (name, base
  and quote asset, tick size, step size) and `accounts` from a JSON config file. Unknown keys
  are errors. Started without `--config`, the server knows no symbol. The example,
  `config/fauxchange.example.jsonc`, lists `BTCUSDT` and `ETHUSDT`. Nothing reads the symbol
  list yet.
- **Numbers.** `src/common/fixed_point.hpp` has `Price` and `Quantity`, 64-bit integers in
  units of 1e-8, with exact parsing and a formatter that always prints eight decimals.
- **The book.** `src/engine/order_book.hpp` declares `OrderBook` with `add`, `cancel`,
  `best_bid`, `best_ask`, `depth(max_levels)` and `state_hash`. Every body in
  `src/engine/order_book.cpp` throws `NotImplemented`. `CLAUDE.md` reserves that logic for
  the owner and forbids a substitute for it. `src/engine/types.hpp` has the result type
  `DepthSnapshot`: bids and asks, no update ID. The server binary does not link the engine
  (`src/CMakeLists.txt`). The repository's other two books cannot serve here either:
  `src/feed/book_sync` is owner-written and equally unimplemented, and
  `src/viewer/demo/placeholder_book.*` is confined to the viewer's DEMO mode by rule.
- **Tests.** Router unit tests are in `tests/unit/api/test_rest_router.cpp`. `tests/compat`
  runs ccxt 4.5.97 and python-binance 1.0.38 against the real binary on a free loopback port
  and fails any test that resolves a host other than loopback (`tests/compat/conftest.py`).
  It starts the server with a config that holds only `listen`. `tests/conformance` holds a
  README and no tests.
- **Docs.** `docs/PLAN.md` lists this endpoint under Phase 2. `docs/COMPATIBILITY.md` has its
  row as "planned" with the note "Default limit 100, maximum 7500", and an error-code table
  whose HTTP status is `UNVERIFIED` for every code this ticket could use.
- **Recorded data.** `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl` holds twelve depth
  responses recorded from Binance.US for the feed's tests. The server reads nothing from
  `tests/fixtures` (`tests/fixtures/README.md`).

## 3. Scope

When this ticket is done, the following is true for anyone talking to a fauxchange server
over HTTP.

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
  supported platforms. A different seed gives a different book. Nothing in this ticket
  changes a book after start-up.
- A server started without a seed holds no book, as today, and returns no price level (Q-3).
- The update ID is a constant that comes from the start-up input (Q-5).
- Unmodified ccxt and python-binance clients, with only the base URL changed, can fetch the
  order book.
- The docs say what the server now does, and what is still `UNVERIFIED`. `docs/PLAN.md`
  notes that this endpoint was taken ahead of its phase as a one-off exception (Q-2), and
  the docs describe `tests/conformance` as the place of the offline black-box tests (Q-6).

**Constraints from the owner.** The work reuses the existing stack (C++20, the existing HTTP
server and router, the fixed-point types, the config loader, Catch2, pytest with the pinned
client libraries) and restructures nothing. "Reuse the book code" is met as written (Q-1):
the book behind the endpoint is the engine's `OrderBook`, filled through `add()` and read
through `depth()`.

**What this ticket waits for.** `OrderBook::add()` for orders that do not cross, and
`OrderBook::depth()`, both written by the owner. They are step 1 of the Phase 1 order of
work in `docs/PLAN.md`, and the `[book]` tests in `tests/unit/engine/test_resting_orders.cpp`
specify them. They are the owner's work and not a deliverable of this ticket's agents. The
endpoint depends on no other part of the engine. The spec is written now. Until the two
methods exist, every point in the list above that needs a seeded book is not yet true;
section 5 says which criteria that is.

**What the spec's test contract must provide,** so that the criteria below can be observed
from outside:

- a documented way to start the server with a seed, which is an integer in the start-up
  input (Q-3), and a start-up input that names at least one symbol and carries no seed
  (AC-42);
- the procedure that builds each symbol's book from the seed, defined exactly: no step whose
  result depends on the platform or the standard library, and only orders that do not
  cross, since that is all the owner's `add()` is asked to take here (Q-1);
- the seeded levels given by the spec itself, so that expected values come from the spec and
  never from a server's answer or from the implementation. One book is now longer than twice
  MAX levels (Q-4). Whether the spec writes every level of it out, or writes part of it out
  and defines the rest by the procedure, is the architect's choice; the spec says which
  levels are written out;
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

Excluded by the owner:

- WebSockets: no depth diff stream, no stream server, nothing from Phase 3.
- Order placement: no `POST /api/v3/order`, no cancel, no matching. No request changes a book.
- Authentication: no API key, no signature, no `timestamp` or `recvWindow` check.
- A frontend of any kind.

Excluded by the owner's decisions of 2026-12-27 (section 7):

- A stand-in for the book: any store of price levels for the mock exchange other than the
  engine's `OrderBook`, temporary or not (Q-1).
- Anyone but the owner writing, completing or changing `OrderBook::add()` or
  `OrderBook::depth()` (Q-1).
- Any other item of Phases 1 to 6. The exception is for this endpoint alone, and the order
  of work in `docs/PLAN.md` does not change (Q-2).
- A book loaded from a list of levels, and a default book for a server started without a
  seed (Q-3).
- The Testnet comparison scripts and the subdirectory they will get. Both come later (Q-6).
- Recording any new response from any exchange, and any use of the market-data-only host of
  `docs/DECISIONS.md` entry 1 (Q-7).

Also not part of this ticket, so that nobody assumes it:

- Any agent of the ticket workflow writing, completing or changing owner-written code
  (`src/engine`, `src/replay`, `src/feed/book_sync`, `src/feed/verifier`), or weakening the
  tests that specify it.
- Any part of the engine other than the two methods named above: matching, orders that
  cross, cancel, best bid and best ask, the state hash, balances, validation. The endpoint
  needs none of it.
- The other Phase 2 endpoints: `exchangeInfo`, `trades`, `ticker/bookTicker`, and every signed
  endpoint.
- Rate limiting, request weights and the `x-mbx-used-weight` headers (item 6 under
  "Unverified" in `docs/COMPATIBILITY.md`).
- Any request parameter the official docs list for this endpoint other than `symbol` and
  `limit`. The architect lists them and says what the server answers when one is sent (F-11).
- A meaning for the update ID beyond this endpoint. It is a constant here (Q-5). Lining it up
  with a diff stream is Phase 3, and open decision 7 in `docs/DESIGN.md` stays open.
- A seeded book that is empty on one or both sides. Whether a seed can produce one is for
  the spec to say; what the real API answers is F-13. A server started without a seed is a
  different case and is in scope (AC-42).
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
  for this endpoint. `docs/COMPATIBILITY.md` records 100 and 7500, checked on 2026-12-13
  against docs commit `bbc11e7`; the architect confirms both (F-4).
- **Accepted limit**: a `limit` value the official docs say this endpoint accepts (F-4).
- **As the official docs specify**: the value the spec records together with its source. If
  the docs do not settle it, the spec marks it `UNVERIFIED` and states what fauxchange does;
  the test then checks the stated value and is tagged as covering an unverified behavior.
  No recorded response is used to settle such a value (Q-7).

Requests are `GET` with query parameters and no body unless a criterion says otherwise.
Prices and quantities are compared as decimal numbers, not as text, except where a criterion
says "string for string" or "byte for byte".

**Criteria that wait for the owner's code**

By the owner's decision on Q-1, every book is filled through `OrderBook::add()` and read
through `OrderBook::depth()`, and the owner writes both. Today both throw `NotImplemented`,
so no server can hold a seeded book yet.

| Criteria | Before the owner's `add()` and `depth()` exist |
|---|---|
| AC-1 to AC-12, AC-23, AC-26 to AC-29, AC-32, AC-33, AC-37, AC-41, AC-43 | Cannot pass. Each needs a response that carries seeded levels. AC-27 and AC-28 are worded for any request; they count as met only when shown for a request that returns levels. |
| AC-13 to AC-17, AC-21, AC-44 | Depends on the spec. Each is sent with a seeded symbol. Where the spec makes the answer a 200 response with levels, the criterion cannot pass. Where the spec makes it an error, the spec's test contract says whether that error can be seen on a server that holds no book. |
| AC-18 to AC-20, AC-22, AC-24, AC-25, AC-30, AC-31, AC-34 to AC-36, AC-38 to AC-40, AC-42, AC-45, AC-46 | Do not need a seeded book. AC-24 applies to each error response as that response becomes observable. |

That the first group cannot pass is the expected state, not a defect of this ticket.

- A test for one of those criteria that fails because one of the two methods throws
  `NotImplemented` shows that state. It is not a fault in the code, in the test or in the
  spec, and nothing is changed to make it pass. The same goes for a unit test that goes
  through the two methods.
- A test that fails for any other reason is a failure like any other.
- The tests are written all the same. None is skipped, weakened or made to pass by other
  means, and nobody but the owner writes the two methods (`CLAUDE.md`, owner-written code).
- The ticket is done when every criterion is met, these included. A report on it before then
  lists them as waiting for the owner's code: not as passed, and not as defects.
- AC-34 says every added test passes with no network other than loopback. Its checks (the
  harness guard, the reviewer's reading, the run with the network switched off) can be made
  at once. It is met in full only when the waiting tests pass, with the network off as well.
- AC-36 holds at every stage: while criteria wait, the docs say so and do not call the
  endpoint working.

**Response shape**

- **AC-1.** `GET /api/v3/depth?symbol=S` is answered with HTTP status 200, the header
  `Content-Type: application/json;charset=UTF-8`, and a body that parses as one JSON object.
- **AC-2.** That object has exactly the members the official docs specify for this response,
  no more and no fewer, each with the documented JSON type (F-1). Recorded so far, from the
  docs of the exchange the feed reads: `lastUpdateId`, `bids`, `asks`.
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
  (F-9). Recorded so far: `code`, a negative JSON integer, and `msg`, a JSON string. `code`
  is the documented code for the case, and `msg` is the documented text, character for
  character.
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
  values are written in the spec, on both platforms. If they are run on one platform only,
  the criterion is reported as checked there and not as met.

**What stays as it is**

- **AC-30.** `POST`, `PUT` and `DELETE` on `/api/v3/depth` each get what the server gives
  today for another method on a known path: status 405 and the header `Allow: GET`. This is
  item 2 under "Unverified" in `docs/COMPATIBILITY.md`; the ticket keeps it and does not
  settle it.
- **AC-31.** `GET /api/v3/ping`, `GET /api/v3/time` and unknown paths are answered as before.
  Checked by running the tests that exist before this ticket: the must-pass unit tests and
  the `tests/compat` test cases pass with their assertions unchanged. Checked by the reviewer
  on the diff: no engine or feed specification test is changed, skipped or deleted, and none
  passes because of code the owner did not write.

**Client libraries**

- **AC-32.** ccxt, at the version pinned in `tests/compat/requirements.txt` and with only its
  base URL changed, asked through its own order-book call for `S` with a limit of `N`,
  returns without raising, and its bids and asks equal, as numbers, the first `N` levels of
  each side of the seeded book of `S`.
- **AC-33.** The same for python-binance at its pinned version.

**Tests and fixtures**

- **AC-34.** Every automated test added by this ticket passes with no network other than
  loopback. Not checkable over HTTP: the test harness fails any test that tries to resolve
  a host other than loopback, as `tests/compat/conftest.py` does today, and the reviewer
  confirms the server opens no outbound connection. Running the suites with the network
  switched off confirms both.
- **AC-35.** Nothing in the change is presented as a recorded exchange response unless it
  was recorded, and every recorded file says which exchange it came from, when, and with
  which tool. Checked by the reviewer.

**Docs and running it**

- **AC-36.** The docs say what is true after the change. The `GET /api/v3/depth` row in
  `docs/COMPATIBILITY.md` has the status and notes that now apply. Everything the spec marks
  `UNVERIFIED` is in that file's "Unverified" list and marked at the code it affects.
  `README.md`, `docs/PLAN.md` and the server's start-up message no longer say anything this
  change made untrue. No measured result is added. Checked by the reviewer.
- **AC-37.** The documented command for starting the server with a seeded book, run as
  written from the repository root after a build, gives a server that answers as in AC-1.

**Constraint**

- **AC-38.** Nothing is restructured: no existing file is moved or renamed, no existing
  dependency is replaced, no third-party dependency is added, and existing interfaces change
  only where the spec says this endpoint needs it. Not checkable over HTTP: checked by the
  reviewer on the diff.

**From the owner's decisions of 2026-12-27**

AC-39 to AC-46 were added when the decisions were recorded. They were not in the text the
owner read. Each puts one decision into a form that can be checked, and names it.

- **AC-39.** The book code is reused and not replaced (Q-1). Every level a response carries
  was placed in the engine's order book through its `add()` operation and read from it
  through its `depth()` operation, both as the owner wrote them. The change holds price
  levels for the mock exchange nowhere else and contains nothing that stands in for either
  operation. The endpoint depends on no other operation of the engine. No agent of the
  ticket workflow writes or changes a method body under `src/engine`. Not checkable over
  HTTP: checked by the reviewer on the diff of the agents' commits.
- **AC-40.** `docs/PLAN.md` carries a note of the owner's decision on Q-2. The note says that
  `GET /api/v3/depth` was taken ahead of its place in Phase 2 as a one-off exception, that
  the owner decided it on 2026-12-27, why, and that the order of work is otherwise unchanged
  and no other item of Phases 1 to 6 is opened by it. It says nothing that section 7 does
  not record under Q-1 and Q-2. Not checkable over HTTP: checked by the reviewer, against
  that record.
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
- **AC-45.** The four documents that describe `tests/conformance` say what it holds after
  the change (Q-6). `tests/conformance/README.md` and the passages about it in
  `docs/PLAN.md`, `docs/DESIGN.md` and `docs/COMPATIBILITY.md` each describe it as the place
  of the offline, automated black-box tests, this ticket's among them. Each describes the
  comparison against the Spot Testnet as separate work: run by hand, not written yet, and
  due a subdirectory of its own when it is written. What those documents record about the
  Testnet stays. Not checkable over HTTP: checked by the reviewer.
- **AC-46.** No new recordings (Q-7). The change adds no recorded exchange response and
  changes none. Where the spec or a test uses a recorded response, it is one of the twelve
  depth snapshots in `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl`, it is named there
  as recorded from Binance.US, a separate service, and it is used as evidence of the shape
  of a 200 response only: its keys and JSON types, not its values, which is how
  `docs/COMPATIBILITY.md` uses the word. No expected value in a test comes from it, and
  nothing it shows is entered as verified for the API the mock targets. Not checkable over
  HTTP: checked by the reviewer on the diff, the spec and the tests.

## 6. Traceability

| The owner's point | Criteria |
|---|---|
| "returns a valid order book snapshot for one symbol" | AC-1 to AC-9, AC-23 |
| "the documented response shape, with prices and quantities as strings" | AC-1, AC-2, AC-3, AC-4, AC-5, AC-6 |
| "bids sorted high to low" | AC-7 |
| "asks sorted low to high" | AC-8 |
| "no crossed book" | AC-9 |
| "default ... limit values" | AC-10 |
| "valid ... limit values" | AC-11, AC-12, AC-43 |
| "out-of-range limit values" | AC-13, AC-14, AC-15, AC-44; AC-16 and AC-17 go one step further (kept by the owner, Q-8) |
| "missing ... symbols" | AC-18; AC-19 goes one step further (kept by the owner, Q-8) |
| "unknown symbols" | AC-20; AC-21 and AC-22 go one step further (kept by the owner, Q-8) |
| "using Binance's error format" | AC-24, AC-25, AC-26 |
| "a deterministic, seeded book so tests are repeatable" | AC-27, AC-28, AC-29, AC-41, AC-42, and the expected values of AC-10 to AC-12 and AC-43 |
| "Out of scope: WebSockets, order placement, authentication, and a frontend." | Section 4. No criterion. |
| "Automated tests must run offline." | AC-34 |
| "record a few ... as fixtures. If the endpoint is blocked, tell me instead of inventing fixtures." | The owner was told (Q-7) and decided: no new recordings. AC-35 and AC-46. |
| "Reuse the existing stack ... Don't restructure." | AC-31, AC-38 |
| "Reuse the ... book code." | AC-39 |

AC-30, AC-32, AC-33, AC-36 and AC-37 come from this repository's rules, not from a point in
the goal: `CLAUDE.md` asks for a client-library test and an updated compatibility row for
every new endpoint, and the owner asked to be shown the command that runs the server.

AC-40 and AC-45 come from the owner's decisions on Q-2 and Q-6. They are about the plan and
the test directories, not about a point in the goal.

| The owner's decision (section 7) | Criteria | Also carried in |
|---|---|---|
| Q-1: A | AC-39; the waiting criteria listed in section 5 | Sections 3 and 4 |
| Q-2: A | AC-40 | Sections 3 and 4 |
| Q-3: A, with i | AC-41, AC-42 | Sections 3 and 4, the terms, F-13 |
| Q-4: A | AC-43, AC-44 | Section 3, the terms, F-4, F-5 |
| Q-5: A | AC-3 | Sections 3 and 4, F-12 |
| Q-6: A | AC-45 | Sections 3 and 4 |
| Q-7: no new recordings | AC-46, beside AC-35 | Section 4, the terms, section 8 |
| Q-8: all five readings kept | None added, none withdrawn | |

## 7. Open questions

All eight were answered by the owner on 2026-12-27. No question is open. Each question and
its options are kept below as the record of what was asked, and the decision follows it.

The owner was shown the eight questions with the orchestrator's recommendation for each, and
answered all of them at once, in these words:

> do what u recommend for all 8 and i approve the ticket

Under each question, "Shown to the owner" quotes the recommendation as the orchestrator
handed it to this role, and "Decision" says which option that is and what it means here.

### Q-1. The book: "reuse the book code" meets the owner-written code rule

The only book for the mock exchange is `OrderBook` in `src/engine`. All of its methods,
`add()` and `depth()` included, throw `NotImplemented`. `CLAUDE.md` says that logic is the
owner's, that nobody else completes it, and that missing owner code is not worked around
with a substitute. So today there is no book to seed and none to read a snapshot from.

- **A. The owner writes the part of `OrderBook` this needs, first.** The least that serves
  is `add()` for limit orders that do not cross, and `depth()`. That is step 1 of the Phase 1
  order of work in `docs/PLAN.md` (`tests/unit/engine/test_resting_orders.cpp`, "No
  matching"). The ticket then seeds the book through `add()` and serves `depth()`. It means:
  "reuse the book code" is met as written and no rule bends; the ticket waits for the owner;
  the server binary starts linking the engine, which `docs/DESIGN.md` expected in Phase 2.
- **B. The endpoint is written against the `OrderBook` interface now and runs later.** This
  is what was done for `FeedDriver` ("Written, never run" in `docs/PLAN.md`). It means: no
  rule bends, but seeding throws `NotImplemented` until the owner's code exists, so every
  criterion that needs a 200 response fails. The ticket cannot pass its tests or its review
  in this run, and the workflow's three-round limit would stop it.
- **C. The owner grants an exception for a stand-in.** A read-only table of seeded levels
  kept outside `src/engine`, marked temporary, to be replaced by the engine. It means: the
  ticket can be built and tested now, and what a client sees is the same as under A. The
  rule against substitutes needs an exception written by the owner, as
  `src/viewer/demo/placeholder_book.*` has one. "Reuse the book code" is then met only for
  the engine's value types and the fixed-point types. The stand-in would store, order and
  cut off levels, which is what `depth()` is specified to do, so it overlaps logic the owner
  means to write. It has to be removed when the engine arrives.
- **D. Put this ticket aside and run a first ticket that needs no book.** It means: the
  workflow gets its trial run without touching the rule, and this ticket waits for Phase 1.
  Which ticket is the owner's choice. `GET /api/v3/exchangeInfo` is on the same Phase 2 list
  and is about symbols, not books; whether the config holds everything it needs has not
  been looked at.

**Shown to the owner:**

> **The book (Q-1).** A seeded book needs either your `OrderBook::add()` for non-crossing
> orders plus `depth()`, or a written exception from you for a temporary stand-in outside
> `src/engine`. I recommend you write those two methods (step 1 of Phase 1; the `[book]`
> tests specify them); the spec can be written in the meantime. The stand-in is the route if
> you want the whole pipeline to run today.

**Decision (owner, 2026-12-27): A.**

- The owner writes `OrderBook::add()` for orders that do not cross, and `OrderBook::depth()`.
  Nobody else writes them.
- There is no stand-in. Option C was not chosen, and no exception to the rule against
  substitutes was granted.
- The endpoint seeds the book through `add()` and reads it through `depth()` (AC-39). It
  depends on no other part of the engine.
- The spec is written now.
- Until the owner's two methods exist, the criteria that need a seeded book cannot pass.
  That is the expected state, not a defect of this ticket. Section 5 lists them.

Not decided by this answer, and not decided here: when the developer's and the tester's work
start in relation to the owner's two methods. The recommendation says only that the spec can
be written in the meantime. Option B above describes what a test run meets while the two
methods still throw.

Left to the spec by this decision, without a criterion in this ticket:

- What a server started with a seed does while `add()` still throws `NotImplemented`.
  Whatever it does, it serves no level from anywhere else (AC-39).
- Where the unit tests that go through the two methods are kept, so that the tests that must
  pass today still pass (AC-31).
- How seeding meets architecture rule 4 in `CLAUDE.md`: every state-changing command goes
  through one sequenced event log. Nothing is built behind that rule yet (`docs/DESIGN.md`,
  "Not built yet (Phase 1/2)"). If the design cannot meet it without building that log, that
  is a question for the owner and not work this ticket adds.
- `docs/DESIGN.md` says the server binary does not link the engine yet. Once it does, that
  sentence falls under AC-36.

### Q-2. The phase: this endpoint is Phase 2 and the current phase is Phase V

`docs/PLAN.md` puts `GET /api/v3/depth` in Phase 2, after Phase 1 (the owner's matching
engine). The current phase is Phase V, whose "Not in this phase" list names "Any further
work on the mock exchange phases below". `CLAUDE.md` says to stay inside the current phase
and, if the plan looks outdated, to say so. The owner's request for this ticket and the plan
disagree.

- **A. This ticket is a stated exception.** The owner confirms it, and `docs/PLAN.md` gets a
  note saying that this one item was pulled forward and why. It means: the plan and the work
  agree again, and nothing else from Phases 1 to 6 is opened by it.
- **B. The order of work changes.** The owner rewrites the plan so that mock-exchange tickets
  run alongside Phase V. It means: later tickets need no exception; the "Order of work"
  paragraph and the Phase V list in `docs/PLAN.md`, and the "Current state" paragraph in
  `CLAUDE.md`, are rewritten by or for the owner.
- **C. The ticket waits** until Phase V and Phase 1 are done. It means: the plan stands as
  written and the workflow is tried later or on other work.

Under A or B the edit to `docs/PLAN.md` records a decision of the owner's. It should be made
on the owner's word, not inferred by an agent from this ticket.

**Shown to the owner:**

> **Phase order (Q-2).** `docs/PLAN.md` puts this endpoint in Phase 2, and Phase V lists
> mock-exchange work as not in this phase. I recommend a one-off exception, noted in
> `PLAN.md` on your word.

**Decision (owner, 2026-12-27): A.** This ticket is a one-off exception to the order of
work. The owner's word for the note in `docs/PLAN.md` is this decision. The note says the
first three points below and may say the fourth. It says nothing else.

1. `GET /api/v3/depth` was taken ahead of its place in Phase 2 as a one-off exception,
   decided by the owner on 2026-12-27.
2. Why: the owner chose this goal as the first ticket to run through the ticket workflow.
   The owner's request for this work asks to "run one ticket through it" and names this goal
   under "FIRST TICKET".
3. The order of work is otherwise unchanged, and no other item of Phases 1 to 6 is opened by
   it.
4. The endpoint depends on `OrderBook::add()` for orders that do not cross and on
   `OrderBook::depth()`, which the owner writes (Q-1).

Option B was not chosen: the "Order of work" paragraph and the Phase V list in
`docs/PLAN.md`, and the "Current state" paragraph in `CLAUDE.md`, are not rewritten.

AC-40 is the criterion. The reviewer checks the note against this record. This ticket does
not say who writes the note: the architect's design names the documentation the developer
updates, or the orchestrator makes the edit. Whoever writes it takes it from this record.

### Q-3. What "seeded" means, and how the seed reaches the server

Today the server cannot be given a book: the config loader rejects keys it does not know,
and the router receives only a clock. "A deterministic, seeded book" can be read two ways.

- **A. Generated from a number.** The start-up input carries an integer seed, and the server
  builds the book from it by a procedure the spec defines exactly. It means: a deep book
  costs nothing to describe (see Q-4). The spec must define the procedure so that it gives
  the same book on every platform, which rules out anything that differs between standard
  libraries, the same constraint rule 6 puts on the state hash. The tests' expected values
  come from a table in the spec. One criterion would be added: two different seeds give two
  different books.
- **B. Loaded from a list.** The start-up input lists the levels of each symbol, and
  "seeded" means "filled in advance". It means: the expected values are the list itself and
  nothing is random anywhere. A book of thousands of levels is impractical to write by hand
  (see Q-4). The spec must say what the server does with a list that is crossed, repeats a
  price, has a zero quantity, or is off the symbol's tick size.

Under either reading the owner should also say what a server started without any seed does.
Today's example config and the client-library tests' config carry none.

- **i. No book.** The server holds no book, as today, and the seed is opt-in. The command
  that runs the server with a book then names a config that has one.
- **ii. A built-in default.** Every configured symbol gets a default seeded book, so the
  example config serves depth as it is.

**Shown to the owner:**

> **What "seeded" means (Q-3).** I recommend a book generated from an integer seed by a
> procedure the spec defines exactly, and no book when no seed is given.

**Decision (owner, 2026-12-27): A, with i.**

- The start-up input carries an integer seed, and the server builds its books from it by a
  procedure the spec defines exactly. The procedure gives the same book on every platform.
- Two different seeds give two different books. That is the criterion option A announced:
  AC-41.
- A server started without a seed holds no book, as today. The seed is opt-in, and the
  command that runs the server with a book names a start-up input that has one (AC-37).
- What a depth request to a server without a seed gets is for the spec to state (AC-42,
  F-7, F-13).
- Options B and ii were not chosen: no book is loaded from a list of levels, and there is no
  default book.

Option A says the tests' expected values come from a table in the spec. With the decision on
Q-4, one book is too long for a table to be the obvious form. Section 3 leaves the form to
the architect and keeps the rule: expected values come from the spec.

### Q-4. How deep the seeded book is, against the documented maximum

AC-10 needs a book with more than DEFAULT levels on each side, or "the default" cannot be
told apart from "everything". The same holds at the top: if the docs say a limit above MAX
is cut down to MAX, only a book with more than MAX levels on a side can show it.

- **A. One seeded symbol holds more than MAX levels on each side.** With the recorded
  maximum of 7500 that is more than 15000 levels. It means: the cap is observable and
  AC-11 at MAX returns exactly MAX levels; responses at that limit are large; in practice
  this needs the generated seed of Q-3 A.
- **B. The deepest seeded book holds more than DEFAULT and fewer than MAX levels on a side.**
  It means: the default is observable; at MAX and above the tests can only see that the
  request is answered and returns every level; the cap itself is not observed, and the spec
  and the final report say so.

**Shown to the owner:**

> **Book depth (Q-4).** I recommend one symbol deeper than the maximum `limit`, so the cap
> can be observed.

**Decision (owner, 2026-12-27): A.** One seeded symbol holds more than MAX levels on each
side. AC-43 and AC-44 observe the cap on it. MAX is recorded as 7500; the architect confirms
it (F-4) before the depth of that book is fixed.

### Q-5. What `lastUpdateId` is

The response carries an update ID (AC-3). Nothing in the server produces one:
`engine::DepthSnapshot` has bids and asks only, and open decision 7 in `docs/DESIGN.md`
("Depth update ids", for the owner) notes that the book does not track one.

- **A. A constant set by the start-up input or the spec.** The same number on every request
  while the server runs, since nothing in this ticket changes a book. It means: AC-3 is met
  with no engine change; open decision 7 stays open; Phase 3 will have to give the number
  its real source.
- **B. The owner settles open decision 7 now,** saying what counts as an update and what
  numbers it, and the ticket follows that. It means: the ID already has its Phase 3 meaning;
  it is an engine design decision taken ahead of Phase 1, and under Q-1 A it may add to what
  the owner writes first.

**Shown to the owner:**

> **`lastUpdateId` (Q-5).** Nothing in the server produces one. I recommend a constant from
> the start-up input, leaving the open design decision on update IDs for Phase 3.

**Decision (owner, 2026-12-27): A, in the form recommended.** `lastUpdateId` is a constant
that comes from the start-up input: the same number on every request while the server runs.
How the start-up input gives it is for the spec to state. AC-3 is the criterion, and no new
one is needed. Open decision 7 in `docs/DESIGN.md` stays open for Phase 3, and nothing is
added to the engine for it.

### Q-6. What "conformance tests" are, and where the black-box tests live

`tests/conformance/README.md`, `docs/PLAN.md` (Phase 2), `docs/DESIGN.md` and
`docs/COMPATIBILITY.md` all define conformance tests as scripts run by hand that send the
same request to the Spot Testnet and to fauxchange and compare the shapes. The ticket
workflow in `CLAUDE.md` has `qa` write black-box conformance tests, and
`.claude/agents/qa.md` puts them in `tests/conformance`: offline, automated, against the
spec. Those are two different things under one name and in one directory.

- **A. `tests/conformance` takes the offline black-box tests,** as `qa` is told today, and
  the planned Testnet comparison gets a place of its own, a subdirectory or another name. It
  means: the four documents above are reworded. `qa` keeps the README there accurate; the
  other three have to be named in the design for the developer or done by the orchestrator.
- **B. The black-box tests go to a new directory,** named by the owner, and
  `tests/conformance` keeps its planned meaning. It means: the docs stay as they are;
  `.claude/agents/qa.md` and `.claude/agents/backend-dev.md` name the new place, a change for
  the orchestrator.
- **C. The black-box tests go into `tests/compat`,** beside the client-library tests whose
  harness they would share. It means: no new directory; "compat" then covers both raw-HTTP
  and client-library tests; the two agent definitions change as in B.

**Shown to the owner:**

> **"Conformance tests" (Q-6).** The repo already uses that name for hand-run scripts against
> the Testnet. I recommend `tests/conformance` takes the offline black-box tests and the
> Testnet scripts get their own subdirectory later. Client-library tests stay in
> `tests/compat`, also owned by `qa`.

**Decision (owner, 2026-12-27): A.**

- `tests/conformance` takes the offline, automated black-box tests, as `qa` is told today.
- The planned Testnet comparison gets a subdirectory of its own later. This ticket creates
  no such subdirectory, names none, and writes no Testnet script.
- Client-library tests stay in `tests/compat`. `qa` owns the new tests in both places.
- The four documents named above are reworded to say so (AC-45). `qa` keeps
  `tests/conformance/README.md` accurate. The passages in `docs/PLAN.md`, `docs/DESIGN.md`
  and `docs/COMPATIBILITY.md` are named in the design for the developer, or done by the
  orchestrator.
- Options B and C were not chosen: the agent definitions stay as they are.

### Q-7. Real responses for comparison: the main exchange's endpoint is blocked from here

The owner asked to be told. The orchestrator reports that today, 2026-12-27, from this
machine, `https://api.binance.com/api/v3/ping` answered HTTP 451 and
`https://api.binance.us/api/v3/ping` answered HTTP 200. This role has no network access and
did not repeat the check. It agrees with what the repository recorded on 2026-12-13
(`docs/COMPATIBILITY.md`, "Endpoints the feed reads"; `docs/PLAN.md`, Phase V findings;
`docs/DECISIONS.md`, entry 1). No response has been recorded for this ticket and none has
been written by hand.

"Binance's public market data endpoint" is read here as the main exchange's public REST API.
Phase 0 took its two live responses, for ping and time, from a market-data-only host
(`docs/COMPATIBILITY.md`, "Verified behavior"). Phase V probed that host again and did not
choose it: `docs/DECISIONS.md` entry 1 gives the reason and leaves the matter to the owner,
and entries 35, 45 and 52 record how the docs were worded afterwards. If the owner's words
mean that host, only the owner can say so, with entry 1 in view. This ticket proposes no
route to the data of an exchange that does not serve this location (`CLAUDE.md`, rule 13).

- **A. No recorded responses.** The spec rests on the official docs alone, and the tests
  compare against the spec. It means: whatever the docs leave unsaid stays `UNVERIFIED` at
  the end. The HTTP status of each error code is in that state today (item 5 under
  "Unverified"), and F-5, F-7 and F-10 may join it.
- **B. Recorded responses from Binance.US, the exchange that serves this location, as
  evidence of shape only.** Either the twelve depth responses already committed in
  `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl`, which need no new request and show
  only the success shape; or a few new recordings made with the owner's go-ahead: a success,
  a missing symbol, an unknown symbol, limits out of range. It means: Binance.US is a
  separate service with its own docs, and `docs/COMPATIBILITY.md` notes the two are not
  identical (maximum `limit` 5000 there, 7500 on the main exchange). Its responses can
  support a choice and cannot verify a fact about the API the mock targets, so anything
  taken from them is labeled as such. The architect is barred from sending requests to an
  exchange, so the orchestrator would record them. `docs/DECISIONS.md` entry 26 notes that
  the terms for redistributing recorded market data should be checked before the repository
  is public.

**Shown to the owner:**

> **Real responses (Q-7).** `https://api.binance.com/api/v3/ping` answered HTTP 451 from this
> machine today, so it is blocked. Binance.US answered 200. I recommend no new recordings:
> use the twelve depth snapshots already in the Binance.US fixture as evidence of the
> success shape only, and leave anything the docs don't settle marked UNVERIFIED. If you
> meant the market-data-only host covered by `docs/DECISIONS.md` entry 1, say so; I have not
> contacted it today.

**Decision (owner, 2026-12-27): no new recordings. Of option B, its first form only.**

- The owner has been told that the endpoint is blocked, as the goal asked.
- No response is recorded for this ticket, from any exchange.
- The twelve depth snapshots already committed in
  `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl` may be used as evidence of the shape
  of a success response, and of nothing else. They come from Binance.US, a separate
  service, and are named as such wherever they are used.
- Whatever the official docs do not settle stays `UNVERIFIED`.
- The owner did not say that the goal meant the market-data-only host of
  `docs/DECISIONS.md` entry 1. That host is not used.
- AC-46 is the criterion, beside AC-35.

### Q-8. Readings taken while writing this ticket

Small enough to proceed on, and each is the owner's to overturn at approval.

1. "For one symbol" is read as one symbol per request. The server may hold several, and
   AC-23 checks that the parameter selects among them. If the owner meant a server with
   exactly one symbol, AC-23 is withdrawn.
2. A best bid equal to the best ask counts as crossed (AC-9). This is the default the feed
   already uses (`docs/DESIGN.md`, "Decisions made in Phase V").
3. AC-16, AC-17, AC-19, AC-21 and AC-22 go past the words "out-of-range", "missing" and
   "unknown": a limit that is not a number, an empty limit, an empty symbol, a lower-case
   symbol, a symbol with other characters. They are included because the server has to
   answer them somehow and a bot can send them. Any of them can be withdrawn.
4. No book changes while the server runs, because nothing in scope can change one.
5. AC-32 and AC-33 are included because `CLAUDE.md` requires a client-library test for every
   new REST endpoint.

**Shown to the owner:**

> **Readings the ticket took (Q-8).** For example, one symbol per request, and a bid equal to
> the ask counts as crossed. I'd keep all five.

**Decision (owner, 2026-12-27): all five readings are kept.** The recommendation named
readings 1 and 2 as examples and proposed keeping all five. No criterion is withdrawn:
AC-9, AC-16, AC-17, AC-19, AC-21, AC-22, AC-23, AC-32 and AC-33 stand as written.

## 8. Facts to verify

For the architect, against the current official Binance Spot API docs, each with its page,
section and date. The docs baseline in `docs/COMPATIBILITY.md` is commit `bbc11e7`
(2026-12-11), checked on 2026-12-13; check for changes since. Nothing below was taken from
memory: where a value is given, it is quoted from this repository with its recorded status.

By the decision on Q-7, no response is recorded for this ticket. The twelve Binance.US depth
snapshots already in `tests/fixtures` may be cited as evidence of the shape of a success
response (F-1), named as Binance.US and not as a check of the Spot docs. They settle no
fact below. A fact the docs do not settle is marked `UNVERIFIED`, with what fauxchange does.

| # | Fact | What the repository records today |
|---|---|---|
| F-1 | The members of the 200 response of `GET /api/v3/depth`, their JSON types, and whether any others can appear | `lastUpdateId`, `bids`, `asks`, from docs.binance.us for the feed (`docs/COMPATIBILITY.md`, "Endpoints the feed reads"). Not recorded for the mock's own baseline. |
| F-2 | The form of one level, and how many digits follow the decimal point in prices and quantities | `["price", "quantity"]` as decimal strings, same source as F-1. `src/common/fixed_point.hpp` prints eight decimals and says the API does; the first depth diff in the committed Binance.US recording shows eight. Neither is a check against the Spot docs. |
| F-3 | The order of `bids` and of `asks` as the docs state it | Not recorded for the mock. The owner's goal states it. |
| F-4 | `limit`: the default, the maximum, the minimum, and whether every whole number in between is accepted or only certain values. The maximum now also fixes how deep the deepest seeded book has to be (Q-4, AC-43): confirm it before that depth is set | Default 100, maximum 7500, raised on 2026-11-24 (`docs/PLAN.md`, Phase 2 findings; `docs/COMPATIBILITY.md`, REST endpoints). Minimum and accepted set: not recorded. |
| F-5 | What the API answers for a `limit` above the maximum, for 0, for a negative number, for text, for a decimal, for an empty value, and for a number too large for 64 bits: adjusted and served, or an error with which status, code and message. For a limit above the maximum, the answer is now observed on a book deeper than the maximum (AC-44) | Not recorded. |
| F-6 | The status, `code` and exact `msg` for a request with no `symbol`, and for `symbol=` empty. If the message contains the parameter's name, the filled-in text | `-1102 MANDATORY_PARAM_EMPTY_OR_MALFORMED`, "A mandatory parameter was not sent, was empty/null, or malformed.", copied from `errors.md` (`docs/COMPATIBILITY.md`, "Error codes"). Which request returns it is not recorded. |
| F-7 | The status, `code` and exact `msg` for a symbol the exchange does not list, for a listed symbol in lower case, and for a symbol with characters other than letters and digits. Also bears on AC-42 | `-1121 BAD_SYMBOL`, "Invalid symbol." and `-1100 ILLEGAL_CHARS`, "Illegal characters found in a parameter.", same source. Which applies to which case is not recorded. |
| F-8 | The HTTP status that goes with each error code used | `UNVERIFIED` (`docs/COMPATIBILITY.md`, "Error codes" and item 5 under "Unverified"). The docs give only the general rule: 4XX for malformed requests. |
| F-9 | The members of an error body, whether any besides `code` and `msg` can appear, and the `Content-Type` of an error response | Body `{"code": <negative int>, "msg": "..."}` (`docs/PLAN.md`, Phase 2). `Content-Type: application/json;charset=UTF-8` was observed on ping and time responses only (`docs/COMPATIBILITY.md`, "Verified behavior"). |
| F-10 | Which error is returned when a request is wrong in more than one way | Not recorded. |
| F-11 | Every parameter the docs list for this endpoint besides `symbol` and `limit`, and what the API does with a parameter it does not know | `symbol` and `limit` only, from docs.binance.us for the feed. Not recorded for the mock. |
| F-12 | What the docs say `lastUpdateId` is: its type, its range, and its relation to the depth diff stream. The constant of Q-5 has to be a value the documented type and range allow | It "has to line up with the `U`/`u` ids of the diff events" (`docs/COMPATIBILITY.md`, "WebSocket market streams"). Open decision 7 in `docs/DESIGN.md`, which stays open (Q-5). |
| F-13 | What the API answers for a listed symbol whose book is empty on one or both sides | `-1112 NO_DEPTH`, "No orders on book for symbol.", status "undecided"; the docs "do not say which requests return it" (item 4 under "Unverified"). Relied on by AC-42 since the decision on Q-3: a server without a seed can name symbols and holds no book for them, and the spec says whether such a symbol is answered as one the exchange does not list (F-7) or as a listed symbol with an empty book (this fact). A seeded book that is empty on a side stays out of scope unless the spec lets a seed produce one. |
