"""GET /api/v3/depth: the `limit` parameter (AC-10 to AC-17, AC-43, AC-44).

Expected levels come from the procedure of `tickets/0001-depth/design.md`, section 6.4
(`depth_spec.py`), and from the rows section 6.5 writes out (`depth_spec_tables.py`).

Most tests here need a seeded book and carry `waits_for_engine`. The tests named
`extra_evidence` run on a server without a book and pass without `OrderBook::add()` and
`OrderBook::depth()`; design section 6.7 says what they show and that they are not the
criterion.
"""

from __future__ import annotations

from decimal import Decimal

import pytest

import depth_spec_tables as tables
from depth_checks import (
    UNVERIFIED,
    WAITS,
    assert_error,
    assert_levels,
    assert_snapshot,
    case_id,
    depth,
    on_inputs,
    snapshot,
)
from depth_spec import E3, E4, E5, E6, THIRTY_DIGIT_LIMIT, expected_book

# Design 5.2: values of `limit` that are refused as E-4, beyond the ones AC-14 to AC-16 name.
# `%2B5` is `+5`, `%205` and `5%20` carry a space, and `%D9%A1%D9%A2` is two Arabic-Indic
# digits in UTF-8: digits that are not ASCII.
OTHER_MALFORMED_LIMITS = [
    "00",
    "000",
    "-0",
    "+5",
    "%2B5",
    "1e3",
    "0x10",
    "5a",
    "1,000",
    "%D9%A1%D9%A2",
    "%205",
    "5%20",
]

# Design 5.2: values above the maximum that are answered as 7500. The first two fit in an
# integer type (documented, F-5); the others do not (U-5).
ABOVE_MAX_DOCUMENTED = ["7501", "10000"]
ABOVE_MAX_TOO_LARGE_FOR_AN_INTEGER = [
    pytest.param("18446744073709551616", id="2-to-the-64"),
    pytest.param(THIRTY_DIGIT_LIMIT, id="30-digits"),
    pytest.param("1" + "0" * 999, id="1000-digits"),
]

# Where a faulty `limit` shows its error without a book (design 6.7): on N1 with the
# configured symbol, and on any input with a symbol the server does not list.
WITHOUT_A_BOOK = [
    pytest.param("N1", "BTCUSDT", id="input-N1-BTCUSDT"),
    pytest.param("N1", "NOSUCHPAIR", id="input-N1-NOSUCHPAIR"),
    pytest.param("N0", "NOSUCHPAIR", id="input-N0-NOSUCHPAIR"),
    pytest.param("A", "NOSUCHPAIR", id="input-A-NOSUCHPAIR", marks=WAITS),
]


# --- AC-10 ----------------------------------------------------------------------------------


@WAITS
def test_ac10_no_limit_returns_the_first_100_levels_of_each_side(servers):
    """AC-10: without `limit`, the first DEFAULT (100) levels of each side, in order.

    Checked on BTCUSDT under input A, which holds 7700 bids and 7600 asks.
    """
    body = assert_snapshot(servers["A"].get(depth("BTCUSDT")), "A", "BTCUSDT", None)

    assert len(body["bids"]) == 100
    assert len(body["asks"]) == 100


@WAITS
def test_ac10_no_limit_holds_the_written_out_levels_0_to_9_and_99(servers):
    """AC-10: levels 0 to 9 and 99 of each side are the rows of design 6.5.2; level 100 is absent.

    These expected values are the spec's written-out rows themselves, not the procedure.
    """
    body = snapshot(servers["A"].get(depth("BTCUSDT")))

    for side in ("bids", "asks"):
        assert len(body[side]) == 100, f"{side}: level 100 and beyond are not returned"
        for k, _, _, _, price, quantity, _ in tables.LEVELS[("A", "BTCUSDT", side)]:
            if k > 99:
                continue
            assert Decimal(body[side][k][0]) == Decimal(price), f"{side}[{k}]: {body[side][k]!r}"
            assert Decimal(body[side][k][1]) == Decimal(quantity), f"{side}[{k}]: {body[side][k]!r}"


