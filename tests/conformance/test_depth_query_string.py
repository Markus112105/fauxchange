"""GET /api/v3/depth: how the query string is read (design section 5.1).

Section 5.1 of `tickets/0001-depth/design.md` is fauxchange's own rule: the official docs say
only that parameters go in the query string, in any order (U-14). No acceptance criterion is
about the query string as such. Each test here is filed under the criterion whose answer it
expects, and says that it is a case of section 5.1.

A spelling that section 5.1 says is read "as `symbol=BTCUSDT`" is checked twice: on N1, where
that reading gets -1112 (AC-42) and any other reading gets -1102, -1121 or -1130; and on the
seeded input A, where it gets the snapshot of AC-10 (`waits_for_engine`).
"""

from __future__ import annotations

import pytest

from depth_checks import UNVERIFIED, WAITS, assert_error, assert_snapshot, on_inputs
from depth_spec import DEPTH_PATH, E1, E2, E5, E6

WITH_SYMBOLS = on_inputs("N1", "A")

# Query strings that section 5.1 says are read as `symbol=BTCUSDT`, with the limit they carry.
READ_AS_SYMBOL_BTCUSDT = [
    pytest.param("&&symbol=BTCUSDT&", None, id="empty-pieces-are-dropped"),
    pytest.param("symbol=BTCUSDT&", None, id="trailing-ampersand"),
    pytest.param("limit=5&symbol=BTCUSDT", 5, id="any-order"),
    pytest.param("symbol=%42TCUSDT", None, id="value-is-percent-decoded"),
    pytest.param("symbol=%42%54%43%55%53%44%54", None, id="value-is-percent-decoded-throughout"),
    pytest.param("%73ymbol=BTCUSDT", None, id="name-is-percent-decoded"),
    pytest.param("sy%6dbol=BTCUSDT", None, id="lower-case-hexadecimal-digit"),
    pytest.param("sy%6Dbol=BTCUSDT", None, id="upper-case-hexadecimal-digit"),
    pytest.param("symbol=BTCUSDT&limit=%35", 5, id="limit-is-percent-decoded"),
    pytest.param("symbol=BTCUSDT&%6Cimit=5", 5, id="limit-name-is-percent-decoded"),
    pytest.param("symbol=BTCUSDT&LIMIT=0", None, id="LIMIT-is-another-name"),
    pytest.param("symbol=BTCUSDT&Limit=abc", None, id="Limit-is-another-name"),
    pytest.param("symbol=BTCUSDT&Symbol=ETHUSDT", None, id="Symbol-is-another-name"),
    pytest.param("symbol=BTCUSDT&foo=bar", None, id="unknown-name"),
    pytest.param("symbol=BTCUSDT&foo=1&foo=2", None, id="unknown-name-twice"),
    pytest.param("symbol=BTCUSDT&foo", None, id="unknown-name-without-a-value"),
    pytest.param("symbol=BTCUSDT&symbolStatus=TRADING", None, id="symbolStatus-TRADING"),
    pytest.param("symbol=BTCUSDT&symbolStatus=HALT", None, id="symbolStatus-HALT"),
    pytest.param("symbol=BTCUSDT&symbolStatus=nonsense", None, id="symbolStatus-nonsense"),
    pytest.param("symbol=BTCUSDT&timestamp=1&signature=x", None, id="timestamp-and-signature"),
]

# Query strings that carry no parameter named `symbol` after decoding: E-2.
NO_SYMBOL_SENT = [
    pytest.param("?", id="question-mark-alone"),
    pytest.param("?&", id="only-an-empty-piece"),
    pytest.param("?symbol", id="name-without-equals"),
    pytest.param("?symbol%3DBTCUSDT", id="encoded-equals-is-part-of-the-name"),
    pytest.param("?Symbol=BTCUSDT", id="Symbol"),
    pytest.param("?SYMBOL=BTCUSDT", id="SYMBOL"),
    pytest.param("?symbols=BTCUSDT", id="symbols"),
    pytest.param("?foo=bar", id="only-an-unknown-name"),
    pytest.param("?symbolStatus=TRADING", id="only-symbolStatus"),
]

# Values of `symbol` that match no configured symbol once they are read: E-5.
MATCHES_NO_SYMBOL = [
    pytest.param("symbol=BTCUSDT%", id="lone-percent-stays"),
    pytest.param("symbol=BTC%2", id="percent-and-one-digit-stays"),
    pytest.param("symbol=BTCUSD%ZZ", id="percent-and-no-hexadecimal-digits-stays"),
    pytest.param("symbol=%20BTCUSDT", id="leading-space-is-not-trimmed"),
    pytest.param("symbol=BTCUSDT%20", id="trailing-space-is-not-trimmed"),
    pytest.param("symbol=BTC+USDT", id="plus-sign"),
    pytest.param("symbol=BTCUSDT+", id="trailing-plus-sign"),
    pytest.param("symbol=BTCUSDT=X", id="value-runs-to-the-end-of-the-piece"),
    pytest.param("symbol=%2542TCUSDT", id="decoded-once-only"),
]

