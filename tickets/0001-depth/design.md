# Ticket 0001-depth: design

**Status: approved by the owner.** The owner approved this spec on 2026-12-28 at 02:38 UTC
(the evening of 2026-12-27 where the owner is) and with the same words answered the three
questions of section 9. The three answers are recorded there.

**Correction after the approval (2026-12-28).** U-18, how a `limit` written with leading
zeros is read, was added to section 10 as a correction of that list. No behavior changed.

Written 2026-12-27 by `architect`, for `tickets/0001-depth/ticket.md` as approved by the owner
that day (commit `1a0e987`). The companion file is `openapi.yaml` in this directory. Where the
two disagree, or where a written-out value in section 6.5 disagrees with the procedure in
section 6.4, that is a defect of the spec: stop and report it, do not pick one.

**The two constants the ticket asked to have confirmed.** DEFAULT is 100 and MAX is 7500
(F-4 in section 1.3; both pages of the official docs agree).

**The state today.** Every book is filled through `OrderBook::add()` and read through
`OrderBook::depth()`. The owner writes both, and both still throw `NotImplemented`. So today a
server whose config has a seed does not start, and no response that carries a level can be
observed. Sections 6.7 and 7.3 say exactly which tests can pass today and which wait.

**Three questions were put to the owner, and all three are decided** (section 9): how
seeding stands with architecture rule 4, which ccxt call AC-32 means, and which account the
seed orders belong to. The owner chose Reading 1 for each: rule 4 binds once the event log
exists and the seed is applied directly until then; AC-32 means ccxt's endpoint method
`public_get_depth`; every seed order has an account of its own. These are the readings the
spec was written for, so recording the answers changed no behavior and no expected value.

**How the numbers in section 6.5 were made.** The architect role has no tool that runs code.
Every written-out level was computed by hand from the procedure in 6.4, and the procedure was
chosen so that this is possible: small integers, no hidden state, any level computable from
its index alone. The table should be recomputed mechanically from 6.4 before the spec is
approved. A mismatch is an error in the table.

**Where the points the ticket left to the spec are answered**

| Point | Answer in |
|---|---|
| 1. What a server started with a seed does while `add()` still throws | 6.1, 6.7 |
| 2. Where the unit tests that go through the owner's two methods are kept, their labels, and which tests pass today | 7.3 |
| 3. Seeding and architecture rule 4 | 9, OQ-1 (decided by the owner: Reading 1); 7.4 says what follows from it |
| 4. How the seed and the `lastUpdateId` constant reach the server | 6.3 |
| 5. The generating procedure, written-out levels and checkpoints | 6.4, 6.5, 6.6 |
| 6. A depth request to a server that knows a symbol and has no seed (AC-42) | 2 (AC-42), 4.1, U-17 |
| 7. Which agent makes each documentation change | 7.5 |
| 8. Build targets | 7.2 |

---

## 1. Sources

### 1.1 Pages read

All read on 2026-12-27. The GitHub files were read through their raw URLs at the head of
`master`, which that day was commit `0bdd70b` (2026-12-23).

How they were read: through a fetch tool that answers questions about a page and returns
excerpts, not the file itself. Every quotation below was asked for as an exact quotation.
Long files were read in parts of 100,000 characters (`rest-api.md`, 211,710 characters, in
three). Where a row of 1.3 says that a text does not occur in a file, that is the result of
a search made through that tool over every part. It is weaker than a search of a local copy,
and the tool noted that it had shortened the first part of `rest-api.md` for length.

| # | URL | Section | Used for |
|---|---|---|---|
| S-1 | <https://github.com/binance/binance-spot-api-docs/commits/master> | the commit list | What changed since the baseline `bbc11e7` (1.2) |
| S-2 | <https://github.com/binance/binance-spot-api-docs/commit/c9b632b>, `.../commit/1869065`, `.../commit/9f829d1` | the files each commit changed | The same |
| S-3 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/CHANGELOG.md> | entries 2026-12-23, 2026-12-03, 2026-11-30, 2026-11-24, 2026-11-11, 2023-07-11, 2022-06-20, 2022-05-17, 2022-04-12, 2022-02-24 | Changes since the baseline; F-4, F-6 |
| S-4 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/rest-api.md> | "General API Information", "HTTP Return Codes", "Error Codes", "General Information on Endpoints", "Data Sources", "Order book", "Exchange information" (Notes), "Cancel an Existing Order and Send a New Order (TRADE)" (the status table). All three parts were also searched for the error codes and phrases named in F-5, F-7, F-9 and F-13 | F-1 to F-13 |
| S-5 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/errors.md> | the opening sentence; "10xx - General Server or Network issues"; "11xx - Request issues"; the codes from -1200 to -1299 | F-5 to F-9, F-11, F-13 |
| S-6 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/enums.md> | "Symbol status (status)" | F-11 |
| S-7 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/web-socket-streams.md> | "How to manage a local order book correctly", "Diff. Depth Stream", "Partial Book Depth Streams" | F-2, F-4, F-7, F-12 |
| S-8 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/web-socket-api.md> | "Response format" with "Status codes"; "Order book" (the `depth` request) | F-3, F-8, F-12 |
| S-9 | <https://raw.githubusercontent.com/binance/binance-spot-api-docs/master/faqs/spot_glossary.md> | the entries for order book, bids, asks, bidPrice, askPrice, symbol | F-3 |
| S-10 | <https://developers.binance.com/docs/binance-spot-api-docs/rest-api/market-data-endpoints> | "Order book" | F-1, F-2, F-4, F-11; checked against S-4 |
| S-11 | <https://developers.binance.com/docs/binance-spot-api-docs/rest-api/general-api-information> | "HTTP Return Codes", "Error Codes", "General Information on Endpoints" | F-8, F-9; checked against S-4 |
| S-12 | <https://developers.binance.com/docs/binance-spot-api-docs/errors> | the opening sentence and the codes named in 1.3 | Checked against S-5 |

Recorded responses and library source, neither of which is a source for an exchange fact:

| # | What | Used for |
|---|---|---|
| R-1 | `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl`, the twelve records of kind `snapshot` (lines 4, 30, 56, 119, 161, 200, 224, 247, 271, 300, 324, 354). Recorded from **Binance.US, a separate service**, on 2026-12-13 with `tools/capture` (`tests/fixtures/README.md`). | Evidence of the shape of a 200 response only: its keys and JSON types, not its values (AC-46). In all twelve, `data` is an object with exactly the keys `lastUpdateId` (a JSON integer), `bids` and `asks` (arrays of two-element arrays of strings). Nothing here is entered as verified for the API the mock targets. No expected value comes from it. |
| L-1 | ccxt 4.5.97 as installed in `tests/compat/.venv`: `ccxt/binance.py`, `fetch_order_book` and `fetch_markets` | What AC-32 can mean (OQ-2) |
| L-2 | python-binance 1.0.38 as installed there: `binance/client.py`, `get_order_book` and `_handle_response` | AC-33 |

No request was sent to any exchange's API. No other host was used or looked for.

### 1.2 What changed since the docs baseline

`docs/COMPATIBILITY.md` records the baseline as commit `bbc11e7` (2026-12-11), checked on
2026-12-13. The commit list (S-1) shows six commits after it:

| Commit | Date | Files changed (S-2) |
|---|---|---|
| `c9b632b` | 2026-12-22 | `testnet/CHANGELOG.md` (a TLS notice for the Testnet) |
| `c300e54` | 2026-12-22 | merge of pull request 426; not opened |
| `1869065` | 2026-12-22 | `testnet/CHANGELOG.md` (the time of that notice) |
| `2ec5e9c` | 2026-12-22 | merge of pull request 427; not opened |
| `9f829d1` | 2026-12-23 | `CHANGELOG.md`, `CHANGELOG_CN.md`, `sbe/schemas/sbe_schema_lifecycle_prod.json`, `sbe/schemas/sbe_schema_lifecycle_testnet.json`, `testnet/CHANGELOG.md` |
| `0bdd70b` | 2026-12-23 | merge of pull request 428; not opened |

The one new entry in `CHANGELOG.md` is dated 2026-12-23 and is about the retirement of an SBE
schema. `rest-api.md`, `errors.md`, `enums.md`, `filters.md`, `web-socket-api.md` and
`web-socket-streams.md` are in none of the three commits that were opened. The three merge
commits were not opened; each merges the branch of the commit listed just before it.

Nothing that this ticket uses changed between `bbc11e7` and `0bdd70b`.

### 1.3 The facts of the ticket's section 8

"Standing" is one of: **documented** (the docs say it of this endpoint), **by example**
(shown in an example of this endpoint, stated nowhere as a rule), **documented elsewhere**
(said of another request or in general terms, and applied here by analogy), **not
documented**. Everything except "documented" is `UNVERIFIED` and listed in section 10.

| # | What the docs say | Where | Standing |
|---|---|---|---|
| F-1 | The response example of "Order book" has three members and no other: `"lastUpdateId": 1027024`, `"bids"` with the comment "Bid orders. Each entry is [price, quantity].", and `"asks"` with "Ask orders. Each entry is [price, quantity]." `lastUpdateId` is a bare number; `bids` and `asks` are arrays. Nothing says whether another member can appear. R-1 shows the same three keys and types (Binance.US, shape only). | S-4, S-10 | The three members and their types: documented. That the list is closed: not documented (U-1). |
| F-2 | A level is a two-element array of strings, price then quantity: `"4.00000000"`, `"431.00000000"` for the bid and `"4.00000200"`, `"12.00000000"` for the ask. Every price and quantity in the examples of this endpoint, and of the `depth` request in S-8 (for example `"0.01379900"`, `"3.43200000"`), has eight digits after the point. No sentence gives the number of digits as a rule. The example of the partial book depth *stream* in S-7 shows `"0.0024"` and `"10"`. | S-4, S-10, S-8, S-7 | The form of a level: documented. Eight digits: by example (U-2). |
| F-3 | "Order book" says nothing about the order of `bids` or of `asks`. The response example of the `depth` request in S-8 lists five bids from the highest price to the lowest (0.01379900 down to 0.01379500) and five asks from the lowest to the highest (0.01380000 up to 0.01380400). The changelog entry of 2022-02-24 says "if limit=3 then the response will be the top 3 bids and asks". The glossary defines `bidPrice` as "the highest price on the BUY side" and `askPrice` as "the lowest price on the SELL side". | S-4, S-8, S-3, S-9 | By example (U-3). The ticket fixes the order itself in AC-7 and AC-8. |
| F-4 | `limit`: type INT, not mandatory. "Default: 100; Maximum: 7500." "If limit > 7500, only 7500 entries will be returned." The weight table has the rows 1-100, 101-500, 501-1000, 1001-5000 and 5001-7500. The changelog entry of 2022-02-24: "The `limit` value can be outside of the previous values (i.e. 5, 10, 20, 50, 100, 500, 1000,5000) and will return the correct limit. (i.e. if limit=3 then the response will be the top 3 bids and asks)". S-7 speaks of "7500 on each side maximum". The changelog entry of 2026-11-24 says "Order Book depth now supports additional levels." and gives no number. No sentence states a minimum; the lowest value in the weight table is 1. | S-4, S-10, S-3, S-7 | Default 100, maximum 7500, every whole number up to the maximum: documented. Minimum 1: documented elsewhere, through the weight table (U-4). |
| F-5 | Above the maximum: "If limit > 7500, only 7500 entries will be returned." For a `limit` of 0, a negative number, text, a decimal, an empty value, or a number too large for an integer type, the docs say nothing. `errors.md` holds codes that could apply and does not say which request returns which: `-1100 ILLEGAL_CHARS`, `-1105 PARAM_EMPTY`, `-1130 INVALID_PARAMETER`, `-1018 PARAM_OVERFLOW`, and under `-1102` the text "'%s' contains unexpected value. Cannot be greater than %s." The search of `rest-api.md` found none of "-1100", "-1101", "-1102", "-1105", "-1130" and "-1018" in it. | S-4, S-5 | Above the maximum: documented. The rest: not documented (U-5, U-6, U-7). |
| F-6 | `-1102 MANDATORY_PARAM_EMPTY_OR_MALFORMED` has among its messages "A mandatory parameter was not sent, was empty/null, or malformed." and "Mandatory parameter '%s' was not sent, was empty/null, or malformed." The changelog shows the second one filled in, for two other `GET` requests whose `symbol` was not sent (2022-04-12, `GET api/v3/allOrders`; 2022-05-17, `GET /api/v3/myTrades`): `"code": -1102, "msg": "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed."` The entry of 2023-07-11 quotes an older message in prose without the quotation marks ("Mandatory parameter symbols was not sent, was empty/null, or malformed."). Nothing says what this endpoint returns. For an empty value there is also `-1105 PARAM_EMPTY`, "A parameter was empty." and "Parameter '%s' was empty." No entry gives an HTTP status. | S-5, S-3 | Documented elsewhere (U-8). |
| F-7 | `-1121 BAD_SYMBOL`, "Invalid symbol.". It is the sample payload of "Error Codes" in `rest-api.md`, which begins "Any endpoint can return an ERROR". "Exchange information" notes: "If the value provided to `symbol` or `symbols` do not exist, the endpoint will throw an error saying the symbol is invalid." Nothing says it of this endpoint in so many words. On lower case and on other characters: the search of `rest-api.md` found no sentence about the case of a symbol in a REST request and no set of legal characters. It found no occurrence of "-1100", "ILLEGAL_CHARS", "legal range", "uppercase", "upper case" or "lowercase", and seven of "case-sensitive", all about signatures, keys and kline intervals. `-1100 ILLEGAL_CHARS` has the messages "Illegal characters found in a parameter." and "Illegal characters found in parameter '%s'; legal range is '%s'."; no page read gives the legal range of any parameter. S-7 says "All symbols for streams are lowercase", of stream names only. | S-4, S-11, S-5, S-7 | A symbol the exchange does not list: documented elsewhere (U-9). Lower case, other characters: not documented (U-10). |
| F-8 | "HTTP `4XX` return codes are used for malformed requests; the issue is on the sender's side." 403 is for the firewall, 409 for a partly successful cancelReplace, 429 and 418 for rate limits, 5XX for internal errors. No page pairs an error code with an HTTP status. Two things point at 400: the status table of cancelReplace gives 400 where the request fails outright, and the WebSocket API says "Status codes in the `status` field are the same as in HTTP." and "`400` – your request failed, see `error` for the reason." | S-4, S-11, S-8 | 4XX: documented. 400 for each code: not documented (U-11). |
| F-9 | The sample payload has the two members `"code": -1121` and `"msg": "Invalid symbol."`. `errors.md` opens: "Errors consist of two parts: an error code and a message. Codes are universal, but messages can vary." The docs do not name the `Content-Type` of any response; "Responses are in JSON by default." is all they say. The search of `rest-api.md` found no occurrence of "Content-Type", and one of "content type", about the body of a request ("with content type `application/x-www-form-urlencoded`"). | S-4, S-5, S-11 | The two members: documented. `Content-Type`: not documented (U-12). |
| F-10 | Nothing. "Parameters may be sent in any order." is the only sentence near it. | S-4 | Not documented (U-13). |
| F-11 | The parameter table has three rows: `symbol` (STRING, mandatory), `limit` (INT, not mandatory) and `symbolStatus` (ENUM, not mandatory): "Filters for symbols that have this `tradingStatus`." "A status mismatch returns error `-1220 SYMBOL_DOES_NOT_MATCH_STATUS`." For that parameter S-10 lists the values TRADING, HALT, BREAK and CANCEL_ONLY; `enums.md` lists TRADING, END_OF_DAY, HALT, BREAK and CANCEL_ONLY under "Symbol status". On a parameter the API does not know, `rest-api.md` says nothing. `errors.md` has `-1101 TOO_MANY_PARAMETERS` (with "Duplicate values for a parameter detected."), `-1103 UNKNOWN_PARAM` and `-1104 UNREAD_PARAMETERS`, and does not say which request returns them. | S-4, S-10, S-6, S-5 | The three parameters: documented. Unknown and repeated parameters: not documented (U-14, U-15). |
| F-12 | The examples show bare numbers: 1027024 ("Order book"), 2731179239 (the `depth` request of the WebSocket API), 160 (the stream examples). No page gives a type or a range. Its relation to the diff stream is the procedure in S-7: "Get a depth snapshot from ...", "If the `lastUpdateId` from the snapshot is strictly less than the `U` from step 2, go back to step 3.", "In the buffered events, discard any event where `u` is <= `lastUpdateId` of the snapshot.", "Set your local order book to the snapshot. Its update ID is `lastUpdateId`." | S-4, S-8, S-7 | A number: by example. Type and range: not documented (U-16). The relation to the stream is documented and is out of scope here (Q-5). |
| F-13 | `-1112 NO_DEPTH`, "No orders on book for symbol.". The search of `rest-api.md` found neither "-1112" nor "NO_DEPTH" in any of its three parts. Nothing says which request returns it, or what `GET /api/v3/depth` answers for a listed symbol whose book is empty. | S-5, S-4 | Not documented (U-17). |

