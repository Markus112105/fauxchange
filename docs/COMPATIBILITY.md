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
commit `bbc11e7` (2026-12-11), on 2026-12-13. The feed's facts have their own baseline, given
in that section. When an API changes, re-check and update the date.

**Status values**

| Status | Meaning |
|---|---|
| working | Implemented and covered by a test with a real client library |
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

Two market-data-only hosts, `data-api.binance.vision` and `data-stream.binance.vision`, also
answered from that address on that day. Nothing in the feed reads them, and they are not the
default: they carry the data of the exchange that declined the location.

**Docs baseline for the feed.** <https://docs.binance.us>, retrieved 2026-12-13, whose
latest change-log entry is dated 2026-12-08. Each row was also exercised against the live
service that day.

| What the feed uses | As documented | Where in the code |
|---|---|---|
| Depth snapshot | `GET /api/v3/depth`, parameters `symbol` and `limit` (default 100, maximum 5000). Response fields `lastUpdateId`, `bids`, `asks`; each level is `["price", "quantity"]` as decimal strings. | `depth_snapshot_target`, `parse_depth_snapshot` |
| Combined stream | `/stream?streams=<streamName1>/<streamName2>`; events arrive wrapped as `{"stream": "<streamName>", "data": <rawPayload>}`. Symbols in stream names are lower case. | `combined_stream_target`, `parse_stream_message` |
| Depth diff stream | `<symbol>@depth@100ms` or `<symbol>@depth` (1000 ms). Fields `e` (`depthUpdate`), `E` event time, `s` symbol, `U` first update ID, `u` final update ID, `b` bids, `a` asks. | `depth_stream_name`, `parse.cpp` |
| Trade stream | `<symbol>@trade`. Fields `e` (`trade`), `E` event time, `s` symbol, `t` trade ID, `p` price, `q` quantity, `T` trade time, `m` whether the buyer is the maker, `M` to be ignored. | `trade_stream_name`, `parse.cpp` |
| Keeping a local book | The seven-step "Managing a Local Order Book" procedure and its update rule. Quoted in full in `src/feed/book_sync/book_sync.hpp`. | `BookSync` (owner-written, not implemented yet) |
| Error body | `{"code": <int>, "msg": "<text>"}` | `parse_depth_snapshot` |

The feed asks for one combined stream per symbol, carrying the depth diff stream and the
trade stream, and never sends a subscribe message: the streams are named in the URL.

**Limits the feed is written around**

| Documented limit | What the feed does |
|---|---|
| Request weight of `GET /api/v3/depth` by `limit`: 1 to 100 costs 5, 101 to 500 costs 25, 501 to 1000 costs 50, 1001 to 5000 costs 250 | One `limit=5000` snapshot per sync (250). One `limit=1000` snapshot per reconcile interval: 50 every 10 seconds by default, 300 a minute. |
| `REQUEST_WEIGHT` limit of 6000 per minute | The defaults use about a twentieth of it. A config with a shorter interval or a larger limit is not checked against it. |
| HTTP 429 when a rate limit is broken, 418 when the address is banned; both carry `Retry-After` in seconds | No REST request is sent until `Retry-After` has passed, or for 60 seconds when the header is missing. |
| The server pings every 20 seconds and disconnects a client that sends no pong within a minute | Pongs are sent automatically. The viewer treats any frame, pings included, as a sign of life when judging a stalled stream. |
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

## REST endpoints

| Endpoint | Security | Phase | Status | Notes |
|---|---|---|---|---|
| `GET /api/v3/ping` | none | 0 | working | Returns `{}` |
| `GET /api/v3/time` | none | 0 | working | Returns `{"serverTime": <ms>}` |
| `GET /api/v3/exchangeInfo` | none | 2 | planned | |
| `GET /api/v3/depth` | none | 2 | planned | Default limit 100, maximum 7500 |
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

Planned for Phase 2. Codes, names and messages below are copied from Binance's `errors.md`.
The HTTP status for each code is not: the docs only give general rules (4XX for malformed
requests, 429 for rate limits, 418 for bans, 5XX for internal errors), so the per-code
status is `UNVERIFIED` until the conformance scripts have run.

| Code | Name | Message | HTTP status | Status |
|---|---|---|---|---|
| -1000 | UNKNOWN | An unknown error occurred while processing the request. | UNVERIFIED | planned |
| -1003 | TOO_MANY_REQUESTS | Too many requests queued. | 429 | planned (Phase 5) |
| -1021 | INVALID_TIMESTAMP | Timestamp for this request is outside of the recvWindow. | UNVERIFIED | planned |
| -1022 | INVALID_SIGNATURE | Signature for this request is not valid. | UNVERIFIED | planned |
| -1100 | ILLEGAL_CHARS | Illegal characters found in a parameter. | UNVERIFIED | planned |
| -1102 | MANDATORY_PARAM_EMPTY_OR_MALFORMED | A mandatory parameter was not sent, was empty/null, or malformed. | UNVERIFIED | planned |
| -1111 | BAD_PRECISION | Parameter '%s' has too much precision. | UNVERIFIED | planned |
| -1112 | NO_DEPTH | No orders on book for symbol. | UNVERIFIED | undecided |
| -1121 | BAD_SYMBOL | Invalid symbol. | UNVERIFIED | planned |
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

## Unverified

Items that could not be confirmed from the docs or from a live response. Where an item
affects a particular piece of code or a test, that place is marked `UNVERIFIED` and named in
brackets. Items 11 to 13 are about the service as a whole and have no single place to mark.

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
5. **HTTP status per error code.** See the error table above.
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
   twelve. Reconciliation depends on the answer; see
   [DESIGN.md](DESIGN.md#open-questions-for-the-feed). (`src/feed/verifier/reconcile.hpp`)
9. **Whether the exchange ever stops reporting a level without sending its removal.** This
   is the "ghost level" the verifier prunes. Neither documented nor observed: the recorded
   session contains none. (`src/feed/verifier/reconcile.hpp`)
10. **Two boundary cases the documented procedure words inconsistently:** a diff whose `u`
    equals the book's update ID, and a snapshot whose `lastUpdateId` is exactly one less
    than the first buffered `U`. Both are open questions in DESIGN.md. A third point: the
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

## Conformance testing

`tests/conformance` will hold scripts that send the same request to the Binance Spot Testnet
and to fauxchange and compare the response shapes (keys and types, not values). None exist
yet.

The Testnet (`testnet.binance.vision`) returns HTTP 451 from the development machine, so
those scripts could not be run there today. The market-data-only host
`data-api.binance.vision` is reachable and serves the public endpoints.

## Deliberate differences

- No TLS. The mock exchange serves plain HTTP on the loopback interface. (The feed is the
  opposite: it speaks only TLS and verifies certificates.)
- The `Server` header says `fauxchange`.
- API keys and secrets are whatever the config file says. No key format is enforced.