@WAITS
def test_ac10_limit_100_is_answered_as_no_limit(servers):
    """AC-10 (design 5.2): `limit=100` returns what a request without `limit` returns."""
    without = assert_snapshot(servers["A"].get(depth("BTCUSDT")), "A", "BTCUSDT", None)
    with_100 = assert_snapshot(servers["A"].get(depth("BTCUSDT", 100)), "A", "BTCUSDT", 100)

    assert with_100 == without


# --- AC-11 ----------------------------------------------------------------------------------


@WAITS
@pytest.mark.parametrize(
    "limit",
    [
        pytest.param(1, marks=UNVERIFIED),  # the smallest accepted limit (U-4)
        2,
        5,  # an accepted value below DEFAULT
        99,
        100,  # DEFAULT
        101,
        1000,
        5000,  # an accepted value above DEFAULT
        7499,
        7500,  # MAX
    ],
)
def test_ac11_accepted_limit_returns_the_first_n_levels_of_each_side(servers, limit):
    """AC-11: `limit=N` returns the first N levels of each side of the seeded book.

    On BTCUSDT under input A, at N = 1, 5, 100, 5000 and 7500 as design section 2 lists, and
    at five values between them. UNVERIFIED U-4 for N = 1: the docs state no minimum.
    """
    body = assert_snapshot(servers["A"].get(depth("BTCUSDT", limit)), "A", "BTCUSDT", limit)

    assert len(body["bids"]) == limit
    assert len(body["asks"]) == limit


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("written, value", [("007", 7), ("0100", 100), ("07500", 7500)])
def test_ac11_leading_zeros_do_not_change_the_value(servers, written, value):
    """AC-11 (design 5.2): `limit=007` is answered as 7 and `limit=0100` as 100.

    UNVERIFIED U-18: the official docs do not say how a `limit` written with leading zeros is
    read. Design 5.2 and `openapi.yaml` state the behavior.
    """
    body = assert_snapshot(servers["A"].get(depth("BTCUSDT", written)), "A", "BTCUSDT", value)

    assert len(body["bids"]) == value
    assert len(body["asks"]) == value


# --- AC-12 ----------------------------------------------------------------------------------


@WAITS
@pytest.mark.parametrize("limit", [None, 100, 5000, 7500])
def test_ac12_limit_above_the_levels_held_returns_every_level_once(servers, limit):
    """AC-12: on ETHUSDT (40 bids, 25 asks) a larger accepted limit returns the whole book.

    Status 200, all 40 bids and all 25 asks of design 6.5.3, nothing added to fill a side.
    """
    body = assert_snapshot(servers["A"].get(depth("ETHUSDT", limit)), "A", "ETHUSDT", limit)

    assert len(body["bids"]) == 40
    assert len(body["asks"]) == 25


@WAITS
@pytest.mark.parametrize("limit", [None, 7500])
def test_ac12_whole_book_is_the_written_out_book_of_design_6_5_3(servers, limit):
    """AC-12: the levels are the 65 rows section 6.5.3 writes out, each exactly once.

    These expected values are the spec's written-out rows themselves, not the procedure.
    """
    body = snapshot(servers["A"].get(depth("ETHUSDT", limit)))

    for side in ("bids", "asks"):
        rows = tables.LEVELS[("A", "ETHUSDT", side)]
        assert len(body[side]) == len(rows)
        for k, _, _, _, price, quantity, _ in rows:
            assert Decimal(body[side][k][0]) == Decimal(price), f"{side}[{k}]: {body[side][k]!r}"
            assert Decimal(body[side][k][1]) == Decimal(quantity), f"{side}[{k}]: {body[side][k]!r}"
        prices = [level[0] for level in body[side]]
        assert len(set(prices)) == len(prices), f"{side}: a level occurs twice"


