# Compatibility

fauxchange is an independent project. It is not affiliated with, endorsed by, or connected
to Binance, Binance.US, or any other exchange.

This page covers two different relationships with the Binance Spot API:

- **As a client.** The viewer's feed reads public market data from a real exchange. What it
  uses is listed under [Endpoints the feed reads](#endpoints-the-feed-reads).
- **As a server.** The mock exchange implements a subset of the API so that client libraries
  written for it can talk to fauxchange. That is the rest of the page.

**Docs baseline.** Every fact about the mock exchange's API was checked against the official
[binance-spot-api-docs](https://github.com/binance/binance-spot-api-docs) repository at
commit `bbc11e7` (2026-12-11), on 2026-12-13. The facts `GET /api/v3/depth` rests on were
checked again on 2026-12-27, at commit `0bdd70b` (2026-12-23); nothing that endpoint uses had
changed in between. The feed's facts have their own baseline, given in that section. When an
API changes, re-check and update the date.

**Status values**

| Status | Meaning |
|---|---|
| working | Implemented and covered by a test with a real client library |
| waiting | Implemented, but it needs owner-written code that does not exist yet, so the behavior cannot be observed |
| planned | On the roadmap, not implemented |

Anything not listed is out of scope: margin, futures, `/sapi`, order lists (OCO/OTO), SBE,
FIX.

## Endpoints the feed reads

The feed (`src/feed`, used by `viewer` and `tools/capture`) is a client of a real exchange.
It reads public market data and nothing else: it has no API key, signs nothing, places no
orders, and sends no messages on the WebSocket beyond the pong frames the protocol requires
(and a ping of its own when a connection has been silent for half a minute).

**Which exchange.** Both base URLs are configuration (`exchange.rest_base_url` and
`exchange.ws_base_url` in `config/viewer.example.jsonc`). No host name is compiled in. The
example config points at Binance.US because that is the exchange reachable from where this
project is developed:

| Host | Checked on 2026-12-13 from a US address | Result |
|---|---|---|
| `https://api.binance.com` | `GET /api/v3/ping`, `GET /api/v3/depth` | HTTP 451 |
| `wss://stream.binance.com` (ports 9443 and 443) | WebSocket handshake | HTTP 451 |
| `https://api.binance.us` | `GET /api/v3/ping`, `GET /api/v3/depth` | HTTP 200 |
| `wss://stream.binance.us:9443` | handshake, depth diffs, trades | connects and delivers |

If an exchange does not serve your location, configure one that does. This project does
not document ways around a regional block.

**Docs baseline for the feed.** <https://docs.binance.us>, retrieved 2026-12-13, whose
latest change-log entry is dated 2026-12-08. Each row was also exercised against the live
service that day.

| What the feed uses | As documented | Where in the code |
|---|---|---|
| Depth snapshot | `GET /api/v3/depth`, parameters `symbol` and `limit` (default 100, maximum 5000). Response fields `lastUpdateId`, `bids`, `asks`; each level is `["price", "quantity"]` as decimal strings. | `depth_snapshot_target`, `parse_depth_snapshot` |
| Combined stream | `/stream?streams=<streamName1>/<streamName2>`; events arrive wrapped as `{"stream": "<streamName>", "data": <rawPayload>}`. Symbols in stream names are lower case. | `combined_stream_target`, `parse_stream_message` |
| Depth diff stream | `<symbol>@depth@100ms` or `<symbol>@depth` (1000 ms). Fields `e` (`depthUpdate`), `E` event time, `s` symbol, `U` first update ID, `u` final update ID, `b` bids, `a` asks. | `depth_stream_name`, `parse.cpp` |
| Trade stream | `<symbol>@trade`. Fields `e` (`trade`), `E` event time, `s` symbol, `t` trade ID, `p` price, `q` quantity, `T` trade time, `m` whether the buyer is the maker, `M` to be ignored. | `trade_stream_name`, `parse.cpp` |
| Keeping a local book | The seven-step "Managing a Local Order Book" procedure and its update rule. Quoted in full in `src/feed/book_sync/book_sync.hpp`. | `BookSync` |
| Error body | `{"code": <int>, "msg": "<text>"}` | `parse_depth_snapshot` |

The feed asks for one combined stream per symbol, carrying the depth diff stream and the
trade stream, and never sends a subscribe message: the streams are named in the URL.

**Limits the feed is written around**

| Documented limit | What the feed does |
|---|---|
| Request weight of `GET /api/v3/depth` by `limit`: 1 to 100 costs 5, 101 to 500 costs 25, 501 to 1000 costs 50, 1001 to 5000 costs 250 | One `limit=5000` snapshot per sync (250). One `limit=1000` snapshot per reconcile interval: 50 every 10 seconds by default, 300 a minute. |
| `REQUEST_WEIGHT` limit of 6000 per minute | The defaults use about a twentieth of it. `reconcile.interval_seconds` below 5 is refused, which keeps the checks of a healthy book at 3000 a minute or less at any `snapshot_limit`. The combination is not checked further: with checks every 5 seconds, a fault that returns two or three times after every check that passed can exceed the limit for as long as it lasts, at the default `snapshot_limit` of 1000 as well (about 6100 in the worst simulated minute) and by more above it (DECISIONS.md, entry 85). |
| HTTP 429 when a rate limit is broken, 418 when the address is banned; both carry `Retry-After` in seconds | No REST request is sent until `Retry-After` has passed, or for 60 seconds when the header is missing. The pause is kept when the viewer switches symbol. |
| The server pings every 20 seconds and disconnects a client that sends no pong within a minute | Pongs are sent automatically. Pings are not taken as a sign of life: the stall check looks only at depth diffs and trades. |
| A connection lasts at most 24 hours | The disconnect is handled like any other: reconnect with backoff, then a full resync. |
| 5 incoming messages per second per connection; 1024 streams per connection | The feed sends only pongs and uses two streams. |
| Snapshots hold at most 5000 levels a side, "so you won't know the quantities for levels outside the initial snapshot unless they change" | Reconciliation compares only prices the reference snapshot covers. |

**Other Binance-compatible hosts.** `api.binance.com` documents the same paths and stream
names, but nothing here has been run against it, because it could not be reached. The two
services are documented separately and are not identical: for example, the maximum depth
`limit` is 5000 on Binance.US and 7500 on the main exchange. Check before relying on it.

**Recorded data.** `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl` holds two minutes of
public market data recorded from Binance.US for use as a test fixture.

## Client libraries tested

| Library | Version | Tested with | How to point it at fauxchange |
|---|---|---|---|
| ccxt (Python) | 4.5.97 | `tests/compat/test_ccxt.py` | Replace the host in every entry of `exchange.urls["api"]` |
| python-binance | 1.0.38 | `tests/compat/test_python_binance.py` | `Client(key, secret, ping=False)`, then set `client.API_URL` |

python-binance pings the real exchange in its constructor unless `ping=False` is passed.
That happens before the base URL can be changed, so it is part of the setup, not an
incompatibility.

ccxt's unified `fetch_order_book` is not supported yet. In the pinned version (4.5.97) it
first loads the markets, and loading them requests `GET /api/v3/exchangeInfo`, an endpoint
fauxchange does not have. This is a fact about that version, taken from reading the
library's source; no call was run to find it. The ccxt test of `GET /api/v3/depth` goes
through ccxt's endpoint method, `public_get_depth`, as the ping and time tests go through
`public_get_ping` and `public_get_time`. That test and the python-binance one
(`get_order_book`) need a seeded book. The server can build one since 2026-12-28, when the
two engine methods the endpoint goes through were written (see the table below). Both tests
(`tests/compat/test_depth_ccxt.py`, `tests/compat/test_depth_python_binance.py`) pass
against such a server, with the library versions of the table above. On 2026-12-28 they
passed on the development machine (macOS) and in CI run 52357856163. That run has four jobs:
Ubuntu 26.04 with GCC 15.2.0 and macOS with AppleClang 21, each as a Release and as a
sanitizer build. Each job reported `655 passed` for `tests/conformance` and `tests/compat`
together. CI runs both directories on every pull request and on every push to `main`
(`.github/workflows/ci.yml`, step "Black-box tests"). That shows the two calls work against
fauxchange. It compares nothing with the real exchange: what is marked `UNVERIFIED` for this
endpoint stays `UNVERIFIED`.

## REST endpoints

| Endpoint | Security | Phase | Status | Notes |
|---|---|---|---|---|
| `GET /api/v3/ping` | none | 0 | working | Returns `{}` |
| `GET /api/v3/time` | none | 0 | working | Returns `{"serverTime": <ms>}` |
| `GET /api/v3/exchangeInfo` | none | 2 | planned | |
| `GET /api/v3/depth` | none | 2 | working | Default limit 100, maximum 7500; a larger value is answered as 7500. Parameters `symbol` and `limit`; `symbolStatus` is ignored. Serves the books of the config key `seeded_books` only. Without that key it answers `-1112` for a configured symbol. With it, the server starts with its books filled: the code the endpoint waited for, `OrderBook::add()` for limit orders that rest without trading and `OrderBook::depth()`, exists since 2026-12-28, written by a coding agent at the owner's request. The ccxt and python-binance tests of the endpoint pass against a seeded server: on 2026-12-28 on the development machine (macOS) and in CI on Ubuntu 26.04 and on macOS (run 52357856163), and CI runs them on every pull request and on every push to `main`. What the endpoint does where the official docs settle nothing is still `UNVERIFIED`: items 14 to 31 under [Unverified](#unverified). Taken ahead of its phase (ticket 0001-depth). |
| `GET /api/v3/trades` | none | 2 | planned | |
| `GET /api/v3/ticker/bookTicker` | none | 2 | planned | |
| `POST /api/v3/order` | TRADE | 2 | planned | LIMIT and MARKET; GTC, IOC, FOK |
| `DELETE /api/v3/order` | TRADE | 2 | planned | |
| `GET /api/v3/order` | USER_DATA | 2 | planned | |
| `GET /api/v3/openOrders` | USER_DATA | 2 | planned | |
| `GET /api/v3/account` | USER_DATA | 2 | planned | |

Request signing (planned, Phase 2): `X-MBX-APIKEY` header, HMAC-SHA256 `signature`,
`timestamp`, optional `recvWindow`. RSA and Ed25519 keys are not planned.

## WebSocket market streams

| Stream | Phase | Status | Notes |
|---|---|---|---|
| `<symbol>@depth` | 3 | planned | Diff depth with `U` (first) and `u` (final) update ids |
| `<symbol>@trade` | 3 | planned | |
| `<symbol>@bookTicker` | 3 | planned | |
| Raw stream endpoint `/ws/<streamName>` | 3 | planned | |
| Combined stream endpoint `/stream?streams=<a>/<b>` | 3 | planned | Events wrapped as `{"stream": ..., "data": ...}` |
| Ping/pong and connection lifetime | 3 | planned | Server ping every 20 s; disconnect after 60 s without a pong; 24 h lifetime |

The depth stream must support the documented "How to manage a local order book correctly"
procedure: the `lastUpdateId` of `GET /api/v3/depth` has to line up with the `U`/`u` ids of
the diff events.

## User data stream

| Mechanism | Phase | Status | Notes |
|---|---|---|---|
| WebSocket API `userDataStream.subscribe.signature` | 3 | planned | Likely target; see below |
| WebSocket API `userDataStream.subscribe` | 3 | undecided | Needs `session.logon`, which requires Ed25519 keys |
| listenKey (`POST/PUT/DELETE /api/v3/userDataStream`) | — | will not implement | Removed from the real API on 2026-02-20 |

Binance retired the listenKey mechanism for Spot. User data now arrives only on a WebSocket
API connection (`/ws-api/v3`), with each event wrapped as
`{"subscriptionId": <n>, "event": {...}}`.

Of the two subscribe methods, `userDataStream.subscribe.signature` works with HMAC keys and
without a logged-in session, which fits fauxchange's config-file accounts. Both tested
client libraries reference that method in their source. Whether they use it by default for
Spot has not been traced; confirm at the start of Phase 3 by running each library's
user-stream code against the implementation, and record the decision here.

Events planned: `executionReport`, `outboundAccountPosition`, `balanceUpdate`.

## Error codes

Planned for Phase 2, except the six codes that `GET /api/v3/depth` returns (-1101, -1102,
-1105, -1112, -1121 and -1130), which are implemented. Codes, names and messages below are
copied from Binance's `errors.md`. The HTTP status for each code is not: the docs only give
general rules (4XX for malformed requests, 429 for rate limits, 418 for bans, 5XX for
internal errors), so the per-code status is `UNVERIFIED` until the comparison against the
Spot Testnet has run.

For the six implemented codes the Message column is the text as fauxchange sends it. Where
`errors.md` gives a code a second message with a placeholder for the parameter's name
(-1102, -1105, -1130), that one is sent, with the name filled in. Which request the real API
answers with which code is not documented for this endpoint; see items 19 to 24, 28 and 30
under [Unverified](#unverified).

| Code | Name | Message | HTTP status | Status |
|---|---|---|---|---|
| -1000 | UNKNOWN | An unknown error occurred while processing the request. | UNVERIFIED | planned |
| -1003 | TOO_MANY_REQUESTS | Too many requests queued. | 429 | planned (Phase 5) |
| -1021 | INVALID_TIMESTAMP | Timestamp for this request is outside of the recvWindow. | UNVERIFIED | planned |
| -1022 | INVALID_SIGNATURE | Signature for this request is not valid. | UNVERIFIED | planned |
| -1100 | ILLEGAL_CHARS | Illegal characters found in a parameter. | UNVERIFIED | planned |
| -1101 | TOO_MANY_PARAMETERS | Duplicate values for a parameter detected. | 400, UNVERIFIED | returned by `GET /api/v3/depth` |
| -1102 | MANDATORY_PARAM_EMPTY_OR_MALFORMED | Mandatory parameter 'symbol' was not sent, was empty/null, or malformed. | 400, UNVERIFIED | returned by `GET /api/v3/depth` |
| -1105 | PARAM_EMPTY | Parameter 'limit' was empty. | 400, UNVERIFIED | returned by `GET /api/v3/depth` |
| -1111 | BAD_PRECISION | Parameter '%s' has too much precision. | UNVERIFIED | planned |
| -1112 | NO_DEPTH | No orders on book for symbol. | 400, UNVERIFIED | returned by `GET /api/v3/depth` for a configured symbol without a book; undecided for a MARKET order (item 4 under "Unverified") |
| -1121 | BAD_SYMBOL | Invalid symbol. | 400, UNVERIFIED | returned by `GET /api/v3/depth` |
| -1130 | INVALID_PARAMETER | Data sent for parameter 'limit' is not valid. | 400, UNVERIFIED | returned by `GET /api/v3/depth` |
| -2010 | NEW_ORDER_REJECTED | NEW_ORDER_REJECTED | UNVERIFIED | planned |
| -2011 | CANCEL_REJECTED | CANCEL_REJECTED | UNVERIFIED | planned |
| -2013 | NO_SUCH_ORDER | Order does not exist. | UNVERIFIED | planned |
| -2014 | BAD_API_KEY_FMT | API-key format invalid. | UNVERIFIED | planned |
| -2015 | REJECTED_MBX_KEY | Invalid API-key, IP, or permissions for action. | UNVERIFIED | planned |

## Verified behavior

| Fact | Source |
|---|---|
| `GET /api/v3/ping` returns `{}`; weight 1 | `rest-api.md`, "Test connectivity"; live response from `data-api.binance.vision` |
| `GET /api/v3/time` returns `{"serverTime": <integer ms>}`; weight 1 | `rest-api.md`, "Check server time"; live response |
| JSON responses use `Content-Type: application/json;charset=UTF-8` | live response |
| Timestamps are milliseconds by default, microseconds on request | `rest-api.md`, "General API Information" |
| A MARKET order that runs out of liquidity is partially filled and the rest expires | `faqs/market_orders_faq.md` |
| IOC and FOK orders that cannot fill reach status `EXPIRED` | `enums.md`, "Order status" |
| All eleven REST paths and three stream names on this page exist as written | `rest-api.md`, `web-socket-streams.md` |
| The Spot Testnet is reset about once a month and offers only `/api` endpoints | `testnet/general-info.md` |
| Public data downloads have no spot depth diffs | `binance-public-data` README |
| The response of `GET /api/v3/depth` has the members `lastUpdateId` (a number), `bids` and `asks` (arrays) | `rest-api.md`, "Order book" |
| A level of `bids` or `asks` is a two-element array of strings, the price and then the quantity | `rest-api.md`, "Order book" |
| `limit` of `GET /api/v3/depth`: "Default: 100; Maximum: 7500."; every whole number up to the maximum is accepted | `rest-api.md`, "Order book"; `CHANGELOG.md`, entry of 2022-02-24 |
| "If limit > 7500, only 7500 entries will be returned." | `rest-api.md`, "Order book" |
| The parameters of `GET /api/v3/depth` are `symbol` (mandatory), `limit` and `symbolStatus` | `rest-api.md`, "Order book" |
| "HTTP `4XX` return codes are used for malformed requests" | `rest-api.md`, "HTTP Return Codes" |
| An error payload has the two members `code` and `msg` | `rest-api.md`, "Error Codes"; `errors.md`, opening sentence |
| A local book starts from the depth snapshot: "Set your local order book to the snapshot. Its update ID is `lastUpdateId`.", and buffered events whose `u` is <= that `lastUpdateId` are discarded. fauxchange has no diff stream yet (Phase 3) | `web-socket-streams.md`, "How to manage a local order book correctly" |

The last eight rows were read on 2026-12-27 at docs commit `0bdd70b`. No request was sent
to any exchange for them.

## Unverified

Items that could not be confirmed from the docs or from a live response. Where an item
affects a particular piece of code or a test, that place is marked `UNVERIFIED` and named in
brackets. Items 5, 6 and 11 to 13 are about the service as a whole and have no single
place to mark; for the one endpoint that returns error codes today, item 5 is marked where
item 24 says.

1. **Unknown paths.** fauxchange returns `404` with a small HTML body. That is what
   `data-api.binance.vision` does. The main host, `api.binance.com`, could not be reached
   from the development machine (HTTP 451), so its behavior is assumed to match.
   (`src/api/rest/router.cpp`)
2. **Wrong HTTP method on a known path.** fauxchange returns `405` with an `Allow` header.
   The real behavior is unknown. The market-data host answered `403` with an HTML body to
   `POST /api/v3/ping`, which may be specific to that host. (`src/api/rest/router.cpp`)
3. **Lenient decimal formats.** Whether the real API accepts `.5`, `5.` or `+1` as a price or
   quantity. fauxchange rejects all three. (`src/common/fixed_point.hpp`)
4. **MARKET order on an empty book.** The docs define `-1112 NO_DEPTH` ("No orders on book
   for symbol.") but do not say which requests return it. The engine treats the case like
   any other market order that runs out of liquidity: accepted, then canceled in full. The
   REST layer may need to turn that into `-1112`. (`tests/unit/engine/test_market_orders.cpp`)
   What `GET /api/v3/depth` answers for a symbol without a book is item 30.
5. **HTTP status per error code.** See the error table above. For the six codes
   `GET /api/v3/depth` returns, see item 24.
6. **Rate-limit headers.** Live ping and time responses carried `x-mbx-used-weight` and
   `x-mbx-used-weight-1m` (and an `x-mbx-uuid` request id). fauxchange sends none of them
   yet, and the exact set of headers on other endpoints has not been checked.

From the feed (Phase V):

7. **The `serverShutdown` event.** The Binance.US docs say it is "delivered as JSON in a
   WebSocket text frame" before the server shuts down, and show no payload. The feed does
   not act on it: it is counted as an unhandled message, and the reconnect happens when the
   connection actually closes. (`src/feed/parse.cpp`)
8. **Whether a snapshot's `lastUpdateId` always falls on the last update ID of a diff
   event.** The docs do not say. In the one recorded session it did, twelve times out of
   twelve, and in a 50-second capture on 2026-12-29 ten times out of ten. Reconciliation
   depends on it: a reference that falls inside a diff cannot be compared and is counted as
   misaligned. See [DESIGN.md](DESIGN.md#open-questions-for-the-feed).
   (`src/feed/verifier/reconcile.hpp`)
9. **Whether the exchange ever stops reporting a level without sending its removal.** This
   is the "ghost level" the verifier prunes. Neither documented nor observed: the recorded
   session contains none. (`src/feed/verifier/reconcile.hpp`)
10. **Two boundary cases the documented procedure words inconsistently:** a diff whose `u`
    equals the book's update ID, and a snapshot whose `lastUpdateId` is exactly one less
    than the first buffered `U`. `BookSync` ignores the first as stale and refuses the
    second as too old; the reasons are in DESIGN.md, questions 2 and 3. A third point: the
    site's procedure accepts a diff that overlaps the book's update ID, while the copy of
    the docs on the exchange's GitHub (last updated in 2024) requires each diff's `U` to
    equal the previous `u` + 1. The tests follow the site.
    (`src/feed/book_sync/book_sync.hpp`)
11. **Port 443 for the stream host.** `wss://stream.binance.us:443` accepted a connection
    during the reachability check. Only port 9443 is documented, and it is the default.
12. **Everything about rate limiting in practice.** The 429 and 418 handling follows the
    docs and is tested against a local server. No real 429, 418 or `Retry-After` has been
    seen, and neither has a 24-hour disconnect or a `serverShutdown`.
13. **`api.binance.com` and other compatible hosts.** Unreachable from the development
    machine, so the feed has never run against them.

From `GET /api/v3/depth` (ticket 0001-depth). Each item is something the official docs, as
read on 2026-12-27, do not settle, with what fauxchange does. The choices were made in
`tickets/0001-depth/design.md`, section 10, whose numbers U-1 to U-18 are given here and in
the code comments. No response was recorded to settle any of them.

14. **Whether the 200 body can have other members (U-1).** The docs' example shows
    `lastUpdateId`, `bids` and `asks`. fauxchange sends exactly these three.
    (`depth_body` in `src/api/rest/depth.hpp`)
15. **Digits after the decimal point (U-2).** The examples of this endpoint show eight in
    every price and quantity; no rule is stated. fauxchange always writes exactly eight.
    (`depth_body` in `src/api/rest/depth.hpp`)
16. **The order of `bids` and `asks` (U-3).** Shown in an example of the WebSocket API's
    `depth` request and stated nowhere. fauxchange writes bids from the highest price down
    and asks from the lowest up: the order `OrderBook::depth()` returns.
    (`Router::depth` in `src/api/rest/router.cpp`)
17. **The smallest `limit` (U-4).** The weight table begins at 1; no sentence states a
    minimum. fauxchange accepts 1. (`parse_limit` in `src/api/rest/depth.hpp`)
18. **A `limit` too large for an integer type (U-5).** The docs say a limit above 7500
    returns 7500 entries and name no upper end; they also define `-1018 PARAM_OVERFLOW`
    without saying which request returns it. fauxchange answers every all-digit value above
    7500, however long, as 7500. (`parse_limit` in `src/api/rest/depth.hpp`)
19. **A `limit` of 0, a negative number, text, or a decimal (U-6).** fauxchange answers
    `-1130` with "Data sent for parameter 'limit' is not valid."
    (`kLimitInvalid` in `src/api/rest/router.cpp`)
20. **An empty `limit` (U-7).** fauxchange answers `-1105` with "Parameter 'limit' was
    empty." and does not treat it as not sent. (`kLimitEmpty` in `src/api/rest/router.cpp`)
21. **`symbol` not sent, or sent empty (U-8).** The docs show `-1102` with the filled-in
    message for two other `GET` requests, in the changelog, and say nothing of this
    endpoint; for an empty value `-1105` exists as well. fauxchange answers `-1102` with
    "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed." for both.
    (`kSymbolMissing` in `src/api/rest/router.cpp`)
22. **A symbol the exchange does not list (U-9).** `-1121` "Invalid symbol." is the docs'
    sample error and is documented for `exchangeInfo`, not for this endpoint. fauxchange
    answers `-1121`. (`kSymbolUnknown` in `src/api/rest/router.cpp`)
23. **A listed symbol in lower case, and a symbol with characters other than letters and
    digits (U-10).** `-1100 ILLEGAL_CHARS` exists, and no page gives the legal characters of
    `symbol`. fauxchange answers `-1121` for both, never `-1100`, and never accepts a
    lower-case spelling as the symbol. (`kSymbolUnknown` in `src/api/rest/router.cpp`)
24. **The HTTP status of each error code (U-11).** This is item 5 for this endpoint. The
    docs say 4XX. fauxchange sends 400 for -1101, -1102, -1105, -1112, -1121 and -1130.
    (`api_error` in `src/api/rest/router.cpp`)
25. **The `Content-Type` of this endpoint's responses, and the members of its error body
    (U-12).** The docs name no `Content-Type`. `application/json;charset=UTF-8` was observed
    on live ping and time responses only (see "Verified behavior"); it is used here for the
    200 response and for errors without having been checked on this endpoint. The error body
    has exactly `code` and `msg`, as the docs' sample shows. Both bodies are compact JSON.
    (`api_error` and `Router::depth` in `src/api/rest/router.cpp`; `error_body` in
    `src/api/rest/depth.hpp`)
26. **Which error a request that is wrong in more than one way gets (U-13).** The docs say
    nothing. fauxchange checks in this order and returns the first failure only: a repeated
    parameter; the symbol's presence; the form of `limit`; whether the symbol is configured;
    whether it has a book. (`Router::depth` in `src/api/rest/router.cpp`)
27. **Unknown parameters, the case of parameter names, and how the query string is decoded
    (U-14).** `-1101`, `-1103` and `-1104` exist; the docs do not say which request returns
    them. fauxchange ignores every name other than `symbol` and `limit`, compares names
    byte for byte, splits the query string at `&` and at the first `=` and then
    percent-decodes names and values. `symbolStatus` is ignored like an unknown name.
    (`parse_query` in `src/api/rest/depth.hpp`; `Router::depth` in
    `src/api/rest/router.cpp`)
28. **A parameter sent twice (U-15).** The text "Duplicate values for a parameter
    detected." is in `errors.md` under `-1101`; nothing says which request returns it.
    fauxchange answers `-1101` when `symbol` or `limit` occurs twice, even with equal values.
    (`kDuplicateParameter` in `src/api/rest/router.cpp`)
29. **The type and range of `lastUpdateId` (U-16).** The examples show bare numbers. In
    fauxchange it is a JSON integer from the config, from 1 to 9007199254740991, and for now
    a constant: see [DESIGN.md](DESIGN.md#open-decisions), item 7.
    (`kMaxLastUpdateId` in `src/common/config.hpp`; `depth_body` in
    `src/api/rest/depth.hpp`)
30. **A listed symbol whose book holds nothing (U-17).** `-1112 NO_DEPTH` exists; nothing
    says which request returns it. fauxchange answers `-1112` with "No orders on book for
    symbol." for a configured symbol on a server started without `seeded_books`. That state
    is fauxchange's own: on the real exchange a listed symbol has a book.
    (`kNoBook` in `src/api/rest/router.cpp`)
31. **A `limit` written with leading zeros, such as `007` or `0100` (U-18).** The docs give
    the type of `limit` as INT, with its default and maximum. The sections read for this
    ticket say nothing about the written form of an INT parameter, and no separate search was
    made for this point. fauxchange reads the digits in base ten, so leading zeros do not
    change the value: `007` is 7 and `0100` is 100. The value then falls under the rule for
    that value, so `00` and `000` are zero and get the answer of item 19.
    (`parse_limit` in `src/api/rest/depth.hpp`)

## Conformance testing

`tests/conformance` is the place of the offline, automated black-box tests: tests written
from a ticket and its spec, which talk to a fauxchange server over HTTP on the loopback
interface and to nothing else. Those of ticket 0001-depth, for `GET /api/v3/depth`, are among
them. Run them with `tests/compat/.venv/bin/python -m pytest tests/conformance -v`. The tests
marked `waits_for_engine` need a seeded order book, which the server can build since
2026-12-28, when `OrderBook::add()` (for limit orders that rest without trading) and
`OrderBook::depth()` were written.

The comparison against the Binance Spot Testnet is separate work: sending the same request
to the Testnet and to fauxchange and comparing the response shapes (keys and types, not
values). It is run by hand, and it is not written yet. It gets a subdirectory of its own
when it is written.

The Testnet (`testnet.binance.vision`) returns HTTP 451 from the development machine, so
that comparison could not be run there today. How that check gets done from a location the
Testnet does not serve is the owner's decision; this project does not document ways around
a regional block.

## Deliberate differences

- No TLS. The mock exchange serves plain HTTP on the loopback interface. (The feed is the
  opposite: it speaks only TLS and verifies certificates.)
- The `Server` header says `fauxchange`.
- API keys and secrets are whatever the config file says. No key format is enforced.
- `symbolStatus`, a parameter the official docs list for `GET /api/v3/depth`, is not
  implemented. It is ignored, like a parameter the server does not know.
- A configured symbol can be without an order book: a server started without `seeded_books`
  lists its symbols and holds no book for them, and `GET /api/v3/depth` then answers `-1112`.
  The real exchange has no such state.
