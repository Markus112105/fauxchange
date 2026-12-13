# Compatibility

fauxchange is an independent project. It implements a subset of the Binance Spot API so that
client libraries written for that API can talk to it. It is not affiliated with, endorsed
by, or connected to Binance.

**Docs baseline.** Every fact on this page was checked against the official
[binance-spot-api-docs](https://github.com/binance/binance-spot-api-docs) repository at
commit `bbc11e7` (2026-12-11), on 2026-12-13. When the API changes, re-check and update the
date.

**Status values**

| Status | Meaning |
|---|---|
| working | Implemented and covered by a test with a real client library |
| planned | On the roadmap, not implemented |

Anything not listed is out of scope: margin, futures, `/sapi`, order lists (OCO/OTO), SBE,
FIX.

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

Items that could not be confirmed from the docs or from a live response. Each one is also
marked `UNVERIFIED` in the code or test it affects.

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

## Conformance testing

`tests/conformance` will hold scripts that send the same request to the Binance Spot Testnet
and to fauxchange and compare the response shapes (keys and types, not values). None exist
yet.

The Testnet (`testnet.binance.vision`) returns HTTP 451 from the development machine, so
those scripts could not be run there today. The market-data-only host
`data-api.binance.vision` is reachable and serves the public endpoints.

## Deliberate differences

- No TLS. fauxchange serves plain HTTP on the loopback interface.
- The `Server` header says `fauxchange`.
- API keys and secrets are whatever the config file says. No key format is enforced.