@WAITS
@pytest.mark.parametrize(
    "limit, bids, asks", [(30, 30, 25), (25, 25, 25), (26, 26, 25), (40, 40, 25), (41, 40, 25)]
)
def test_ac12_limit_between_the_two_sides_cuts_only_the_longer_side(servers, limit, bids, asks):
    """AC-12: `limit=30` returns the first 30 bids and all 25 asks; `limit=25` returns 25 and 25.

    The two cases of design section 2, and the limits next to each side's length.
    """
    body = assert_snapshot(servers["A"].get(depth("ETHUSDT", limit)), "A", "ETHUSDT", limit)

    assert len(body["bids"]) == bids
    assert len(body["asks"]) == asks


# --- AC-13 ----------------------------------------------------------------------------------


@WAITS
@pytest.mark.parametrize("limit", ABOVE_MAX_DOCUMENTED)
def test_ac13_limit_above_the_maximum_is_answered_as_7500(servers, limit):
    """AC-13: `limit=7501` gets status 200 and the body of `limit=7500`, byte for byte.

    Documented: "If limit > 7500, only 7500 entries will be returned." It is not an error.
    """
    at_max = servers["A"].get(depth("BTCUSDT", 7500))
    above = servers["A"].get(depth("BTCUSDT", limit))

    assert_snapshot(at_max, "A", "BTCUSDT", 7500)
    assert above.status == 200, str(above)
    assert above.body == at_max.body


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("limit", ABOVE_MAX_TOO_LARGE_FOR_AN_INTEGER)
def test_ac13_limit_too_large_for_an_integer_type_is_answered_as_7500(servers, limit):
    """AC-13: a 30-digit `limit` gets status 200 and the body of `limit=7500`, byte for byte.

    Also 2^64 and a number of 1000 digits (design 5.2). UNVERIFIED U-5: the docs name no
    upper end for "limit > 7500" and also define -1018 PARAM_OVERFLOW.
    """
    at_max = servers["A"].get(depth("BTCUSDT", 7500))
    above = servers["A"].get(depth("BTCUSDT", limit))

    assert_snapshot(at_max, "A", "BTCUSDT", 7500)
    assert above.status == 200, str(above)
    assert above.body == at_max.body


@WAITS
@pytest.mark.parametrize("limit", ["7501", THIRTY_DIGIT_LIMIT])
def test_ac13_limit_above_the_maximum_on_the_short_book_returns_the_whole_book(servers, limit):
    """AC-13: on ETHUSDT a limit above the maximum returns all 40 bids and all 25 asks."""
    body = assert_snapshot(servers["A"].get(depth("ETHUSDT", limit)), "A", "ETHUSDT", 7500)

    assert len(body["bids"]) == 40
    assert len(body["asks"]) == 25


@UNVERIFIED
@pytest.mark.parametrize(
    "limit",
    [*ABOVE_MAX_DOCUMENTED, *ABOVE_MAX_TOO_LARGE_FOR_AN_INTEGER, "1", "100", "7500", "007"],
)
def test_ac11_ac13_extra_evidence_without_a_book_no_limit_of_digits_is_refused_as_a_limit(
    servers, limit
):
    """Extra evidence for AC-11 and AC-13, not either criterion (design 6.7, 4.2).

    On N1, `symbol=BTCUSDT` with a limit above the maximum gets E-6 (-1112), not E-4: "it
    shows only that a limit above the maximum is not refused as a limit". The same holds for
    accepted limits. UNVERIFIED U-17, U-11 (the answer E-6), U-5 (the oversized values),
    U-18 (`007`).
    """
    assert_error(servers["N1"].get(depth("BTCUSDT", limit)), E6)


# --- AC-14 to AC-17: the criterion, on a seeded symbol --------------------------------------


@WAITS
@UNVERIFIED
def test_ac14_limit_zero_gets_minus_1130(servers):
    """AC-14: `limit=0` with a seeded symbol gets status 400 and -1130.

    The message is "Data sent for parameter 'limit' is not valid.". UNVERIFIED U-6 (the code
    and message), U-11 (the status).
    """
    assert_error(servers["A"].get(depth("BTCUSDT", "0")), E4)