One more fact, not on the ticket's list: "Order book" gives its data source as "Memory", which
"Data Sources" explains as "the data is from a server's local or external memory". It has no
bearing on this design.

---

## 2. Behavior per criterion

Terms: **A**, **B**, **C**, **N1** and **N0** are the start-up inputs of section 6.2. Under A, B
and C the seeded symbols are `BTCUSDT` (7700 bids, 7600 asks) and `ETHUSDT` (40 bids, 25
asks). `S` and `D` of the ticket are both `BTCUSDT`. "Waits" means: needs a seeded server,
which cannot start until the owner's `add()` and `depth()` exist. "Today" means: observable
now, on the input named. "U-n" points into section 10: the expected value rests on a choice
the docs do not settle, and the black-box test is tagged `unverified`.

**Response shape**

- **AC-1.** A server started with A, B or C answers `GET /api/v3/depth?symbol=BTCUSDT` (and
  `ETHUSDT`) with status 200, the header `Content-Type: application/json;charset=UTF-8`
  exactly, and a body that is one JSON object. Waits.
- **AC-2.** The object has exactly the members `lastUpdateId` (a JSON integer), `bids` (an
  array) and `asks` (an array), in that order in the body. F-1. Waits.
- **AC-3.** `lastUpdateId` is the value of `seeded_books.last_update_id` in the config: 730214
  under A and B, 9007199254740991 under C. It is written with digits only. Because the body
  is compact and `lastUpdateId` comes first (section 3), the raw body under A begins with the
  bytes `{"lastUpdateId":730214,"bids":[`. Waits. U-16 (the range).
- **AC-4.** `bids` and `asks` are arrays whose elements are arrays of exactly two strings,
  the price first. F-2. Waits.
