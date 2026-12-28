"""GET /api/v3/depth: the `symbol` parameter (AC-18 to AC-23, AC-42).

AC-18, AC-19, AC-20, AC-22 and AC-42 are observable on a server without a book (start-up
inputs N0 and N1 of `tickets/0001-depth/design.md`, section 6.2). Where a test also runs on
the seeded input A, that parameter carries `waits_for_engine`.
"""

from __future__ import annotations

import pytest

from depth_checks import (
    UNVERIFIED,
    WAITS,
    assert_error,
    assert_snapshot,
    depth,
    json_members,
    on_inputs,
)
from depth_spec import DEPTH_PATH, E2, E5, E6

ANY_INPUT = on_inputs("N0", "N1", "A")
WITH_SYMBOLS = on_inputs("N1", "A")


# --- AC-18, AC-19 ---------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("target", [DEPTH_PATH, DEPTH_PATH + "?limit=5"])
def test_ac18_no_symbol_gets_minus_1102(servers, input_name, target):
    """AC-18: `GET /api/v3/depth` and `GET /api/v3/depth?limit=5`: status 400, -1102.

    The message is "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed.",
    with U+0027 apostrophes. UNVERIFIED U-8 (the code and message), U-11 (the status).
    """
    response = servers[input_name].get(target)

    assert_error(response, E2)
    assert response.body.count(b"\x27") == 2, "the two apostrophes are U+0027"


@UNVERIFIED
@pytest.mark.parametrize("input_name", WITH_SYMBOLS)
def test_ac18_a_request_body_does_not_supply_the_symbol(servers, input_name):
    """AC-18 (design 5.4): "GET with a request body: the body is ignored".

    A `symbol` sent in a form-encoded body is not a query parameter, so the request has no
    symbol. UNVERIFIED U-8, U-11.
    """
    response = servers[input_name].request(
        "GET",
        DEPTH_PATH,
        body=b"symbol=BTCUSDT",
        headers={"Content-Type": "application/x-www-form-urlencoded"},
    )

    assert_error(response, E2)


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("query", ["symbol=", "symbol=&limit=5", "limit=5&symbol="])
def test_ac19_empty_symbol_gets_minus_1102(servers, input_name, query):
    """AC-19: `symbol=` gets the answer of AC-18.

    UNVERIFIED U-8 (for an empty value -1105 exists as well), U-11.
    """
    assert_error(servers[input_name].get(f"{DEPTH_PATH}?{query}"), E2)


# --- AC-20 ----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
def test_ac20_unknown_symbol_gets_minus_1121(servers, input_name):
    """AC-20: `symbol=NOSUCHPAIR`: status 400, -1121, "Invalid symbol."

    On any input, since no input configures that symbol. UNVERIFIED U-9, U-11.
    """
    assert_error(servers[input_name].get(depth("NOSUCHPAIR")), E5)


@UNVERIFIED
@pytest.mark.parametrize("input_name", WITH_SYMBOLS)
@pytest.mark.parametrize("symbol", ["BTC", "BTCUSDTX", "USDTBTC", "XBTCUSDT", "BTCUSDTBTCUSDT"])
def test_ac20_near_misses_of_a_configured_symbol_get_minus_1121(servers, input_name, symbol):
    """AC-20 (design 5.3): a prefix, an extension or a reordering of a configured symbol is unknown.

    `BTC`, `BTCUSDTX` and `USDTBTC` are the rows of design 5.3; the comparison is byte for
    byte with the configured symbols. UNVERIFIED U-9, U-11.
    """
    assert_error(servers[input_name].get(depth(symbol)), E5)


@UNVERIFIED
@pytest.mark.parametrize("limit", [None, "1", "5", "7500"])
def test_ac20_unknown_symbol_with_an_accepted_limit_gets_minus_1121(servers, limit):
    """AC-20: an accepted `limit` does not change the answer for an unknown symbol.

    On N1, where the unknown symbol is told apart from a configured one. UNVERIFIED U-9, U-11.
    """
    assert_error(servers["N1"].get(depth("NOSUCHPAIR", limit)), E5)


# --- AC-21 ----------------------------------------------------------------------------------


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("symbol", ["btcusdt", "ethusdt", "Btcusdt", "BTCusdt"])
def test_ac21_seeded_symbol_in_lower_case_is_an_error(servers, symbol):
    """AC-21: `symbol=btcusdt` on a seeded server is an error, not the upper-case response.

    Status 400, -1121, the body of AC-20. Also the mixed-case spellings of design 5.3.
    UNVERIFIED U-10, U-11.
    """
    assert_error(servers["A"].get(depth(symbol)), E5)


@UNVERIFIED
@pytest.mark.parametrize("symbol", ["btcusdt", "ethusdt", "Btcusdt", "BTCusdt"])
def test_ac21_extra_evidence_configured_symbol_in_lower_case_without_a_book(servers, symbol):
    """Extra evidence for AC-21, not the criterion (design 6.7): E-5 on N1.

    On N1 `BTCUSDT` is configured and gets E-6, so E-5 for `btcusdt` shows that the
    lower-case spelling is not taken for the configured symbol. UNVERIFIED U-10, U-11.
    """
    assert_error(servers["N1"].get(depth(symbol)), E5)


@UNVERIFIED
def test_ac21_extra_evidence_lower_case_with_a_limit_without_a_book(servers):
    """Extra evidence for AC-21 (design 4.2): `symbol=btcusdt&limit=5` on N1 gets E-5.

    UNVERIFIED U-10, U-11, U-13.
    """
    assert_error(servers["N1"].get(depth("btcusdt", "5")), E5)