@WAITS
@UNVERIFIED
def test_ac15_limit_minus_one_gets_minus_1130(servers):
    """AC-15: `limit=-1` with a seeded symbol gets the answer of AC-14.

    UNVERIFIED U-6, U-11.
    """
    assert_error(servers["A"].get(depth("BTCUSDT", "-1")), E4)


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("limit", ["abc", "1.5"])
def test_ac16_limit_that_is_not_a_whole_number_gets_minus_1130(servers, limit):
    """AC-16: `limit=abc` and `limit=1.5` with a seeded symbol each get the answer of AC-14.

    UNVERIFIED U-6, U-11.
    """
    assert_error(servers["A"].get(depth("BTCUSDT", limit)), E4)


@WAITS
@UNVERIFIED
def test_ac17_empty_limit_gets_minus_1105(servers):
    """AC-17: `limit=` with a seeded symbol: status 400, -1105, "Parameter 'limit' was empty."

    UNVERIFIED U-7 (the code and message), U-11 (the status).
    """
    assert_error(servers["A"].get(depth("BTCUSDT", "")), E3)


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("limit", OTHER_MALFORMED_LIMITS)
def test_ac14_ac15_ac16_other_malformed_limits_get_minus_1130(servers, limit):
    """AC-14 to AC-16 (design 5.2): every other value that is not an accepted limit gets E-4.

    Zero with leading zeros, a sign, an exponent, a hexadecimal prefix, a trailing letter, a
    digit-group separator, digits that are not ASCII, a space: all with a seeded symbol.
    UNVERIFIED U-6, U-11; U-18 for `00` and `000`, which are read as zero.
    """
    assert_error(servers["A"].get(depth("BTCUSDT", limit)), E4)


@WAITS
@UNVERIFIED
@pytest.mark.parametrize(
    "limit, case",
    [("0", E4), ("-1", E4), ("abc", E4), ("1.5", E4), pytest.param("", E3, id="empty-E-3")],
    ids=case_id,
)
def test_ac14_to_ac17_faulty_limit_on_the_short_book(servers, limit, case):
    """AC-14 to AC-17: the same answers on the second seeded symbol, ETHUSDT.

    UNVERIFIED U-6, U-7, U-11.
    """
    assert_error(servers["A"].get(depth("ETHUSDT", limit)), case)


# --- AC-14 to AC-17: extra evidence, without a book -----------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", WITHOUT_A_BOOK)
def test_ac14_extra_evidence_limit_zero_without_a_book(servers, input_name, symbol):
    """Extra evidence for AC-14, not the criterion (design 6.7): `limit=0` gets E-4 without a book.

    The form of `limit` is checked before the symbol is looked up (design 4.2), so the same
    error is returned on N1 for `symbol=BTCUSDT` and on any input for `symbol=NOSUCHPAIR`.
    UNVERIFIED U-6, U-11, U-13.
    """
    assert_error(servers[input_name].get(depth(symbol, "0")), E4)


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", WITHOUT_A_BOOK)
def test_ac15_extra_evidence_limit_minus_one_without_a_book(servers, input_name, symbol):
    """Extra evidence for AC-15, not the criterion (design 6.7): `limit=-1` gets E-4 without a book.

    UNVERIFIED U-6, U-11, U-13.
    """
    assert_error(servers[input_name].get(depth(symbol, "-1")), E4)


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", WITHOUT_A_BOOK)
@pytest.mark.parametrize("limit", ["abc", "1.5"])
def test_ac16_extra_evidence_limit_not_a_whole_number_without_a_book(
    servers, input_name, symbol, limit
):
    """Extra evidence for AC-16, not the criterion (design 6.7): E-4 without a book.

    For `limit=abc` and for `limit=1.5`. UNVERIFIED U-6, U-11, U-13.
    """
    assert_error(servers[input_name].get(depth(symbol, limit)), E4)


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", WITHOUT_A_BOOK)
def test_ac17_extra_evidence_empty_limit_without_a_book(servers, input_name, symbol):
    """Extra evidence for AC-17, not the criterion (design 6.7): `limit=` gets E-3 without a book.

    UNVERIFIED U-7, U-11, U-13.
    """
    assert_error(servers[input_name].get(depth(symbol, "")), E3)