# `symbol` or `limit` twice, counted on the decoded names: E-1.
SENT_TWICE = [
    pytest.param("symbol=BTCUSDT&%73ymbol=ETHUSDT", id="symbol-twice-after-decoding"),
    pytest.param("%73ymbol=BTCUSDT&sy%6Dbol=BTCUSDT", id="both-names-encoded"),
    pytest.param("symbol=BTCUSDT&limit=5&%6Cimit=5", id="limit-twice-after-decoding"),
    pytest.param("symbol=BTCUSDT&symbol", id="second-symbol-without-equals"),
]


@UNVERIFIED
@pytest.mark.parametrize("query, limit", READ_AS_SYMBOL_BTCUSDT)
def test_ac42_spellings_read_as_symbol_btcusdt_get_minus_1112_without_a_book(
    servers, query, limit
):
    """AC-42 (design 5.1): on N1 each of these is read as `symbol=BTCUSDT` and gets E-6.

    -1112 is the answer for the configured symbol only. A request read any other way would
    get -1102 (no symbol), -1121 (another symbol), -1130 (a bad limit) or -1101.
    UNVERIFIED U-14 (the reading), U-17, U-11.
    """
    assert_error(servers["N1"].get(f"{DEPTH_PATH}?{query}"), E6)


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("query, limit", READ_AS_SYMBOL_BTCUSDT)
def test_ac10_ac11_spellings_read_as_symbol_btcusdt_get_its_snapshot(servers, query, limit):
    """AC-10, AC-11 (design 5.1): on A each of these gets the answer of `symbol=BTCUSDT`.

    The first 100 levels of each side, or the first 5 where the query carries `limit=5`.
    Ignored parameters, `symbolStatus` included, change nothing. UNVERIFIED U-14.
    """
    assert_snapshot(servers["A"].get(f"{DEPTH_PATH}?{query}"), "A", "BTCUSDT", limit)


@UNVERIFIED
@pytest.mark.parametrize("input_name", WITH_SYMBOLS)
@pytest.mark.parametrize("query", NO_SYMBOL_SENT)
def test_ac18_query_strings_that_carry_no_symbol_get_minus_1102(servers, input_name, query):
    """AC-18 (design 5.1): a query string with no parameter named `symbol` gets E-2.

    Names are compared byte for byte after decoding, so `Symbol`, `SYMBOL` and
    `symbol=BTCUSDT` written with an encoded `=` are other names, and other names are ignored.
    UNVERIFIED U-14, U-8, U-11.
    """
    assert_error(servers[input_name].get(DEPTH_PATH + query), E2)


@UNVERIFIED
@pytest.mark.parametrize("input_name", WITH_SYMBOLS)
@pytest.mark.parametrize("query", MATCHES_NO_SYMBOL)
def test_ac20_values_that_match_no_configured_symbol_get_minus_1121(servers, input_name, query):
    """AC-20 (design 5.1): a value that is not a configured symbol, byte for byte, gets E-5.

    A `%` without two hexadecimal digits stays as it is, nothing is trimmed, a `+` matches
    under either reading of it, and the value is decoded once. UNVERIFIED U-14, U-9, U-10, U-11.
    """
    assert_error(servers[input_name].get(f"{DEPTH_PATH}?{query}"), E5)


@UNVERIFIED
@pytest.mark.parametrize("input_name", WITH_SYMBOLS)
@pytest.mark.parametrize("query", SENT_TWICE)
def test_ac24_duplicates_are_counted_on_the_decoded_names(servers, input_name, query):
    """AC-24 (E-1; design 5.1, rule 6): "Counting for E-1 is done on the decoded names."

    UNVERIFIED U-14, U-15, U-11.
    """
    assert_error(servers[input_name].get(f"{DEPTH_PATH}?{query}"), E1)


@UNVERIFIED
@pytest.mark.parametrize("input_name", on_inputs("N0", "N1", "A"))
def test_ac18_unknown_names_are_ignored_however_often_they_occur(servers, input_name):
    """AC-18 (design 5.1, rule 5): a repeated unknown name is no duplicate; the symbol is missing.

    `foo=1&foo=2&limit=5` gets E-2, not E-1. UNVERIFIED U-14, U-8, U-11.
    """
    assert_error(servers[input_name].get(DEPTH_PATH + "?foo=1&foo=2&limit=5"), E2)