# --- AC-22 ----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("symbol", ["BTC-USDT", "BTC%2FUSDT"])
def test_ac22_symbol_with_a_hyphen_or_a_slash_gets_minus_1121(servers, input_name, symbol):
    """AC-22: `symbol=BTC-USDT` and `symbol=BTC%2FUSDT` each get the answer of AC-20.

    fauxchange never returns -1100 from this endpoint. UNVERIFIED U-10, U-11.
    """
    assert_error(servers[input_name].get(depth(symbol)), E5)


@UNVERIFIED
@pytest.mark.parametrize("input_name", WITH_SYMBOLS)
@pytest.mark.parametrize(
    "symbol",
    [
        "BTC_USDT",
        "BTC.USDT",
        "BTC%2fUSDT",  # the slash again, with a lower-case hexadecimal digit
        "BTC%20USDT",  # a space
        "BTC%00USDT",  # a NUL byte
        "BTCUSDT%00",
        "BTC%C3%9CSDT",  # bytes that are not ASCII
        "%E2%82%BFTCUSDT",
    ],
)
def test_ac22_other_characters_in_a_symbol_get_minus_1121(servers, input_name, symbol):
    """AC-22 (design 5.3): an underscore, a point, a space, a NUL byte, bytes that are not ASCII.

    Each is a value that matches no configured symbol, and the answer is E-5, never -1100.
    UNVERIFIED U-10, U-11.
    """
    assert_error(servers[input_name].get(depth(symbol)), E5)


# --- AC-23 ----------------------------------------------------------------------------------


@WAITS
def test_ac23_each_seeded_symbol_gets_its_own_levels(servers):
    """AC-23: under A, `BTCUSDT` returns the levels of BTCUSDT and `ETHUSDT` those of ETHUSDT.

    The two answers differ in the number of levels, the best prices and the quantities.
    """
    btc = assert_snapshot(servers["A"].get(depth("BTCUSDT")), "A", "BTCUSDT", None)
    eth = assert_snapshot(servers["A"].get(depth("ETHUSDT")), "A", "ETHUSDT", None)

    assert (len(btc["bids"]), len(btc["asks"])) == (100, 100)
    assert (len(eth["bids"]), len(eth["asks"])) == (40, 25)
    assert btc["bids"][0] != eth["bids"][0]
    assert btc["asks"][0] != eth["asks"][0]
    assert btc["bids"] != eth["bids"]
    assert btc["asks"] != eth["asks"]


@WAITS
@pytest.mark.parametrize("limit", [1, 25, 7500])
def test_ac23_each_seeded_symbol_gets_its_own_levels_at_a_limit(servers, limit):
    """AC-23: the same at `limit=1`, at the maximum, and at `limit=25`.

    At `limit=25` the two answers have the same number of asks, so only the levels differ.
    """
    btc = assert_snapshot(servers["A"].get(depth("BTCUSDT", limit)), "A", "BTCUSDT", limit)
    eth = assert_snapshot(servers["A"].get(depth("ETHUSDT", limit)), "A", "ETHUSDT", limit)

    assert btc["bids"] != eth["bids"]
    assert btc["asks"] != eth["asks"]


# --- AC-42 ----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("symbol", ["BTCUSDT", "ETHUSDT"])
def test_ac42_configured_symbol_without_a_seed_gets_minus_1112(servers, symbol):
    """AC-42: on N1 (symbols, no seed) a configured symbol gets status 400 and -1112.

    The message is "No orders on book for symbol.". It is an error response as in AC-24, and
    its body carries no price level. UNVERIFIED U-17 (the code and message), U-11 (the
    status).
    """
    response = servers["N1"].get(depth(symbol))

    assert_error(response, E6)
    members = dict(json_members(response))
    assert "bids" not in members and "asks" not in members
    assert b"[" not in response.body, "the body carries no level"


@UNVERIFIED
def test_ac42_is_not_the_answer_for_an_unknown_symbol(servers):
    """AC-42: the answer for a configured symbol without a book is not the answer of AC-20.

    On one N1 server: `BTCUSDT`, which the server lists, gets -1112, and `NOSUCHPAIR`, which
    it does not, gets -1121. UNVERIFIED U-17, U-9, U-11.
    """
    configured = servers["N1"].get(depth("BTCUSDT"))
    unknown = servers["N1"].get(depth("NOSUCHPAIR"))

    assert_error(configured, E6)
    assert_error(unknown, E5)
    assert configured.body != unknown.body


@UNVERIFIED
@pytest.mark.parametrize("limit", ["1", "5", "100", "5000", "7500"])
def test_ac42_no_seed_no_book_whatever_the_accepted_limit(servers, limit):
    """AC-42: with an accepted `limit` the answer on N1 is still -1112, and still no level.

    UNVERIFIED U-17, U-11.
    """
    assert_error(servers["N1"].get(depth("BTCUSDT", limit)), E6)


@UNVERIFIED
def test_ac42_server_without_symbols_knows_no_symbol(servers):
    """AC-42 (design 5.5): on N0, which names no symbol, `BTCUSDT` is unknown and gets -1121.

    -1112 is for a symbol the server lists. N0 lists none, so every symbol gets E-5.
    UNVERIFIED U-9, U-17, U-11.
    """
    assert_error(servers["N0"].get(depth("BTCUSDT")), E5)
    assert_error(servers["N0"].get(depth("ETHUSDT")), E5)