@UNVERIFIED
@pytest.mark.parametrize("limit", OTHER_MALFORMED_LIMITS)
def test_ac14_ac15_ac16_extra_evidence_other_malformed_limits_without_a_book(servers, limit):
    """Extra evidence for AC-14 to AC-16, not the criteria (design 5.2, 6.7): E-4 on N1.

    The values of design 5.2 that are not accepted limits, sent with the configured symbol
    BTCUSDT to a server without a book. UNVERIFIED U-6, U-11, U-13; U-18 for `00` and `000`,
    which are read as zero.
    """
    assert_error(servers["N1"].get(depth("BTCUSDT", limit)), E4)


@UNVERIFIED
@pytest.mark.parametrize("input_name", on_inputs("N0", "N1", "A"))
def test_ac13_extra_evidence_unknown_symbol_with_a_limit_above_the_maximum_is_minus_1121(
    servers, input_name
):
    """Extra evidence for AC-13, not the criterion (design 4.2): `NOSUCHPAIR` with 7501 gets E-5.

    `symbol=NOSUCHPAIR&limit=7501`: a limit above the maximum is not a fault, so the unknown
    symbol decides the answer. UNVERIFIED U-9, U-11, U-13.
    """
    assert_error(servers[input_name].get(depth("NOSUCHPAIR", "7501")), E5)


# --- AC-43, AC-44 ---------------------------------------------------------------------------


@WAITS
def test_ac43_limit_7500_returns_exactly_7500_levels_of_each_side(servers):
    """AC-43: on BTCUSDT under A, `limit=7500` returns exactly 7500 bids and 7500 asks.

    They are levels k = 0 to 7499 of each side of the seeded book, which holds 7700 and 7600.
    """
    body = assert_snapshot(servers["A"].get(depth("BTCUSDT", 7500)), "A", "BTCUSDT", 7500)

    assert len(body["bids"]) == 7500
    assert len(body["asks"]) == 7500
    book = expected_book("A", "BTCUSDT")
    assert_levels(body["bids"][-1:], book.bids[7499:7500], "the last bid returned")
    assert_levels(body["asks"][-1:], book.asks[7499:7500], "the last ask returned")


@WAITS
def test_ac43_limit_7500_holds_the_written_out_levels_up_to_7499(servers):
    """AC-43: levels 0 to 9, 99, 100, 4999, 5000 and 7499 are the rows of design 6.5.2.

    Level 7499 is the last one returned. Levels 7500 and above "are in the book and in no
    response". These expected values are the spec's written-out rows, not the procedure.
    """
    body = snapshot(servers["A"].get(depth("BTCUSDT", 7500)))

    for side in ("bids", "asks"):
        assert len(body[side]) == 7500
        checked = []
        for k, _, _, _, price, quantity, _ in tables.LEVELS[("A", "BTCUSDT", side)]:
            if k > 7499:
                continue
            assert Decimal(body[side][k][0]) == Decimal(price), f"{side}[{k}]: {body[side][k]!r}"
            assert Decimal(body[side][k][1]) == Decimal(quantity), f"{side}[{k}]: {body[side][k]!r}"
            checked.append(k)
        assert checked == [*range(10), 99, 100, 4999, 5000, 7499]


@WAITS
def test_ac44_limit_7501_on_the_deep_book_has_the_body_of_limit_7500(servers):
    """AC-44: on BTCUSDT under A, `limit=7501` has status 200 and the body of AC-43, byte for byte.

    Each side holds exactly 7500 levels: the same levels, in the same order, as in AC-43.
    Documented (F-5).
    """
    at_max = servers["A"].get(depth("BTCUSDT", 7500))
    above = servers["A"].get(depth("BTCUSDT", 7501))

    assert above.status == 200, str(above)
    assert above.body == at_max.body
    body = assert_snapshot(above, "A", "BTCUSDT", 7501)
    assert len(body["bids"]) == 7500
    assert len(body["asks"]) == 7500