- **AC-5.** Every price and quantity string matches `^(0|[1-9][0-9]*)\.[0-9]{8}$`: an integer
  part without a leading zero unless it is the single digit 0, a point, exactly eight digits.
  Waits. U-2 (eight digits is shown by the docs' examples, not stated).
- **AC-6.** Every price and quantity is greater than zero. For a seeded book this follows
  from the procedure (6.6, P3). The API layer does not filter anything. Waits.

**Order of levels**

- **AC-7, AC-8, AC-9.** The handler writes the levels in the order `OrderBook::depth()`
  returns them and never reorders, drops, merges or adds one. Every seeded book has strictly
  descending bids, strictly ascending asks, and a best bid below its best ask (6.6, P1 and
  P2), so every 200 response has them too. Waits. (U-3 concerns what the docs say; the
  criteria themselves fix the order.)

**The `limit` parameter**

- **AC-10.** Without `limit` the handler calls `depth(100)`. Under A,
  `GET /api/v3/depth?symbol=BTCUSDT` returns bid levels k = 0 to 99 and ask levels k = 0 to 99
  of the seeded book of BTCUSDT (6.4), in that order. Levels 0 to 9 and 99 of each side are
  written out in 6.5.2. Waits.
- **AC-11.** An accepted limit is a string of ASCII digits whose value N is from 1 to 7500
  (F-4; U-4 for the lower bound). The handler calls `depth(N)`. Under A on BTCUSDT the
  response holds levels k = 0 to N-1 of each side. The black-box tests check at least N = 1,
  5, 100, 5000 and 7500. Waits.
- **AC-12.** Under A on ETHUSDT, which holds 40 bids and 25 asks: `limit=100`, no `limit`,
  `limit=5000` and `limit=7500` each return status 200 with all 40 bids and all 25 asks of
  6.5.3 and nothing else; `limit=30` returns the first 30 bids and all 25 asks; `limit=25`
  returns 25 and 25. Waits.
- **AC-13.** A `limit` whose value is above 7500 is answered as `limit=7500`: status 200,
  and the same body, byte for byte, as `limit=7500` on the same server. This holds for
  `limit=7501` (documented, F-5) and for `limit=100000000000000000000000000000`, a 1 followed
  by 29 zeros (U-5). It is not an error response. Waits.
- **AC-14.** `limit=0`: status 400, `{"code":-1130,"msg":"Data sent for parameter 'limit' is not valid."}`.
  U-6, U-11. The criterion, sent with a seeded symbol, waits. The same answer can be seen
  today (6.7).
- **AC-15.** `limit=-1`: the answer of AC-14. U-6, U-11.
- **AC-16.** `limit=abc` and `limit=1.5`: the answer of AC-14. U-6, U-11.
- **AC-17.** `limit=`: status 400, `{"code":-1105,"msg":"Parameter 'limit' was empty."}`.
  U-7, U-11. As AC-14 for today and waiting.

**The `symbol` parameter**

- **AC-18.** `GET /api/v3/depth` and `GET /api/v3/depth?limit=5`: status 400,
  `{"code":-1102,"msg":"Mandatory parameter 'symbol' was not sent, was empty/null, or malformed."}`.
  The two apostrophes are U+0027. U-8, U-11. Today, on any input.
- **AC-19.** `symbol=`: the answer of AC-18. U-8, U-11. Today.
- **AC-20.** `symbol=NOSUCHPAIR`: status 400, `{"code":-1121,"msg":"Invalid symbol."}`.
  U-9, U-11. Today, on any input, since no input configures that symbol.
- **AC-21.** A seeded symbol in lower case, `symbol=btcusdt`: an error, not the response of
  the upper-case spelling. Status 400, code -1121, the body of AC-20. The comparison with the
  configured symbols is byte for byte, and the config loader admits only upper-case letters
  and digits in a symbol, so a value with a lower-case letter never matches. U-10, U-11. The
  criterion proper waits; the same answer can be seen today on N1 (6.7).
- **AC-22.** `symbol=BTC-USDT` and `symbol=BTC%2FUSDT` (which decodes to `BTC/USDT`): the
  answer of AC-20. fauxchange never returns -1100 from this endpoint. U-10, U-11. Today.
- **AC-23.** Under A, a request for `BTCUSDT` returns the levels of 6.5.2 and a request for
  `ETHUSDT` those of 6.5.3. The two books differ in every way that can be seen: number of
  levels, best prices, quantities. Waits.

**Error responses**

- **AC-24.** Every error response of this endpoint has status 400 (U-11), the header
  `Content-Type: application/json;charset=UTF-8` (U-12), and a body that is one JSON object
  with exactly the members `code` (a negative JSON integer) and `msg` (a JSON string), in
  that order, compact. The pairs of code and message are the six rows of 4.1. No message
  contains anything taken from the request. Each is observable as section 6.7 says.
- **AC-25.** `GET /api/v3/depth?limit=0` gets exactly one error, the one for the missing
  symbol (AC-18), because the symbol's presence is checked before the form of `limit` (4.2).
  U-13. Today.
- **AC-26.** No request changes a book: the handler holds the books as `const` and calls only
  `depth()`. After each request of AC-13 to AC-22 and AC-25 sent to a server started with A,
  `GET /api/v3/depth?symbol=BTCUSDT` returns the body of AC-10, byte for byte the same as
  before. Waits.

**Seeded and repeatable**

- **AC-27.** A response body is a function of the start-up input and the request only: no
  clock, no counter, no random source is read. Two equal requests to one server get equal
  bytes. Counts as met when shown for a request that returns levels. Waits.
- **AC-28.** The book is a function of the start-up input only (6.4). "The same start-up
  input" is the same config file, byte for byte, hence the same port; the server sets
  `SO_REUSEADDR`, so it can listen again at once. The body after the restart equals the body
  before it. Waits.
- **AC-29.** The procedure of 6.4 uses integers only, all below 2^63, and no library whose
  result differs between platforms. The levels returned equal the levels of 6.5, string for
  string. Checked by running the black-box tests on Linux and on macOS. Waits.

**What stays as it is**

- **AC-30.** `/api/v3/depth` is added to the router's route table with the method `GET`. The
  router's existing rule then gives `POST`, `PUT`, `DELETE` and every other method status
  405, `Allow: GET`, `Content-Type: text/html; charset=utf-8` and the existing HTML page. The
  method is checked before any parameter, so `POST /api/v3/depth` without a symbol is 405 and
  not -1102. Today.
- **AC-31.** `GET /api/v3/ping`, `GET /api/v3/time` and unknown paths are untouched. The
  existing one-argument constructor `Router(const Clock&)` is kept, so the existing tests
  compile and pass with no line changed (7.1). No test under `tests/unit/engine` or
  `tests/unit/feed` is changed. Today.

**Client libraries**

- **AC-32.** "Its own order-book call" is ccxt's endpoint method, by the owner's decision
  (section 9, OQ-2: Reading 1). ccxt 4.5.97: a `ccxt.binance` whose `urls["api"]` hosts were
  replaced as the existing fixture does, then
  `exchange.public_get_depth({"symbol": "BTCUSDT", "limit": N})`. This is how the existing
  tests call `ping` and `time` (`public_get_ping()`, `public_get_time()`). The call sends
  `GET /api/v3/depth` and nothing else and returns the parsed JSON object (L-1). Under input
  A it returns without raising; `lastUpdateId` equals 730214; `bids` and `asks`, each string
  converted to `Decimal`, equal the first N levels of each side of the seeded book of
  BTCUSDT. Checked for N = 5 and N = 1000. ccxt's unified `fetch_order_book` is not part of
  this criterion and is not supported yet (section 9, OQ-2; 7.5). Waits.
- **AC-33.** python-binance 1.0.38: `Client("fauxchange-test-key", "fauxchange-test-secret",
  ping=False)` with `client.API_URL = f"{base_url}/api"`, as the existing fixture does, then
  `client.get_order_book(symbol="BTCUSDT", limit=N)`. In that version the call sends
  `GET /api/v3/depth` with those two parameters, returns the parsed JSON object, and raises
  `BinanceAPIException` for a status outside 200 to 299 (L-2). It returns without raising;
  `lastUpdateId` equals 730214; `bids` and `asks`, each string converted to `Decimal`, equal
  the first N levels of each side of the seeded book of BTCUSDT under A. Checked for N = 5 and
  N = 1000. Waits.

**Tests and fixtures**

- **AC-34.** The change adds no code that opens an outbound connection: the server only
  accepts. The black-box and client-library tests keep a guard like `loopback_only` in
  `tests/compat/conftest.py` (6.8). The checks can be made today; met in full when the
  waiting tests pass.
- **AC-35.** The change adds no file that is, or looks like, a recorded response. The examples
  in `openapi.yaml` and the tables of 6.5 are computed from the procedure and say so.
- **AC-46.** No recording is added or changed. The only recorded responses this spec uses are
  the twelve of R-1, named as recorded from Binance.US, a separate service, as evidence of
  shape only. Tests take no expected value from them. If a test uses them at all, it is to
  show that a 200 response of fauxchange has the same keys and JSON types, and it says where
  they come from.

**Docs and running it**

- **AC-36.** Section 7.5 lists every documentation change, its content and its owner. While
  criteria wait, each of those texts says so and none calls the endpoint working.
- **AC-37.** The documented command is, from the repository root after a build:
  `./build/bin/fauxchange --config config/fauxchange.seeded.example.jsonc`. That file is
  start-up input A on port 8080 (6.2). Once the owner's two methods exist it gives a server
  that answers `GET http://127.0.0.1:8080/api/v3/depth?symbol=BTCUSDT` as in AC-1. Today the
  command exits with status 1 and prints the engine's `NotImplemented` message (6.1); the
  docs say so. Waits.

**Constraint**

- **AC-38.** Files added: section 7.1. No file is moved or renamed. No dependency is added or
  replaced. Existing interfaces change in four places only, each needed by this endpoint:
  the config gains one optional key and `Config` one optional member; `Router` gains a second
  constructor, a route and a handler; `fauxchange_api` links `fauxchange_engine`; `main.cpp`
  builds the books and passes them to the router.

**From the owner's decisions**

- **AC-39.** Section 8 states what the change may and may not contain. In short: the only
  store of levels is `engine::OrderBook`; levels enter it through `add()` only and leave it
  through `depth()` only; the list of seed orders exists only while a book is being filled;
  no file under `src/engine` is edited.
- **AC-40.** `docs/PLAN.md` gets the note whose text is given word for word in 7.5. It is
  made of the four points the ticket records under Q-2 and of nothing else.
- **AC-41.** A and B differ in the seed only (42 and 271828). Under A,
  `GET /api/v3/depth?symbol=BTCUSDT` returns the levels of 6.5.2; under B those of 6.5.4.
  Level for level, every price and every quantity differs; the best bids are
  `10000.42000000` and `12718.28000000`. For any two different seeds the books of one symbol differ (6.6, P5).
  Waits.
- **AC-42.** A server started with N1 (the symbols `BTCUSDT` and `ETHUSDT`, no `seeded_books`)
  answers `GET /api/v3/depth?symbol=BTCUSDT` with status 400 and
  `{"code":-1112,"msg":"No orders on book for symbol."}`. This is **not** the answer of
  AC-20: a configured symbol is a symbol the server lists, and it has no book. The body
  carries no level. It is an error response as in AC-24. U-17, U-11. Today.
- **AC-43.** Under A, `GET /api/v3/depth?symbol=BTCUSDT&limit=7500` returns exactly 7500 bids
  and exactly 7500 asks: levels k = 0 to 7499 of each side. Level 7499 of each side is
  written out in 6.5.2. Waits.
- **AC-44.** Under A, `GET /api/v3/depth?symbol=BTCUSDT&limit=7501` has status 200 and the
  same body, byte for byte, as the request of AC-43. Documented (F-5). Waits.
- **AC-45.** Section 7.5 names the passages of the four documents, what each must say, and
  who writes it.

---

## 3. Data types

| Wire | Internal | Rule |
|---|---|---|
| `lastUpdateId`, JSON integer | `std::uint64_t`, the config value `seeded_books.last_update_id`, from 1 to 9007199254740991 (2^53 - 1) | Written in decimal digits. Never a string, a fraction or an exponent. The upper bound is the largest integer every JSON reader represents exactly; the docs give no range (U-16). |
| a price, JSON string | `Price`: `int64_t` counting units of 10^-8 (`src/common/fixed_point.hpp`) | `Price::to_string()`, that is `format_decimal(raw)`: the integer part `raw / 100000000` in decimal without leading zeros (a single `0` if it is zero), a point, then `raw % 100000000` as exactly eight digits. `1000042000000` becomes `"10000.42000000"`. No sign, no exponent, no grouping, no trimming of zeros. |
| a quantity, JSON string | `Quantity`: the same representation | The same rule. `295000` becomes `"0.00295000"`. |
| a level, JSON array | `engine::PriceLevel{price, quantity}` | `[<price string>, <quantity string>]`, two elements. |
| `bids`, `asks` | `engine::DepthSnapshot::bids`, `::asks` as returned by `OrderBook::depth(n)` | Element for element, in the order returned. |
| `limit`, query parameter | `std::size_t` passed to `depth()` | 100 when absent; the value when it is from 1 to 7500; 7500 when it is larger. Section 5.1 for the parsing. |
| `symbol`, query parameter | the key of the book | Percent-decoded, then compared byte for byte with the configured symbols. |
| `code`, JSON integer | a negative `int` | One of the six codes of 4.1. |
| `msg`, JSON string | a constant string | The text of 4.1, character for character. |

No `float` or `double` is used anywhere between the config file and the response.

**The bytes of a body.** Both bodies are compact JSON: no space, tab or line break outside
strings. The members come in a fixed order: `lastUpdateId`, `bids`, `asks`; and `code`, `msg`.
Strings need no escape (digits, a point, and the fixed messages, which contain no quotation
mark, backslash or control character; the `/` in "empty/null" is written as it is). So:

```
{"lastUpdateId":730214,"bids":[["10000.42000000","0.00295000"]],"asks":[["10000.59000000","0.05295000"]]}
{"code":-1121,"msg":"Invalid symbol."}
```

The first is the body of `GET /api/v3/depth?symbol=BTCUSDT&limit=1` under A. The docs print
their examples indented and say nothing of the bytes; the compact form is what the server
already sends for `ping` and `time`. `nlohmann::json` sorts members by name, which would put
`asks` first; the 200 body needs an order-preserving build (`nlohmann::ordered_json`, or
writing the text directly).

**Headers.** A 200 response and an error response carry
`Content-Type: application/json;charset=UTF-8`, `Server: fauxchange` and `Content-Length`, as
the existing JSON responses do. No rate-limit header is sent (out of scope).

---

## 4. Error cases

### 4.1 The responses

| # | Condition | HTTP status | `code` | `msg` | Source |
|---|---|---|---|---|---|
| E-1 | `symbol` is sent more than once, or `limit` is sent more than once | 400 | -1101 | `Duplicate values for a parameter detected.` | The text is in `errors.md` under `-1101 TOO_MANY_PARAMETERS`. Which request returns it: UNVERIFIED (U-15). Status: U-11. |
| E-2 | `symbol` is not sent, or is sent with an empty value | 400 | -1102 | `Mandatory parameter 'symbol' was not sent, was empty/null, or malformed.` | `errors.md`, `-1102`, second message, with the name filled in; shown filled in for two other requests in the changelog (F-6). For this endpoint, and for the empty value: UNVERIFIED (U-8). Status: U-11. |
| E-3 | `limit` is sent with an empty value | 400 | -1105 | `Parameter 'limit' was empty.` | `errors.md`, `-1105 PARAM_EMPTY`, second message. Which request returns it: UNVERIFIED (U-7). Status: U-11. |
| E-4 | `limit` is sent, is not empty, and is not a string of ASCII digits; or it is all digits and its value is zero | 400 | -1130 | `Data sent for parameter 'limit' is not valid.` | `errors.md`, `-1130 INVALID_PARAMETER`, second message. Which request returns it: UNVERIFIED (U-6). Status: U-11. |
| E-5 | `symbol` is not one of the configured symbols | 400 | -1121 | `Invalid symbol.` | `rest-api.md`, "Error Codes", the sample payload; `errors.md`, `-1121 BAD_SYMBOL` (F-7). For this endpoint: U-9. For lower case and other characters: U-10. Status: U-11. |
| E-6 | `symbol` is configured and the server holds no book for it (its config has no `seeded_books`) | 400 | -1112 | `No orders on book for symbol.` | The text is in `errors.md` under `-1112 NO_DEPTH`. Which request returns it: UNVERIFIED (U-17). Status: U-11. |
| E-7 | The method is not `GET` | 405 | none | the existing HTML page, with `Allow: GET` | Existing behavior, UNVERIFIED as before (`docs/COMPATIBILITY.md`, "Unverified", item 2). Not settled here. |

A value of `limit` above 7500 is not an error (AC-13).

**The rule for the message text.** `errors.md` gives most codes a general message and a
second one with a placeholder for the parameter's name. Where the only placeholder is the
name, fauxchange sends the second one with the name put between the two apostrophes, as the
changelog shows it for `-1102`. Where a message has no placeholder (E-1, E-5, E-6), it is
sent as written. Which of the two the real API sends for this endpoint is UNVERIFIED, under
the entry named in the table.

**Status 400.** The docs give "4XX" for requests that are the sender's fault and no status
per code. fauxchange sends 400 for all six: it is the status the docs show for a request that
fails outright in the two places where they show one (F-8). The developer marks each use
`UNVERIFIED` in a comment (7.5).

### 4.2 Order of checks

The first check that fails decides the response. Exactly one error is returned.

| Step | Check | Fails with |
|---|---|---|
| 0 | The path is `/api/v3/depth` and the method is `GET` (the router's existing rule; the query string plays no part) | 404 or E-7 |
| 1 | Neither `symbol` nor `limit` occurs more than once | E-1 |
| 2 | `symbol` is present and not empty | E-2 |
| 3 | If `limit` is present: it is not empty | E-3 |
| 4 | If `limit` is present: it is all ASCII digits and its value is not zero | E-4 |
| 5 | `symbol` equals a configured symbol | E-5 |
| 6 | The server holds a book for the symbol | E-6 |
| 7 | none: `depth(effective limit)` is called and written out | 200 |

The idea behind the order: first what can be judged from the request alone, in the order the
docs' parameter table lists the parameters (`symbol`, then `limit`); then what needs to know
what the server holds. The docs say nothing about the order (U-13).

Requests wrong in two ways, and what they get:

| Request (query string) | Response |
|---|---|
| `limit=0` | E-2 (AC-25) |
| `symbol=&limit=abc` | E-2 |
| `symbol=NOSUCHPAIR&limit=0` | E-4 |
| `symbol=NOSUCHPAIR&limit=` | E-3 |
| `symbol=NOSUCHPAIR&limit=7501` | E-5 |
| `symbol=BTCUSDT&symbol=ETHUSDT&limit=0` | E-1 |
| `limit=1&limit=2` | E-1 |
| `symbol=BTCUSDT&limit=0` on N1 | E-4 |
| `symbol=BTCUSDT&limit=7501` on N1 | E-6 |
| `symbol=btcusdt&limit=5` on N1 | E-5 |
| `POST` with no query string | E-7 |

---

## 5. Edge cases

### 5.1 Reading the query string

The docs say only "For `GET` endpoints, parameters must be sent as a `query string`." and
"Parameters may be sent in any order." Everything below is fauxchange's rule (U-14).

1. The query string is what follows the first `?` of the request target. Without a `?` it is
   empty.
2. It is split at every `&`. Empty pieces are dropped.
3. In a piece, the name is the text before the first `=` and the value is the text after it.
   A piece without `=` is a name with an empty value.
4. The name and the value are percent-decoded: `%` followed by two hexadecimal digits, in
   either case, becomes that byte. A `%` not followed by two hexadecimal digits stays as it
   is.
5. Names are compared byte for byte, case and all, with `symbol` and `limit`. A piece with any
   other name is ignored with its value, however often it occurs. That includes
   `symbolStatus`.
6. Counting for E-1 is done on the decoded names.

Whether `+` is turned into a space is not specified, because no request can tell: with
either reading a name with a `+` is neither `symbol` nor `limit`, a symbol value with a `+`
matches no configured symbol, and a limit value with a `+` is not all digits.

| Query string | Result | Why |
|---|---|---|
| (none), or `?` alone | E-2 | no symbol |
| `symbol` | E-2 | a name with an empty value |
| `&&symbol=BTCUSDT&` | as `symbol=BTCUSDT` | empty pieces are dropped |
| `limit=5&symbol=BTCUSDT` | as `symbol=BTCUSDT&limit=5` | any order |
| `symbol=%42TCUSDT` | as `symbol=BTCUSDT` | `%42` is `B` |
| `%73ymbol=BTCUSDT` | as `symbol=BTCUSDT` | names are decoded too |
| `symbol=BTCUSDT&limit=%35` | as `limit=5` | `%35` is `5` |
| `symbol=BTCUSDT%` | E-5 | the `%` stays; no such symbol |
| `symbol=BTC%2` | E-5 | the same |
| `symbol=%20BTCUSDT`, `symbol=BTCUSDT%20` | E-5 | nothing is trimmed |
| `symbol=BTC+USDT` | E-5 | under either reading of `+` |
| `symbol=BTCUSDT=X` | E-5 | the value is `BTCUSDT=X` |
| `symbol%3DBTCUSDT` | E-2 | the piece has no `=` before decoding, so its name is `symbol=BTCUSDT`, which is unknown |
| `Symbol=BTCUSDT`, `SYMBOL=BTCUSDT` | E-2 | unknown names are ignored, so no symbol was sent |
| `symbol=BTCUSDT&LIMIT=0` | as `symbol=BTCUSDT` | `LIMIT` is ignored |
| `symbol=BTCUSDT&foo=bar`, `...&foo=1&foo=2` | as `symbol=BTCUSDT` | unknown names are ignored |
| `symbol=BTCUSDT&symbolStatus=TRADING`, `...&symbolStatus=HALT`, `...&symbolStatus=nonsense` | as `symbol=BTCUSDT` | not implemented; ignored (U-14) |
| `symbol=BTCUSDT&timestamp=1&signature=x` | as `symbol=BTCUSDT` | no authentication in this ticket |
| `symbol=BTCUSDT&symbol=BTCUSDT` | E-1 | twice, even with equal values |
| `symbol=BTCUSDT&symbol=` | E-1 | twice |
| `symbol=BTCUSDT&%73ymbol=ETHUSDT` | E-1 | counted after decoding |
| `symbol=BTCUSDT&limit=5&limit=5` | E-1 | twice |

### 5.2 Values of `limit` (with `symbol=BTCUSDT`)

| `limit=` | Result |
|---|---|
| absent | 200, `depth(100)` |
| `1` | 200, one level a side |
| `100` | 200, the same body as without `limit` |
| `7500` | 200, `depth(7500)` |
| `7501`, `10000`, `18446744073709551616`, a 1 followed by 29 zeros, 1000 digits | 200, the same body as `7500` |
| `007`, `0100` | 200, as `7` and `100`: leading zeros do not change the value (U-18) |
| `0`, `00`, `000` | E-4 |
| `-1`, `-0`, `+5`, `%2B5` | E-4 |
| `abc`, `1.5`, `1e3`, `0x10`, `5a`, `1,000`, `١٢` (digits that are not ASCII) | E-4 |
| `%205`, `5%20` (a space) | E-4 |
| empty | E-3 |

The value is never converted through a type that can overflow. One way: drop leading zeros;
nothing left means zero; more than four digits left means above the maximum; otherwise read
the at most four digits.

### 5.3 Values of `symbol`

The comparison is with the configured symbols, which the config loader restricts to upper-case
letters and digits.

| `symbol=` | Result |
|---|---|
| a configured symbol with a book | 200 |
| a configured symbol, server without `seeded_books` | E-6 |
| empty | E-2 |
| `NOSUCHPAIR`, `BTC`, `BTCUSDTX`, `USDTBTC` | E-5 |
| `btcusdt`, `Btcusdt`, `BTCusdt` | E-5 |
| `BTC-USDT`, `BTC/USDT` (sent as `BTC%2FUSDT`), `BTC_USDT`, `BTC.USDT` | E-5 |
| a value with a space, a NUL byte (`%00`), or bytes that are not ASCII | E-5 |
| a value of several thousand characters | E-5, if the request gets past the HTTP layer |

### 5.4 Paths, methods, the HTTP layer

| Request | Result |
|---|---|
| `GET /api/v3/depth/`, `GET /api/v3/Depth`, `GET /api/v1/depth` | 404, as any unknown path today |
| `POST`, `PUT`, `DELETE`, `HEAD`, `PATCH`, `OPTIONS` on `/api/v3/depth`, with or without a query string or a body | E-7 |
| `GET` with a request body | the body is ignored |
| A request that is not valid HTTP, or whose header is larger than the HTTP layer accepts | unchanged by this ticket: the connection is closed |
| Several requests on one connection, an error among them | the connection stays open, as today |

### 5.5 The config key and start-up

`seeded_books` is defined in 6.3. A config error ends the process with status 1 before any
socket is opened, as config errors do today.

| Config | Result |
|---|---|
| no `seeded_books` | starts; holds no book; E-6 for a configured symbol, E-5 for any other |
| `seeded_books` and no `symbols`, or an empty `symbols` array | starts: there is nothing to fill. Every symbol gets E-5. This start succeeds today as well. |
| `seeded_books` and one symbol | that symbol is at position 0 and gets the deep book |
| `seeded_books` is not an object; has a key other than `seed` and `last_update_id`; lacks one of the two | config error |
| `seed` or `last_update_id` is a string, a boolean, `null`, or a number written with a fraction or an exponent (`1.0`, `1e3`) | config error |
| `seed` below 0 or above 999999 | config error |
| `last_update_id` below 1 or above 9007199254740991 | config error |
| `seeded_books` present and a symbol's `tick_size` or `step_size` above `10000` | config error naming `symbols[<i>].tick_size` or `symbols[<i>].step_size` |
| `seeded_books` present, at least one symbol, and `OrderBook::add()` or `OrderBook::depth()` throws | the process ends with status 1 before any socket is opened (6.1). This is today's state. |
| `seeded_books` present and `add()` answers a seed order with anything but exactly one `OrderAccepted` for that order | the same: status 1, an error line naming the symbol and the order number |

---

## 6. Test contract

Everything a black-box tester needs. The tester reads this section, `openapi.yaml`, and
nothing of the implementation.

### 6.1 Starting and stopping the server

- **The command.** `<binary> --config <file>`, where `<binary>` is `build/bin/fauxchange`
  under the repository root, or the path in the environment variable `FAUXCHANGE_BIN`, as in
  `tests/compat/conftest.py`.
- **The config file** is JSON (comments allowed). A test writes its own, with
  `"listen": {"host": "127.0.0.1", "rest_port": <a free port the test picked>}` and the rest
  as 6.2 gives it.
- **Order of start-up.** The server reads its config, then builds every book, then opens its
  listening socket. A connection is never accepted by a server whose books are incomplete.
- **Ready** means: the port accepts a TCP connection. A test waits for that, as
  `_wait_until_listening` does today with its limit of 10 seconds. A harness may allow more
  time; it may not treat a slow start as a pass.
- **A start that fails.** The process exits with status 1 and never accepts a connection.
  The reason is in its output (standard output and standard error together). A harness that
  sees the process exit before the port is ready fails the test and shows that output. It
  never skips the test and never marks it as an expected failure.
- **Today.** With `seeded_books` and at least one symbol the start fails, because
  `OrderBook::add()` throws. The output then contains this text, which comes from
  `src/engine/not_implemented.hpp`: `OrderBook::add is not implemented yet`. A test that
  fails for this reason shows the state the ticket calls "waiting for the owner's code". If
  `add()` exists and `depth()` does not, the start fails in the same way with
  `OrderBook::depth is not implemented yet`, because the server reads each book once before
  it listens (7.1).
- **No test asserts that a seeded server fails to start.** That state ends when the owner's
  code arrives.
- **Stopping.** `SIGTERM` or `SIGINT`: the server exits with status 0.
- **Restart (AC-28).** Stop, then run the same command with the same file. The port is the
  same; the server sets `SO_REUSEADDR`.

### 6.2 The start-up inputs

The two symbols used throughout, as written in every input that has symbols:

```json
"symbols": [
  {"symbol": "BTCUSDT", "base_asset": "BTC", "quote_asset": "USDT",
   "tick_size": "0.01", "step_size": "0.00001"},
  {"symbol": "ETHUSDT", "base_asset": "ETH", "quote_asset": "USDT",
   "tick_size": "0.01", "step_size": "0.0001"}
]
```

Their order matters: `BTCUSDT` is at position 0 and `ETHUSDT` at position 1.

| Input | `listen` | `symbols` | `seeded_books` | Holds |
|---|---|---|---|---|
| **A** | loopback, the test's port | the two above | `{"seed": 42, "last_update_id": 730214}` | BTCUSDT: 7700 bids, 7600 asks. ETHUSDT: 40 bids, 25 asks. `lastUpdateId` 730214. |
| **B** | the same | the same | `{"seed": 271828, "last_update_id": 730214}` | The same counts, other levels. Differs from A in the seed only (AC-41). |
| **C** | the same | the same | `{"seed": 42, "last_update_id": 9007199254740991}` | The levels of A. `lastUpdateId` 9007199254740991. Differs from A in that value only (AC-3). |
| **N1** | the same | the same | absent | No book. Names symbols and carries no seed (AC-42). |
| **N0** | the same | absent | absent | No symbol, no book. What `tests/compat/conftest.py` starts today. |

How the ticket's terms map onto them: `S` = `D` = `BTCUSDT` under A; the second seeded symbol
is `ETHUSDT`; `X` of AC-42 is `BTCUSDT` under N1; the seeds `A` and `B` of AC-41 are 42 and
271828.

`config/fauxchange.seeded.example.jsonc` (a new file, 7.1) is input A with
`"rest_port": 8080` and `"ws_port": 8081`, as in `config/fauxchange.example.jsonc`. It has
no `accounts` key: nothing in this ticket reads accounts. It is the file the documented
command names (AC-37). A test of AC-37 runs that command as written, from the repository root, and so uses
port 8080; if the port is taken the test fails and says so.

### 6.3 The config key

A new optional top-level key of the server's config file. It is how the seed and the
`lastUpdateId` constant reach the server: there is no command-line option for either, and
nothing is read from the environment.

```jsonc
"seeded_books": {
  "seed": 42,                 // integer, 0 to 999999
  "last_update_id": 730214    // integer, 1 to 9007199254740991
}
```

- Both members are required. No other member is allowed.
- Each is a JSON number written without a fraction and without an exponent, inside its range.
- With the key present, the server builds one book for every entry of `symbols`, by the
  procedure of 6.4, and reports `last_update_id` as `lastUpdateId` in every 200 response.
- Without the key the server builds no book. There is no default seed and no default book.
- With the key present, every symbol's `tick_size` and `step_size` must be at most `10000`,
  so that no generated value leaves the range of the fixed-point types.
- The seed's upper bound and the bound on `tick_size` and `step_size` together keep every
  generated value below 2^63 (6.4).

Errors follow the loader's existing form, `config: <field>: <what>`, and the process exits
with status 1. The field names are part of the contract: `seeded_books`,
`seeded_books.seed`, `seeded_books.last_update_id`, `symbols[<i>].tick_size`,
`symbols[<i>].step_size`.

### 6.4 The generating procedure

All values are non-negative integers below 2^63. `mod` is the remainder of integer division;
it is only ever applied to non-negative numbers, so every language agrees on it. "Raw" means
the fixed-point unit of 10^-8: the decimal string `"0.01"` is 1000000 raw, `"0.00001"` is
1000 raw, `"0.0001"` is 10000 raw.

**Inputs**, for one symbol:

- `seed`: the config value, 0 to 999999.
- `i`: the symbol's position in the config's `symbols` array, counted from 0.
- `T`: the symbol's `tick_size` in raw units. `Z`: its `step_size` in raw units.

**Number of levels**

| Position | Bid levels `NB` | Ask levels `NA` |
|---|---|---|
| `i` = 0 | 7700 | 7600 |
| `i` ≥ 1 | 40 | 25 |

**Per symbol**

```
c  = (7 * seed + 1009 * i) mod 10000
PB = 1000000 + seed              bid anchor, in ticks
G  = 1 + (c mod 20)              gap between the anchors, in ticks: 1 to 20
PA = PB + G                      ask anchor, in ticks
```

**Bid level `k`**, for `k` = 0, 1, ..., `NB` - 1 (level 0 is the best bid):

```
v            = (c + 7919 * k) mod 10000
price_ticks  = PB - 3 * k - (v mod 3)
quantity_steps = v + 1
```

**Ask level `k`**, for `k` = 0, 1, ..., `NA` - 1 (level 0 is the best ask):

```
w            = (c + 5000 + 3571 * k) mod 10000
price_ticks  = PA + 3 * k + (w mod 3)
quantity_steps = w + 1
```

**Fixed-point values and strings**

```
price_raw    = price_ticks * T
quantity_raw = quantity_steps * Z
string(raw)  = decimal(raw div 100000000) "." (raw mod 100000000 written as 8 digits)
```

That is the whole book: `NB` bid levels and `NA` ask levels, each one price and one quantity.
Largest values that can occur: `price_raw` at most 2022818 * 10^12, `quantity_raw` at most
10^16; both are far below 2^63.

**How the book is filled** (not visible from outside; binding on the implementation). For
each symbol, in the order of the config, a new `engine::OrderBook` receives one order per
level through `OrderBook::add()`: first the bids for `k` = 0 to `NB` - 1, then the asks for
`k` = 0 to `NA` - 1. The orders are numbered `n` = 1, 2, ..., `NB` + `NA` in that sequence,
separately for each book. Order `n` is

```
id = n,  account = n,  side = Buy for a bid and Sell for an ask,
type = Limit,  time_in_force = GTC,  price = price_raw,  quantity = quantity_raw
```

which is the shape of the orders in `tests/unit/engine/support.hpp` (`limit()`: every order
its own account). The `account` value was decided by the owner (section 9, OQ-3: every seed
order has an account of its own); nothing visible over HTTP depends on it. No order crosses: every bid is below every ask (6.6, P2), so each one
rests. Each call must return exactly one event, `OrderAccepted` with that order's id;
anything else ends the start-up (5.5). One level is one order, so the quantity `depth()`
reports for a price is that order's quantity.

### 6.5 Written-out levels

**Which levels are written out.** Under A: for BTCUSDT, levels 0 to 9, 99, 100, 4999, 5000,
7499, 7500 and the last one of each side; for ETHUSDT, the whole book. Under B: for BTCUSDT,
levels 0 to 4, 7499, 7500 and the last one of each side; for ETHUSDT, levels 0 to 2 and the
last one of each side. Every other level is defined by 6.4 and by nothing else.

Levels 7500 and above of BTCUSDT are in the book and in no response, since no response holds
more than 7500 levels a side. They are written out so that an implementation of the procedure
can be checked there too.

**How a tester gets expected values.** Write the procedure of 6.4 in the test language, from
6.4 alone. Check it against every row below, in a test of its own that needs no server. Then
use it to produce the full expected lists. Never take an expected value from a server.

Columns: `k`; `v` or `w`; `price_ticks`; `quantity_steps`; then the two strings as the
response carries them.

#### 6.5.1 The per-symbol values

| Input | Symbol | `i` | `T` | `Z` | `c` | `PB` | `G` | `PA` | `NB` | `NA` |
|---|---|---|---|---|---|---|---|---|---|---|
| A (seed 42) | BTCUSDT | 0 | 1000000 | 1000 | 294 | 1000042 | 15 | 1000057 | 7700 | 7600 |
| A (seed 42) | ETHUSDT | 1 | 1000000 | 10000 | 1303 | 1000042 | 4 | 1000046 | 40 | 25 |
| B (seed 271828) | BTCUSDT | 0 | 1000000 | 1000 | 2796 | 1271828 | 17 | 1271845 | 7700 | 7600 |
| B (seed 271828) | ETHUSDT | 1 | 1000000 | 10000 | 3805 | 1271828 | 6 | 1271834 | 40 | 25 |

Input C has the per-symbol values and the levels of A.

#### 6.5.2 Input A, BTCUSDT

Bids:

| `k` | `v` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 294 | 1000042 | 295 | `10000.42000000` | `0.00295000` |
| 1 | 8213 | 1000037 | 8214 | `10000.37000000` | `0.08214000` |
| 2 | 6132 | 1000036 | 6133 | `10000.36000000` | `0.06133000` |
| 3 | 4051 | 1000032 | 4052 | `10000.32000000` | `0.04052000` |
| 4 | 1970 | 1000028 | 1971 | `10000.28000000` | `0.01971000` |
| 5 | 9889 | 1000026 | 9890 | `10000.26000000` | `0.09890000` |
| 6 | 7808 | 1000022 | 7809 | `10000.22000000` | `0.07809000` |
| 7 | 5727 | 1000021 | 5728 | `10000.21000000` | `0.05728000` |
| 8 | 3646 | 1000017 | 3647 | `10000.17000000` | `0.03647000` |
| 9 | 1565 | 1000013 | 1566 | `10000.13000000` | `0.01566000` |
| 99 | 4275 | 999745 | 4276 | `9997.45000000` | `0.04276000` |
| 100 | 2194 | 999741 | 2195 | `9997.41000000` | `0.02195000` |
| 4999 | 7375 | 985044 | 7376 | `9850.44000000` | `0.07376000` |
| 5000 | 5294 | 985040 | 5295 | `9850.40000000` | `0.05295000` |
| 7499 | 4875 | 977545 | 4876 | `9775.45000000` | `0.04876000` |
| 7500 | 2794 | 977541 | 2795 | `9775.41000000` | `0.02795000` |
| 7699 (last) | 8675 | 976943 | 8676 | `9769.43000000` | `0.08676000` |

Asks:

| `k` | `w` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 5294 | 1000059 | 5295 | `10000.59000000` | `0.05295000` |
| 1 | 8865 | 1000060 | 8866 | `10000.60000000` | `0.08866000` |
| 2 | 2436 | 1000063 | 2437 | `10000.63000000` | `0.02437000` |
| 3 | 6007 | 1000067 | 6008 | `10000.67000000` | `0.06008000` |
| 4 | 9578 | 1000071 | 9579 | `10000.71000000` | `0.09579000` |
| 5 | 3149 | 1000074 | 3150 | `10000.74000000` | `0.03150000` |
| 6 | 6720 | 1000075 | 6721 | `10000.75000000` | `0.06721000` |
| 7 | 291 | 1000078 | 292 | `10000.78000000` | `0.00292000` |
| 8 | 3862 | 1000082 | 3863 | `10000.82000000` | `0.03863000` |
| 9 | 7433 | 1000086 | 7434 | `10000.86000000` | `0.07434000` |
| 99 | 8823 | 1000354 | 8824 | `10003.54000000` | `0.08824000` |
| 100 | 2394 | 1000357 | 2395 | `10003.57000000` | `0.02395000` |
| 4999 | 6723 | 1015054 | 6724 | `10150.54000000` | `0.06724000` |
| 5000 | 294 | 1015057 | 295 | `10150.57000000` | `0.00295000` |
| 7499 | 4223 | 1022556 | 4224 | `10225.56000000` | `0.04224000` |
| 7500 | 7794 | 1022557 | 7795 | `10225.57000000` | `0.07795000` |
| 7599 (last) | 1323 | 1022854 | 1324 | `10228.54000000` | `0.01324000` |

#### 6.5.3 Input A, ETHUSDT: the whole book

Bids (40):

| `k` | `v` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 1303 | 1000041 | 1304 | `10000.41000000` | `0.13040000` |
| 1 | 9222 | 1000039 | 9223 | `10000.39000000` | `0.92230000` |
| 2 | 7141 | 1000035 | 7142 | `10000.35000000` | `0.71420000` |
| 3 | 5060 | 1000031 | 5061 | `10000.31000000` | `0.50610000` |
| 4 | 2979 | 1000030 | 2980 | `10000.30000000` | `0.29800000` |
| 5 | 898 | 1000026 | 899 | `10000.26000000` | `0.08990000` |
| 6 | 8817 | 1000024 | 8818 | `10000.24000000` | `0.88180000` |
| 7 | 6736 | 1000020 | 6737 | `10000.20000000` | `0.67370000` |
| 8 | 4655 | 1000016 | 4656 | `10000.16000000` | `0.46560000` |
| 9 | 2574 | 1000015 | 2575 | `10000.15000000` | `0.25750000` |
| 10 | 493 | 1000011 | 494 | `10000.11000000` | `0.04940000` |
| 11 | 8412 | 1000009 | 8413 | `10000.09000000` | `0.84130000` |
| 12 | 6331 | 1000005 | 6332 | `10000.05000000` | `0.63320000` |
| 13 | 4250 | 1000001 | 4251 | `10000.01000000` | `0.42510000` |
| 14 | 2169 | 1000000 | 2170 | `10000.00000000` | `0.21700000` |
| 15 | 88 | 999996 | 89 | `9999.96000000` | `0.00890000` |
| 16 | 8007 | 999994 | 8008 | `9999.94000000` | `0.80080000` |
| 17 | 5926 | 999990 | 5927 | `9999.90000000` | `0.59270000` |
| 18 | 3845 | 999986 | 3846 | `9999.86000000` | `0.38460000` |
| 19 | 1764 | 999985 | 1765 | `9999.85000000` | `0.17650000` |
| 20 | 9683 | 999980 | 9684 | `9999.80000000` | `0.96840000` |
| 21 | 7602 | 999979 | 7603 | `9999.79000000` | `0.76030000` |
| 22 | 5521 | 999975 | 5522 | `9999.75000000` | `0.55220000` |
| 23 | 3440 | 999971 | 3441 | `9999.71000000` | `0.34410000` |
| 24 | 1359 | 999970 | 1360 | `9999.70000000` | `0.13600000` |
| 25 | 9278 | 999965 | 9279 | `9999.65000000` | `0.92790000` |
| 26 | 7197 | 999964 | 7198 | `9999.64000000` | `0.71980000` |
| 27 | 5116 | 999960 | 5117 | `9999.60000000` | `0.51170000` |
| 28 | 3035 | 999956 | 3036 | `9999.56000000` | `0.30360000` |
| 29 | 954 | 999955 | 955 | `9999.55000000` | `0.09550000` |
| 30 | 8873 | 999950 | 8874 | `9999.50000000` | `0.88740000` |
| 31 | 6792 | 999949 | 6793 | `9999.49000000` | `0.67930000` |
| 32 | 4711 | 999945 | 4712 | `9999.45000000` | `0.47120000` |
| 33 | 2630 | 999941 | 2631 | `9999.41000000` | `0.26310000` |
| 34 | 549 | 999940 | 550 | `9999.40000000` | `0.05500000` |
| 35 | 8468 | 999935 | 8469 | `9999.35000000` | `0.84690000` |
| 36 | 6387 | 999934 | 6388 | `9999.34000000` | `0.63880000` |
| 37 | 4306 | 999930 | 4307 | `9999.30000000` | `0.43070000` |
| 38 | 2225 | 999926 | 2226 | `9999.26000000` | `0.22260000` |
| 39 (last) | 144 | 999925 | 145 | `9999.25000000` | `0.01450000` |

Asks (25):

| `k` | `w` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 6303 | 1000046 | 6304 | `10000.46000000` | `0.63040000` |
| 1 | 9874 | 1000050 | 9875 | `10000.50000000` | `0.98750000` |
| 2 | 3445 | 1000053 | 3446 | `10000.53000000` | `0.34460000` |
| 3 | 7016 | 1000057 | 7017 | `10000.57000000` | `0.70170000` |
| 4 | 587 | 1000060 | 588 | `10000.60000000` | `0.05880000` |
| 5 | 4158 | 1000061 | 4159 | `10000.61000000` | `0.41590000` |
| 6 | 7729 | 1000065 | 7730 | `10000.65000000` | `0.77300000` |
| 7 | 1300 | 1000068 | 1301 | `10000.68000000` | `0.13010000` |
| 8 | 4871 | 1000072 | 4872 | `10000.72000000` | `0.48720000` |
| 9 | 8442 | 1000073 | 8443 | `10000.73000000` | `0.84430000` |
| 10 | 2013 | 1000076 | 2014 | `10000.76000000` | `0.20140000` |
| 11 | 5584 | 1000080 | 5585 | `10000.80000000` | `0.55850000` |
| 12 | 9155 | 1000084 | 9156 | `10000.84000000` | `0.91560000` |
| 13 | 2726 | 1000087 | 2727 | `10000.87000000` | `0.27270000` |
| 14 | 6297 | 1000088 | 6298 | `10000.88000000` | `0.62980000` |
| 15 | 9868 | 1000092 | 9869 | `10000.92000000` | `0.98690000` |
| 16 | 3439 | 1000095 | 3440 | `10000.95000000` | `0.34400000` |
| 17 | 7010 | 1000099 | 7011 | `10000.99000000` | `0.70110000` |
| 18 | 581 | 1000102 | 582 | `10001.02000000` | `0.05820000` |
| 19 | 4152 | 1000103 | 4153 | `10001.03000000` | `0.41530000` |
| 20 | 7723 | 1000107 | 7724 | `10001.07000000` | `0.77240000` |
| 21 | 1294 | 1000110 | 1295 | `10001.10000000` | `0.12950000` |
| 22 | 4865 | 1000114 | 4866 | `10001.14000000` | `0.48660000` |
| 23 | 8436 | 1000115 | 8437 | `10001.15000000` | `0.84370000` |
| 24 (last) | 2007 | 1000118 | 2008 | `10001.18000000` | `0.20080000` |

#### 6.5.4 Input B, BTCUSDT

Bids:

| `k` | `v` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 2796 | 1271828 | 2797 | `12718.28000000` | `0.02797000` |
| 1 | 715 | 1271824 | 716 | `12718.24000000` | `0.00716000` |
| 2 | 8634 | 1271822 | 8635 | `12718.22000000` | `0.08635000` |
| 3 | 6553 | 1271818 | 6554 | `12718.18000000` | `0.06554000` |
| 4 | 4472 | 1271814 | 4473 | `12718.14000000` | `0.04473000` |
| 7499 | 7377 | 1249331 | 7378 | `12493.31000000` | `0.07378000` |
| 7500 | 5296 | 1249327 | 5297 | `12493.27000000` | `0.05297000` |
| 7699 (last) | 1177 | 1248730 | 1178 | `12487.30000000` | `0.01178000` |

Asks:

| `k` | `w` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 7796 | 1271847 | 7797 | `12718.47000000` | `0.07797000` |
| 1 | 1367 | 1271850 | 1368 | `12718.50000000` | `0.01368000` |
| 2 | 4938 | 1271851 | 4939 | `12718.51000000` | `0.04939000` |
| 3 | 8509 | 1271855 | 8510 | `12718.55000000` | `0.08510000` |
| 4 | 2080 | 1271858 | 2081 | `12718.58000000` | `0.02081000` |
| 7499 | 6725 | 1294344 | 6726 | `12943.44000000` | `0.06726000` |
| 7500 | 296 | 1294347 | 297 | `12943.47000000` | `0.00297000` |
| 7599 (last) | 3825 | 1294642 | 3826 | `12946.42000000` | `0.03826000` |

#### 6.5.5 Input B, ETHUSDT

Bids:

| `k` | `v` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 3805 | 1271827 | 3806 | `12718.27000000` | `0.38060000` |
| 1 | 1724 | 1271823 | 1725 | `12718.23000000` | `0.17250000` |
| 2 | 9643 | 1271821 | 9644 | `12718.21000000` | `0.96440000` |
| 39 (last) | 2646 | 1271711 | 2647 | `12717.11000000` | `0.26470000` |

Asks:

| `k` | `w` | `price_ticks` | `quantity_steps` | price | quantity |
|---|---|---|---|---|---|
| 0 | 8805 | 1271834 | 8806 | `12718.34000000` | `0.88060000` |
| 1 | 2376 | 1271837 | 2377 | `12718.37000000` | `0.23770000` |
| 2 | 5947 | 1271841 | 5948 | `12718.41000000` | `0.59480000` |
| 24 (last) | 4509 | 1271906 | 4510 | `12719.06000000` | `0.45100000` |

### 6.6 Properties of every seeded book

They follow from 6.4 for every seed, every position and every tick and step size the config
key admits. Each is also a check a test can make on a whole side.

- **P1. Strict order.** Going from level `k` to `k` + 1, the bid price falls by 3 + (the
  second level's `v mod 3`) - (the first level's `v mod 3`) ticks, which is from 1 to 5. The
  ask price rises by the same kind of amount. So bids are strictly descending, asks strictly
  ascending, and no price repeats on a side.
- **P2. Not crossed.** The best bid is at most `PB` ticks, the best ask at least `PA` ticks,
  and `PA` - `PB` is at least 1. So every bid is below every ask.
- **P3. Positive.** The lowest bid is at least 1000000 - 3 * 7699 - 2 = 976901 ticks. Every
  quantity is at least one step.
- **P4. On the grid.** Every price is a whole number of tick sizes and every quantity a whole
  number of step sizes.
- **P5. Two seeds, two books.** Take one symbol and two different seeds. If `c` differs, the
  quantities of bid level 0 differ (`c` + 1 steps each). If `c` is the same, `v mod 3` at
  level 0 is the same and the best bid prices differ by the difference of the seeds. Either
  way the books differ at bid level 0.
- **P6. The first symbol differs from every other** in its number of levels. Two later
  symbols with the same step size differ in the quantity of bid level 0, as long as their
  positions differ by less than 10000.
- **P7. No quantity repeats on a side.** A side has at most 10000 levels, and 7919 and 3571
  share no factor with 10000, so the values of `v` (and of `w`) on a side are all different.
  A list of levels that is cut, shifted or reordered therefore never passes for the right
  one.
- **P8. Level by level.** `v` at level `k` + 1 is `v` at level `k` plus 7919, or minus 2081.
  `w` at level `k` + 1 is `w` at level `k` plus 3571, or minus 6429.
- **P9. Never empty.** Every seeded book has at least 25 levels on each side. A seed cannot
  produce a book that is empty on a side.

### 6.7 What can be observed today, and what waits

| Start-up input | Today |
|---|---|
| N0, N1 | The server starts. |
| A, B, C | The server exits with status 1 (6.1). Every test that needs one of them fails for that reason and counts as waiting. |

| Criterion | On a seeded server (A, B, C) | Today, without a book |
|---|---|---|
| AC-1 to AC-12, AC-23, AC-26 to AC-29, AC-32, AC-33, AC-37, AC-41, AC-43 | The criterion. Waits. | Nothing. |
| AC-13, AC-44 | The answer is a 200 response with levels. Waits. | On N1, `symbol=BTCUSDT&limit=7501` gets E-6, not E-4: it shows only that a limit above the maximum is not refused as a limit. It does not show the criterion. |
| AC-14 to AC-17 | The criterion is sent with a seeded symbol. Waits. | The same error is returned on N1 for `symbol=BTCUSDT` with the same `limit`, and on any input for `symbol=NOSUCHPAIR` with the same `limit`, because the form of `limit` is checked before the symbol is looked up (4.2). A test of this passes today. It is extra evidence, not the criterion. |
| AC-21 | The criterion: a seeded symbol in lower case. Waits. | On N1, `symbol=btcusdt` gets E-5: a configured symbol in lower case. Extra evidence, passes today. |
| AC-18, AC-19, AC-20, AC-22, AC-25 | The same answers. | The criterion. On N0 or N1. |
| AC-24 | For each error response, as it becomes observable. | All six error bodies can be seen today: E-1 to E-5 on any input, E-6 on N1. |
| AC-30, AC-31 | The same. | The criterion. On N0 or N1. |
| AC-42 | Not applicable. | The criterion. On N1. |
| AC-34 | Met in full when the waiting tests pass. | The guard and the reviewer's reading. |
| AC-35, AC-36, AC-38, AC-39, AC-40, AC-45, AC-46 | Checked by the reviewer. | Checked by the reviewer. |

### 6.8 How the black-box tests are organized

- **Where.** Raw-HTTP tests go in `tests/conformance`. Tests that drive ccxt or
  python-binance go in `tests/compat`. `qa` owns both sets.
- **With what.** The Python environment of `tests/compat` (`tests/compat/requirements.txt`:
  pytest, ccxt, python-binance) and, for raw HTTP, the standard library (`http.client`),
  which sends a request target exactly as written. No package is added.
- **Commands.**
  `tests/compat/.venv/bin/python -m pytest tests/conformance -v` and
  `tests/compat/.venv/bin/python -m pytest tests/compat -v`.
- **Two markers**, registered in each directory's `conftest.py`:
  - `waits_for_engine`: on every test that needs start-up input A, B or C.
  - `unverified`: on every test whose expected value rests on an entry of section 10. The
    test's docstring names the entry.

  Adding `-m "not waits_for_engine"` to either command gives the tests that must pass today.
  Without it the waiting tests run and fail, which is the expected state. A marker selects;
  it never skips a test inside a full run and never turns a failure into a pass.
- **Naming.** Each test names its criterion, as `.claude/agents/qa.md` says. A test that is
  extra evidence in the sense of 6.7 says so in its docstring and names the criterion it
  supports.
- **The guard.** `tests/conformance` gets a guard like `loopback_only` of
  `tests/compat/conftest.py`: any name resolution for a host other than loopback fails the
  test.
- **`tests/compat/conftest.py`.** Its `server` fixture, its `loopback_only` guard and the
  existing tests stay as they are (AC-31). The fixtures for the seeded inputs are additions.
- **Comparing.** Prices and quantities are compared as `Decimal`, and as strings where a
  criterion says "string for string". Bodies are compared as bytes only for AC-13, AC-26,
  AC-27, AC-28 and AC-44.

---

## 7. Where the change goes

File and target names in 7.1 to 7.3 are binding where a test label, a build rule or a
document refers to them. Function and type names are a sketch.

### 7.1 Modules and interfaces

| File | New or changed | Contents |
|---|---|---|
| `src/common/config.hpp`, `config.cpp` | changed | `struct SeededBooksConfig { std::uint64_t seed; std::uint64_t last_update_id; };` and `std::optional<SeededBooksConfig> seeded_books` in `Config`. `parse_config` accepts the top-level key `seeded_books` and applies the rules of 6.3, including the bound on `tick_size` and `step_size` when the key is present. |
| `src/api/seed_orders.hpp`, `.cpp` | new | The procedure of 6.4 as a pure function, for example `std::vector<engine::Order> seed_orders(std::uint64_t seed, std::size_t symbol_index, Price tick_size, Quantity step_size)`: the orders of one symbol in the order they are to be added. No I/O, no clock, no call to `OrderBook`. |
| `src/api/books.hpp`, `.cpp` | new | `struct Books`: the configured symbol names; one `engine::OrderBook` per symbol when the config has `seeded_books`, none otherwise; the `lastUpdateId` constant when it has. `Books make_books(const Config&)`: for each symbol, constructs the book in place, feeds it `seed_orders(...)` through `add()`, checks each answer (6.4), then calls `depth(1)` once and discards the result, so that a server that listens can also read. A small pure helper says whether a list of events is exactly one `OrderAccepted` for a given id. |
| `src/api/rest/depth.hpp`, `.cpp` | new | Pure functions: reading the query string (5.1), the `limit` rule (5.2), the 200 body from an `engine::DepthSnapshot` and a `lastUpdateId` (section 3), the error body from a code and a message. |
| `src/api/rest/router.hpp`, `router.cpp` | changed | A second constructor `Router(const Clock&, const Books&)`; the existing `explicit Router(const Clock&)` stays and means "no symbol, no book". A route `GET /api/v3/depth` and a private handler that applies 4.2. The handler holds the books as `const` and calls nothing of the engine but `depth()`. |
| `src/main.cpp` | changed | Wiring only: `make_books(config)` after the config is loaded and before the `HttpServer` is constructed; the books are passed to the router. An exception from `make_books` reaches the existing `catch`, which logs it and returns 1. The start-up messages change (7.5). |
| `config/fauxchange.seeded.example.jsonc` | new | Start-up input A on port 8080 (6.2), with a header comment that gives the command of AC-37 and says what the server does with this file today. |
| `config/fauxchange.example.jsonc` | unchanged | It carries no seed, by the owner's decision on Q-3. |

Three constraints on `Books` and `make_books`, all from the fact that `OrderBook` has no data
members yet and the owner has not chosen them:

- An `OrderBook` is default-constructed in place and never copied or moved (for example
  `std::map<std::string, engine::OrderBook>::try_emplace(name)`).
- The vector of seed orders is a local of the filling loop. It is gone before the server
  listens. No object that outlives start-up holds an order or a level, except the books.
- The books are complete before `make_books` returns, and nothing changes them afterwards.

What the server does if `depth()` throws while a request is being served is not defined by
this ticket. The one known case, `NotImplemented`, cannot occur on a server that listens,
because of the call at start-up. Any other exception behaves as a handler exception does
today.

### 7.2 Build targets

| Target | Links, after the change |
|---|---|
| `fauxchange_common` | unchanged |
| `fauxchange_engine` | unchanged: `PUBLIC fauxchange_common`, `PRIVATE fauxchange_warnings`. Nothing else, as rule 3 requires. No source file is added to it. |
| `fauxchange_api` | `PUBLIC fauxchange_common fauxchange_engine Boost::headers Threads::Threads`, `PRIVATE fauxchange_warnings nlohmann_json::nlohmann_json`. New sources: `api/books.cpp`, `api/seed_orders.cpp`, `api/rest/depth.cpp`. |
| `fauxchange` (the server binary) | Its link line stays `PRIVATE fauxchange_warnings fauxchange_api spdlog::spdlog`. Through `fauxchange_api` it now links `fauxchange_engine` and `fauxchange_common`. |
| `unit_tests` | Already links all of these. New sources in 7.3. |
| `bench`, `viewer`, `capture`, the feed and viewer libraries | unchanged |

The dependency runs one way: the API layer includes engine headers, the engine includes
nothing of the API layer. No third-party dependency is added.

### 7.3 Unit tests: where they are, how they are labeled, which pass today

`tests/unit/CMakeLists.txt` registers every test case whose tags include `[engine]` under the
CTest label `engine`, and leaves it out of the label `unit`. That rule is not changed. A unit
test of this ticket that calls `OrderBook::add()` or `OrderBook::depth()`, directly or through
`make_books` or the router, carries the tag `[engine]` and so lands in the label `engine`:
outside `ctest -LE "engine|feedspec"`, inside `ctest -L engine` and the CI step that is
allowed to fail. This is what `docs/PLAN.md` records for the `[feed_driver][feedspec]` tests
under "Written, never run". Every test case of this ticket also carries `[depth]`.

| File (all new except the first) | Tags | Covers | Today |
|---|---|---|---|
| `tests/unit/common/test_config.cpp` (cases added) | `[common][config][depth]` | `seeded_books`: accepted forms, every error of 5.5 that the loader raises, the field named in each message; `config/fauxchange.seeded.example.jsonc` loads and is input A | pass |
| `tests/unit/api/test_seed_orders.cpp` | `[depth][seed]` | The procedure against every row of 6.5; the counts; P1 to P4, P7 and P9 over whole sides; the order numbering, accounts, sides, type and time in force of 6.4; the helper that judges an event list | pass |
| `tests/unit/api/test_depth.cpp` | `[rest][depth]` | The query-string rules of 5.1; the `limit` rule of 5.2; both bodies, byte for byte; through the router with books that hold none: E-1 to E-6, the order of checks of 4.2, E-7 for the other methods; the one-argument router | pass |
| `tests/unit/api/test_depth_seeded.cpp` | `[rest][depth][engine]` | `make_books` for inputs A and B; through the router: AC-10, AC-11, AC-12, AC-13, AC-23, AC-26, AC-27, AC-43, AC-44; a second `make_books` from the same config gives the same `depth()` | **wait**: each fails on `NotImplemented` from `OrderBook::add` |

Rules for these tests:

- Every test case in `test_depth_seeded.cpp` carries `[engine]`. No test case in the other
  three files calls a method of `OrderBook` or builds books from a config that has both
  `seeded_books` and a symbol.
- A waiting test fails on the owner's `NotImplemented` and on nothing else. None is skipped,
  marked as an expected failure, or made to pass by other means. No test asserts that
  `NotImplemented` is thrown.
- The test of the 200 body in `test_depth.cpp` passes a literal `engine::DepthSnapshot` to
  the formatting function. That literal is test input for one pure function. It is the only
  place a snapshot is made outside the engine, and it is not in the product.
- Commands: `./build/bin/unit_tests "[depth]~[engine]"` runs what passes today,
  `./build/bin/unit_tests "[depth][engine]"` what waits.
- `tests/unit/CMakeLists.txt`: the three new files are added to `unit_tests`, with a comment
  on the waiting one like the comments on the engine and feed specification. The
  `catch_discover_tests` lines stay as they are.
- No file under `tests/unit/engine` or `tests/unit/feed` is touched.

### 7.4 The architecture rules

| Rule (`CLAUDE.md`) | In this change |
|---|---|
| 1 Deterministic | The seed orders are a pure function of the config. The books are filled in a fixed order on the one thread. |
| 2 No clock in the engine | Seeding reads no clock. |
| 3 I/O at the edges | Nothing is added to `fauxchange_engine`, and its link line is untouched. HTTP, JSON and the config stay in `fauxchange_api`, `fauxchange_common` and `main.cpp`. |
| 4 One sequenced event log | **Decided by the owner: section 9, OQ-1, Reading 1.** No log exists, and the rule binds once it does. Until then the seed is an ordered list of `add()` commands produced in one place and applied before the server listens, and it does not pass through a log because there is none. `docs/DESIGN.md` says so (7.5). When the owner builds the log, seeding has to be routed through it. Nothing in this ticket builds a log. |
| 5 Fixed point | Integers from the config to the response (section 3). |
| 6 State hash | Not used and not touched. |
| 7 Checked API facts | Section 1. Every `UNVERIFIED` of section 10 goes into a comment at the code and into `docs/COMPATIBILITY.md` (7.5). |
| 8 to 13 | The feed and the viewer are not touched. No host is named in code. |

### 7.5 Documentation, and who writes it

`qa` owns `tests/conformance`, its README included, and the new tests under `tests/compat`.
`backend-dev` owns every other file below. Neither edits `CLAUDE.md`: its "Current state"
paragraph is not rewritten (Q-2), and the rest of it is still true after the change.

**`docs/PLAN.md`** (`backend-dev`)

- *The note of AC-40.* Placed in the section "Phase 2 — REST API", directly after the list of
  work items and before "Done when". This text, word for word, and nothing added to it:

  > **Exception to the order of work (owner, 2026-12-27).** `GET /api/v3/depth` was taken
  > ahead of its place in Phase 2 as a one-off exception, decided by the owner on 2026-12-27.
  > Why: the owner chose this goal as the first ticket to run through the ticket workflow.
  > The owner's request for this work asks to "run one ticket through it" and names this goal
  > under "FIRST TICKET". The order of work is otherwise unchanged, and no other item of
  > Phases 1 to 6 is opened by it. The endpoint depends on `OrderBook::add()` for orders that
  > do not cross and on `OrderBook::depth()`, which the owner writes.

- *The "Order of work" paragraph and the Phase V list* stay as they are (Q-2, option B not
  chosen). The box for the public endpoints in Phase 2 is not ticked.
- *Phase 2, "Findings (from the Phase 0 docs check; act on them here)".* The existing entry
  "`GET /api/v3/depth`: default limit 100, maximum 7500 (raised on 2026-11-24)." stays. New
  entries under a heading of their own for this ticket, separate from the note above,
  saying: the docs were read again on 2026-12-27 at commit `0bdd70b` and nothing this
  endpoint uses had changed since `bbc11e7`; the depth handler, the config key and the seeding are written; they
  cannot run until `OrderBook::add()` and `OrderBook::depth()` exist, and until then a server
  whose config has `seeded_books` does not start; which unit tests wait (`[depth][engine]`,
  in the label `engine`) and which black-box tests wait (`waits_for_engine`); the behaviors
  that are `UNVERIFIED`, by reference to `docs/COMPATIBILITY.md`. No measured result.
- *AC-45.* Three passages name the Testnet scripts as what `tests/conformance` is for: the
  Phase 0 finding ("This affects the conformance scripts in Phase 2"), the Phase 2 work item
  ("`tests/conformance`: scripts that send the same request to the Spot Testnet ..."), and
  the Phase 2 "Done when" and finding that speak of "conformance diffs" and "conformance
  scripts". After the change they say the four things listed under "What AC-45 requires"
  below. What they record about the Testnet (HTTP 451 from the development machine, no way
  around the block, the owner's decision) stays.

**`docs/DESIGN.md`** (`backend-dev`)

- The opening list of what is built ("two REST endpoints (Phase 0)"): add the depth handler
  and say that it waits for the owner's two methods.
- The table "How each rule is enforced today", row 4: say that the rule binds once the event
  log exists; that until then the seeded books are filled at start-up, before the server
  listens, by a fixed, ordered list of `add()` calls that passes through no log, because none
  exists; and that seeding has to be routed through the log when the owner builds it. The
  row names this as the owner's decision for ticket 0001-depth. This is the owner's answer
  to OQ-1 (section 9), and the row says nothing beyond it.
- "Repository layout": the line for `tests/conformance/` (AC-45); `src/api/` now also holds
  the seeding and the books.
- The link-line diagram: `fauxchange_api ──> fauxchange_engine ──> fauxchange_common`.
- The sentence "The server binary does not link the engine yet. That wiring arrives with the
  order endpoints in Phase 2.": replace it with what is true: it links the engine through
  `fauxchange_api`, for the depth endpoint; the order endpoints are still Phase 2.
- "Data flow", "Built today": the router now reads the books as well as the clock.
- "Testing": the row "Conformance (Phase 2)" (AC-45); the row for the engine specification
  now also holds this ticket's waiting tests; a row for the black-box tests with the command
  of 6.8.
- "Open decisions", item 7: it stays open. One sentence may be added: until then
  `GET /api/v3/depth` reports a constant from the config.

**`docs/COMPATIBILITY.md`** (`backend-dev`)

- "Docs baseline": the facts of this endpoint were checked on 2026-12-27 at commit `0bdd70b`
  (2026-12-23).
- "Status values": a third value, for example `waiting`: implemented, but it needs
  owner-written code that does not exist yet, so the behavior cannot be observed.
- "Client libraries tested": a line saying that ccxt's unified `fetch_order_book` is not
  supported yet, because in the pinned version (4.5.97) it first loads the markets, which
  requests `GET /api/v3/exchangeInfo`, an endpoint fauxchange does not have; and that the
  ccxt test of this endpoint (AC-32) goes through ccxt's endpoint method `public_get_depth`
  (section 9, OQ-2). It is stated as a fact about that version, from reading the library's
  source (L-1). It carries no measured result and, while AC-32 waits, does not call the
  call working.
- "REST endpoints", the row `GET /api/v3/depth`: that status; notes saying: default limit
  100, maximum 7500, a larger value is answered as 7500; parameters `symbol` and `limit`,
  `symbolStatus` ignored; serves the books of `seeded_books` only; without that key answers
  -1112 for a configured symbol; with it the server does not start until `OrderBook::add()`
  and `OrderBook::depth()` exist; taken ahead of its phase (ticket 0001-depth).
- "Error codes": the rows -1102, -1112 and -1121 get the message as sent, "400, UNVERIFIED"
  as HTTP status, and "returned by `GET /api/v3/depth`"; new rows for -1101, -1105 and -1130
  in the same form. The row -1112 is "undecided" today: after the change it is decided for
  this endpoint and still undecided for a MARKET order (item 4 under "Unverified"). -1100
  stays "planned"; this endpoint never returns it. The opening sentence "Planned for Phase
  2." is no longer true of the six codes this endpoint returns. The paragraph above the
  table names the Testnet comparison where it now says "conformance scripts" (AC-45).
- "Verified behavior": the rows of 1.3 whose standing is "documented", each with its page
  and section.
- "Unverified": one new item for each of U-1 to U-18, each naming the code it is marked at,
  appended after item 13 so that no existing number changes. U-11 is the case of item 5
  ("HTTP status per error code") for this endpoint: item 5 points to it. Item 4 (`-1112` and
  a MARKET order) gets a pointer to the new item for U-17. The sentence that says which
  items "are about the service as a whole" is brought up to date.
- "Conformance testing" (AC-45): rewritten as below.
- "Deliberate differences": `symbolStatus` is not implemented and is ignored; a configured
  symbol can be without a book, a state the real exchange does not have.

**`docs/DECISIONS.md`** (`backend-dev`)

- A new section for this ticket with one entry: the behaviors of `GET /api/v3/depth` that the
  official docs do not settle were chosen in `tickets/0001-depth/design.md`, section 10, in
  the spec the owner approved, and are listed under "Unverified" in `docs/COMPATIBILITY.md`.

**`README.md`** (`backend-dev`)

- "Planned: a local mock exchange", the paragraph that begins "What exists of it today is a
  server skeleton": say that the server also has a `GET /api/v3/depth` handler; that it
  serves books built from the `seeded_books` key; the command of AC-37; that this command
  exits with an error until the owner's `OrderBook::add()` and `OrderBook::depth()` exist;
  that without the key the endpoint answers -1112 for a configured symbol. The sentence
  "There is no matching engine, no orders, no balances, and no market data." stays true and
  stays.
- The test commands: add the black-box command of 6.8 and say that the tests marked
  `waits_for_engine` fail until then.

**`src/main.cpp`, start-up messages** (`backend-dev`)

- The warning "early scaffold: only GET /api/v3/ping and GET /api/v3/time are implemented"
  becomes untrue. After the change the start-up output names the three `GET` endpoints;
  without `seeded_books` it says that the server holds no order book; with it, how many
  books were built, the seed and the `lastUpdateId`. The wording is free. No test reads it.

**Comments in code** (`backend-dev`)

- Each behavior of section 10 is marked `UNVERIFIED` in a comment where it is implemented,
  with its U-number.

**`tests/conformance/README.md`** (`qa`)

- Rewritten for AC-45, as below; with the commands of 6.8, the two markers, and the
  statement that the tests marked `waits_for_engine` fail until the owner's two methods
  exist.

**`tests/compat/README.md`**: no change is required. If one becomes necessary it is `qa`'s,
since `backend-dev` may not edit under `tests/compat`.

**What AC-45 requires** of `tests/conformance/README.md` and of the named passages in
`docs/PLAN.md`, `docs/DESIGN.md` and `docs/COMPATIBILITY.md`. Each says:

1. `tests/conformance` is the place of the offline, automated black-box tests, written from a
   ticket and its spec, this ticket's among them.
2. The comparison against the Spot Testnet is separate work.
3. That comparison is run by hand and is not written yet.
4. It gets a subdirectory of its own when it is written. No subdirectory is created or named
   now.

What those documents record about the Testnet stays as it is.

---

## 8. Owner-written code

The ticket records the owner's decision on exactly this point (Q-1, option A), and this
design follows it to the letter.

**What the design depends on.** Three things of `src/engine`, all existing interface, all
specified by the `[book]` tests in `tests/unit/engine/test_resting_orders.cpp`:

1. An `OrderBook` can be default-constructed.
2. `add()` of a GTC limit order that does not cross, with a positive price, a positive
   quantity and an id not used before in that book, returns exactly `OrderAccepted` for it
   and rests it.
3. `depth(n)` returns up to `n` levels per side, best first, quantities summed per price.

It also uses the value types of `engine/types.hpp` and `engine/events.hpp` as they are.

**What the design does not do.**

- It edits no file under `src/engine`, `src/replay`, `src/feed/book_sync` or
  `src/feed/verifier`, and asks no agent to.
- It adds no method, member or type to the engine and changes no signature.
- It contains no stand-in. There is no table, list or cache of levels outside `OrderBook`;
  the API layer does not sort, cut, sum or pad levels; there is no fallback for a missing
  method; no unit test puts a fake book behind the router.
- It does not use `cancel()`, `best_bid()`, `best_ask()` or `state_hash()`, and no matching:
  no seed order crosses.
- It does not rest on any point `src/engine/order_book.hpp` lists as "not specified yet". No
  seed order can trade, so the self-trade rule plays no part; every seed order has its own
  account, as in the engine's own tests. Prices and quantities are whole multiples of the
  symbol's tick and step size.

**One thing for the owner to know.** If the validation the owner later writes into `add()`
refuses orders of this shape (for example because an account must exist), a seeded server
stops at start-up with an error that names the order. The design does not work around that.
Which account a seed order carries touches a point the header lists as not specified yet,
so it was put to the owner as OQ-3 and is decided: every seed order has an account of its
own (section 9).

**What waits for the owner's code.**

- Behavior: a server whose config has `seeded_books` and at least one symbol does not start
  (6.1). So every 200 response of this endpoint waits.
- Criteria: the first group of the ticket's table, and the "criterion proper" of AC-13 to
  AC-17, AC-21 and AC-44, as 6.7 lists them.
- Unit tests: every test case in `tests/unit/api/test_depth_seeded.cpp` (7.3).
- Black-box tests: every test marked `waits_for_engine` (6.8).

They fail on the owner's `NotImplemented` and on nothing else, and they are neither skipped
nor weakened.

**Not covered by Q-1 A, and therefore put to the owner.** How seeding stands with
architecture rule 4 (OQ-1), and which account the seed orders belong to (OQ-3). The owner
decided both, each as Reading 1. Section 9 has the readings and the answers.

---

## 9. Questions put to the owner, and the owner's answers

No question is open. Each of the three below could be read in more than one way, and the
choice was the owner's. The questions and all their readings are kept as the record of what
was asked. The owner's answer follows each.

**How the answers were given.** The orchestrator recommended Reading 1 for each question and
asked the owner: "Do you approve the spec with my three recommended answers, so that I have
the architect record them, commit the spec to ticket/0001-depth, and start backend-dev and
qa?" The owner's words in reply: "yes i approve" (2026-12-28, 02:38 UTC; the evening of
2026-12-27 where the owner is). The text given under each answer is the recommended answer
as the owner read it, passed on by the orchestrator.

### OQ-1. Seeding and architecture rule 4

Rule 4: "Every state-changing command goes through one sequenced event log." No log exists
(`docs/DESIGN.md`: "Not built yet (Phase 1/2)"), and `docs/DESIGN.md` says of the rules that
"a change that breaks one needs the rule changed here first, with a reason". Seeding is the
first product code that changes the state of an engine object. The ticket says: "If the
design cannot meet it without building that log, that is a question for the owner and not
work this ticket adds." It cannot: without a log there is nothing to go through.

- **Reading 1. The rule binds once the log exists.** Until then the seed is applied directly:
  an ordered list of `add()` commands, produced by one pure function and applied before the
  server listens, in a form the log can take over unchanged when it is built. `docs/DESIGN.md`
  records this next to rule 4. It means: the ticket can be built as specified; the first
  state change in the server is made outside a log, on record.
- **Reading 2. The rule binds now.** Seeding may not call `add()` until commands pass through
  a sequenced log. It means: the log, or the part of it seeding needs, is built first. That
  is Phase 1 or Phase 2 work the ticket excludes, so the endpoint cannot hold a seeded book
  in this ticket, and every criterion that needs one waits for more than the owner's two
  methods.
- **Reading 3. The owner changes the rule.** For example: the books' contents at start-up are
  initial state, not commands, and the log begins after them. It means: `docs/DESIGN.md` and
  `CLAUDE.md` are reworded by or for the owner first; the design then stands as written.

**Answer (owner, 2026-12-28, 02:38 UTC; 2026-12-27 where the owner is): Reading 1.** The
owner's words: "yes i approve", to this recommended answer: rule 4 binds once the event log
exists. Until then the seed is an ordered list of `add()` calls applied before the server
listens, and `docs/DESIGN.md` says so. Stated cost: when the owner builds the log, seeding
has to be routed through it.

Sections 6.4 ("How the book is filled"), 7.1 and 7.4 were written for Reading 1 and stand as
written. 7.5 gives what `docs/DESIGN.md` says. Readings 2 and 3 were not chosen: this ticket
builds no log, and the text of rule 4 is not changed.

### OQ-2. AC-32: which ccxt call is "its own order-book call"

AC-32: "ccxt, at the version pinned ... and with only its base URL changed, asked through its
own order-book call for `S` with a limit of `N`, returns without raising, and its bids and
asks equal, as numbers, the first `N` levels".

- **Reading 1. The endpoint method.** `exchange.public_get_depth({"symbol": "BTCUSDT",
  "limit": N})`, on a `ccxt.binance` whose `urls["api"]` hosts were replaced as the existing
  fixture does. This is how the existing tests call `ping` and `time`
  (`public_get_ping()`, `public_get_time()`). It sends `GET /api/v3/depth` and nothing else
  and returns the parsed JSON object. Expected under input A: no exception; `lastUpdateId`
  equal to 730214; `bids` and `asks`, each string converted to `Decimal`, equal to the first
  N levels of each side of BTCUSDT. Checked for N = 5 and N = 1000. It means: AC-32 can be
  met by this ticket, once the owner's two methods exist.
- **Reading 2. The unified method.** `exchange.fetch_order_book("BTC/USDT", N)`. In ccxt
  4.5.97 this method first loads the markets when none are loaded, and loading them requests
  `GET /api/v3/exchangeInfo` and, with the default options, the exchange-information
  endpoints of the two futures APIs as well (L-1: `fetch_order_book` calls `load_markets()`
  and then `self.market(symbol)`; `fetch_markets` uses the types `spot`, `linear` and
  `inverse`). fauxchange answers 404 to all three: `exchangeInfo` is outside this ticket
  (ticket, section 4) and futures are outside the project (`docs/PLAN.md`, "Non-goals"). It
  means one of two things, and that too is the owner's choice:
  - **2a.** The test hands ccxt its markets itself and limits the market types to `spot`.
    That is more than changing the base URL, so by `tests/compat/README.md` it is an
    incompatibility to be listed in `docs/COMPATIBILITY.md`, and AC-32's words "with only its
    base URL changed" are not met as written.
  - **2b.** AC-32 waits for a ticket that adds `GET /api/v3/exchangeInfo`, and is reported as
    not met by this one.

**Answer (owner, 2026-12-28, 02:38 UTC; 2026-12-27 where the owner is): Reading 1.** The
owner's words: "yes i approve", to this recommended answer: AC-32 means the endpoint method,
`exchange.public_get_depth({...})`, in the style of the existing ping and time tests. Stated
cost: ccxt's `fetch_order_book` first requests `exchangeInfo`, which does not exist here, so
it stays unsupported until a later ticket.

AC-32 is specified in full in section 2, and `qa` writes its test. Reading 2 was not chosen,
in either form: no test hands ccxt its markets, and `docs/COMPATIBILITY.md` says that the
unified `fetch_order_book` is not supported yet (7.5). AC-33 is not affected: python-binance's
`get_order_book` sends the one request.

### OQ-3. Which account the seed orders belong to

`engine::Order` has an `account` member, and `src/engine/order_book.hpp` lists order
validation, the `RejectReason` values, self-trade handling and balances as "not specified
yet". Seeding has to put some account on each order. No seed order can trade, so the design
exercises none of those rules, but which accounts `add()` accepts is the owner's to decide.

- **Reading 1. Every seed order has an account of its own**, `account = n`, as the helper
  `limit()` in `tests/unit/engine/support.hpp` gives the orders of the engine's own tests.
  No account has to exist in the config. It means: seeding succeeds exactly when orders of
  the kind the `[book]` tests add are accepted. If the owner's validation later requires an
  account to exist or to hold a balance, a seeded server stops at start-up and the question
  comes back.
- **Reading 2. One reserved account owns every seed order.** It means: an account number is
  set aside for a purpose the engine does not know of, and bids and asks of one account rest
  in the same book, which meets the self-trade rule once orders can be placed.
- **Reading 3. The seed orders belong to accounts from the config.** It means: a seeded
  config has to carry accounts, and how an `AccountId` relates to a configured account and
  what its balances must cover is not specified yet.

**Answer (owner, 2026-12-28, 02:38 UTC; 2026-12-27 where the owner is): Reading 1.** The
owner's words: "yes i approve", to this recommended answer: each seed order has its own
account (`account = n`), as `tests/unit/engine/support.hpp` does. Stated cost: if validation
the owner writes later requires real accounts, a seeded server stops at start-up with an
error and the question comes back.

The line `account = n` in 6.4 was written for Reading 1 and stands as written. Readings 2
and 3 were not chosen. Nothing visible over HTTP depends on the account.

---

## 10. UNVERIFIED

Every statement about the real API that the official docs, as read on 2026-12-27, do not
settle, with what fauxchange does and why. Each goes into `docs/COMPATIBILITY.md` under
"Unverified" and into a comment at the code (7.5). By the owner's decision on Q-7 nothing was
recorded to settle any of them.

| # | Not settled by the docs | What fauxchange does | Why | Criteria |
|---|---|---|---|---|
| U-1 | Whether the 200 body can have members besides `lastUpdateId`, `bids`, `asks`. The docs' example has these three. | Exactly these three. | The example is all there is. | AC-2 |
| U-2 | How many digits follow the point in a price or a quantity. The examples of this endpoint show eight; no rule is stated. | Always exactly eight. | It matches the examples and is what `format_decimal` already does. | AC-5 |
| U-3 | The order of `bids` and of `asks`. Shown in an example of the WebSocket API's `depth` request; stated nowhere. | Bids from the highest price down, asks from the lowest up: the order `depth()` returns. | The ticket fixes it (AC-7, AC-8), and it is what the example shows. | AC-7, AC-8 |
| U-4 | The smallest `limit`. The weight table begins at 1; no sentence says so. | 1. | The table, and the changelog's example of `limit=3`. | AC-11 |
| U-5 | A `limit` too large for an integer type. The docs say "If limit > 7500, only 7500 entries will be returned." and also define `-1018 PARAM_OVERFLOW`, without saying which request returns it. | Any all-digit value above 7500, however long, is answered as 7500. | The sentence about values above 7500 names no upper end. One rule for every value above the maximum. | AC-13 |
| U-6 | `limit` of 0, a negative number, text, or a decimal. | 400, -1130, "Data sent for parameter 'limit' is not valid." | `-1130 INVALID_PARAMETER` is the docs' general code for a bad value, and its text needs nothing the docs do not give. `-1100` was not used: its text with a placeholder needs a "legal range" that no page gives. | AC-14, AC-15, AC-16 |
| U-7 | An empty `limit`. | 400, -1105, "Parameter 'limit' was empty." | The docs have a code that says exactly this. Treating it as not sent would hide a client's mistake. | AC-17 |
| U-8 | What this endpoint returns when `symbol` is not sent or is empty: the code, which of the two messages of `-1102`, and whether the name stands in apostrophes. The changelog shows the filled-in message, with apostrophes, for two other `GET` requests in 2022, and without them in a prose quotation of an older message in 2023. For an empty value `-1105` exists as well. | 400, -1102, "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed.", for both. | The message is the one `errors.md` gives, filled in as the changelog shows it. Its own words cover "not sent" and "empty". | AC-18, AC-19, AC-25 |
| U-9 | That this endpoint answers -1121 for a symbol the exchange does not list. Documented as the sample error and for `exchangeInfo`; not said of this endpoint. | 400, -1121, "Invalid symbol." | It is the docs' own sample of an error. | AC-20 |
| U-10 | A listed symbol in lower case, and a symbol with characters other than letters and digits. `-1100 ILLEGAL_CHARS` exists; no page gives the legal characters of `symbol`. | 400, -1121, the same as U-9. The endpoint never returns -1100, and a lower-case spelling is never accepted as the symbol. | Each such value is, whatever else it is, not a symbol the server lists, and -1121 says that with a documented text. Returning -1100 would mean inventing the set of legal characters. Accepting lower case would let a bot pass here that may fail elsewhere. | AC-21, AC-22 |
| U-11 | The HTTP status that goes with each error code. The docs say 4XX. | 400 for -1101, -1102, -1105, -1112, -1121 and -1130. | 400 is the status the docs show where they show one for a failed request (the cancelReplace table; the WebSocket API's "400 – your request failed"). | AC-14 to AC-22, AC-24, AC-25, AC-42 |
| U-12 | The `Content-Type` of a 200 response and of an error response of this endpoint, and whether an error body can have members besides `code` and `msg`. | `application/json;charset=UTF-8` for both; exactly `code` and `msg`. Compact JSON, members in the docs' order. | AC-1 fixes the header for the 200 response, and AC-24 asks the same of an error response. The existing row for that value under "Verified behavior" in `docs/COMPATIBILITY.md` rests on live `ping` and `time` responses; by Q-7 it is not evidence for this endpoint, and nothing was recorded to check it. The two members are what the docs' sample shows. | AC-1, AC-24 |
| U-13 | Which error is returned when a request is wrong in more than one way. | The order of 4.2. | First what the request alone shows, parameters in the order of the docs' table; then what depends on the server's state. | AC-25 |
| U-14 | What the API does with a parameter it does not know; whether parameter names are case-sensitive; how the query string is decoded. `-1101`, `-1103` and `-1104` exist. | Unknown names are ignored. Names are case-sensitive. Decoding as in 5.1. `symbolStatus`, which the docs do define, is not implemented and is ignored like an unknown name. | A client library may add parameters; ignoring them keeps it working. `symbolStatus` is outside the ticket's scope; ignoring it is listed as a deliberate difference. | none directly; 5.1 |
| U-15 | A parameter sent twice. The text "Duplicate values for a parameter detected." is in `errors.md` under -1101; nothing says which request returns it. | 400, -1101, that text, when `symbol` or `limit` occurs twice. | The docs have a message for exactly this. Picking the first or the last value silently would be a guess that hides a client's mistake. | none directly; 5.1 |
| U-16 | The type and range of `lastUpdateId`. The examples show bare numbers, the largest 2731179239. | A JSON integer from the config, from 1 to 9007199254740991. | Every JSON reader represents that range exactly. Its meaning stays open (Q-5; `docs/DESIGN.md`, open decision 7). | AC-3 |
| U-17 | What `GET /api/v3/depth` answers for a listed symbol whose book holds nothing. `-1112 NO_DEPTH`, "No orders on book for symbol.", exists; nothing says which request returns it. | For a configured symbol on a server without `seeded_books`: 400, -1112, that text. | Of what the docs offer, this text describes the state. -1121 would call a configured symbol invalid. A 200 response with two empty arrays is shown nowhere in the docs, would need a `lastUpdateId` the server does not have without the key, and would have the API layer answer in the engine's place. The state is fauxchange's own: on the real exchange a listed symbol has a book. | AC-42 |
| U-18 | How a `limit` written with leading zeros is read, such as `007` or `0100`. The docs give the type of `limit` as INT, with its default and maximum (F-4). The sections listed in 1.1 say nothing about the written form of an INT parameter; no separate search for this point was made. | It is read in base ten, and leading zeros do not change the value: `007` is 7 and `0100` is 100. The value then falls under the rule for that value, so `00` and `000` are zero (E-4, U-6). | A string of ASCII digits has one value in base ten, and reading it so needs no rule the docs do not give. Refusing it would mean inventing a rule about the written form. Reading it in another base would change the value without telling the client. | none directly; 5.2 |

Kept as it is and not settled here: what the real API answers to another method on this path
(`docs/COMPATIBILITY.md`, "Unverified", item 2; AC-30).

**Requests whose recorded answers would settle these.** None is recorded for this ticket
(Q-7), and no host is proposed. Listed so that the owner knows what would settle what, should
recording ever be decided: `GET /api/v3/depth` with no parameter (U-8, U-11, U-12);
`symbol=` (U-8); `symbol=NOSUCHPAIR` (U-9); a listed symbol in lower case, `symbol=BTC-USDT`
and `symbol=BTC%2FUSDT` (U-10); with a listed symbol, `limit=0`, `-1`, `abc`, `1.5`, an empty
`limit`, `7501` and a 30-digit `limit` (U-5, U-6, U-7); with a listed symbol, `limit=007` and
`limit=0100` (U-18); no symbol with `limit=0` (U-13); a
listed symbol sent twice (U-15); a listed symbol with `foo=bar` (U-14); and the headers of a
200 response (U-12). U-17 cannot be settled this way.
