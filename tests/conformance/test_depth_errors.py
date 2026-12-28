"""GET /api/v3/depth: the error responses (AC-24, AC-25, AC-26).

The six error responses are the rows E-1 to E-6 of `tickets/0001-depth/design.md`, section
4.1, and the order of checks is section 4.2. Every expected status, code and message here
rests on an UNVERIFIED entry of section 10; each docstring names its entries.
"""

from __future__ import annotations

import pytest

from depth_checks import (
    UNVERIFIED,
    WAITS,
    assert_error,
    assert_snapshot,
    case_id,
    depth,
    json_members,
    on_inputs,
)
from depth_spec import (
    DEPTH_PATH,
    E1,
    E2,
    E3,
    E4,
    E5,
    E6,
    JSON_CONTENT_TYPE,
    THIRTY_DIGIT_LIMIT,
)

ANY_INPUT = on_inputs("N0", "N1", "A")

# One request for each error response that needs no book, and the row of 4.1 it gets.
ERRORS_ON_ANY_INPUT = [
    pytest.param("symbol=BTCUSDT&symbol=ETHUSDT", E1, id="E-1"),
    pytest.param("limit=5", E2, id="E-2"),
    pytest.param("symbol=NOSUCHPAIR&limit=", E3, id="E-3"),
    pytest.param("symbol=NOSUCHPAIR&limit=0", E4, id="E-4"),
    pytest.param("symbol=NOSUCHPAIR", E5, id="E-5"),
]


def _assert_error_form(response, case) -> None:
    """AC-24, written out step by step for the tests that are about the form itself."""
    # The HTTP status the spec gives for the error (U-11).
    assert response.status == 400, str(response)
    # The Content-Type of AC-1 (U-12).
    assert response.header("Content-Type") == JSON_CONTENT_TYPE
    # One JSON object with exactly the members `code` and `msg`, in that order.
    members = json_members(response)
    assert [name for name, _ in members] == ["code", "msg"]
    code, msg = dict(members)["code"], dict(members)["msg"]
    # `code` is a negative JSON integer, and the documented code for the case.
    assert type(code) is int and code < 0
    assert code == case.code
    # `msg` is a JSON string, and the documented text character for character.
    assert type(msg) is str
    assert msg == case.msg
    # Compact, no escapes (design section 3).
    assert response.body == case.body
    # Design section 3, "Headers".
    assert response.header("Server") == "fauxchange"
    assert response.header("Content-Length") == str(len(response.body))


# --- AC-24 ----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize("query, case", ERRORS_ON_ANY_INPUT)
def test_ac24_form_of_the_error_responses_that_need_no_book(servers, input_name, query, case):
    """AC-24: status, Content-Type, and a body of exactly `code` and `msg`, for E-1 to E-5.

    "All six error bodies can be seen today: E-1 to E-5 on any input, E-6 on N1" (design
    6.7). UNVERIFIED U-11 (status 400), U-12 (the Content-Type and the two members), and for
    the code and message of each row U-15, U-8, U-7, U-6 and U-9.
    """
    _assert_error_form(servers[input_name].get(f"{DEPTH_PATH}?{query}"), case)


@UNVERIFIED
def test_ac24_form_of_the_error_response_for_a_symbol_without_a_book(servers):
    """AC-24: the same form for E-6, on N1.

    UNVERIFIED U-11, U-12, U-17.
    """
    _assert_error_form(servers["N1"].get(depth("BTCUSDT")), E6)


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize(
    "query",
    [
        "symbol=BTCUSDT&symbol=ETHUSDT",
        "symbol=BTCUSDT&symbol=BTCUSDT",  # twice, even with equal values
        "symbol=BTCUSDT&symbol=",
        "symbol=&symbol=",
        "symbol=NOSUCHPAIR&symbol=NOSUCHPAIR",
        "symbol=BTCUSDT&limit=5&limit=5",
        "symbol=BTCUSDT&limit=5&limit=",
        "limit=1&limit=2",
        "limit=5&symbol=BTCUSDT&limit=5&symbol=BTCUSDT",
    ],
)
def test_ac24_parameter_sent_twice_gets_minus_1101(servers, input_name, query):
    """AC-24 (E-1 of design 4.1): `symbol` or `limit` sent more than once gets -1101.

    Status 400, "Duplicate values for a parameter detected.". This check comes first (design
    4.2, step 1), so it does not matter what the values are or whether a symbol is known.
    UNVERIFIED U-15, U-11.
    """
    assert_error(servers[input_name].get(f"{DEPTH_PATH}?{query}"), E1)


@UNVERIFIED
@pytest.mark.parametrize(
    "query, case",
    [
        ("symbol=NOSUCHPAIR", E5),
        ("symbol=nosuchpair%22%5C", E5),
        ("symbol=BTCUSDT&limit=abc%22", E4),
        ("symbol=BTCUSDT&limit=%3Cb%3E", E4),
    ],
    ids=case_id,
)
def test_ac24_no_message_contains_anything_taken_from_the_request(servers, query, case):
    """AC-24 (design section 2): "No message contains anything taken from the request."

    The message is the constant text of design 4.1 whatever the faulty value was, including
    a value with a quotation mark or a backslash. UNVERIFIED U-11, U-12.
    """
    assert_error(servers["N1"].get(f"{DEPTH_PATH}?{query}"), case)


# --- AC-25 ----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
def test_ac25_no_symbol_and_limit_zero_gets_one_error_the_missing_symbol(servers, input_name):
    """AC-25: `GET /api/v3/depth?limit=0` gets exactly one error: -1102, for the missing symbol.

    The symbol's presence is checked before the form of `limit` (design 4.2). The body is one
    JSON object and nothing else. UNVERIFIED U-13 (the order), U-8, U-11.
    """
    response = servers[input_name].get(DEPTH_PATH + "?limit=0")

    assert_error(response, E2)
    assert response.body.count(b'"code"') == 1


@UNVERIFIED
@pytest.mark.parametrize("input_name", ANY_INPUT)
@pytest.mark.parametrize(
    "query, case",
    [
        ("symbol=&limit=abc", E2),
        ("limit=abc", E2),
        ("limit=", E2),
        ("symbol=NOSUCHPAIR&limit=0", E4),
        ("symbol=NOSUCHPAIR&limit=", E3),
        ("symbol=NOSUCHPAIR&limit=7501", E5),
        ("symbol=BTCUSDT&symbol=ETHUSDT&limit=0", E1),
        ("limit=1&limit=2", E1),
        ("symbol=&symbol=&limit=", E1),
        ("symbol=NOSUCHPAIR&limit=0&limit=0", E1),
    ],
    ids=case_id,
)
def test_ac25_order_of_checks_for_requests_wrong_in_two_ways(servers, input_name, query, case):
    """AC-25 (design 4.2): the first check that fails decides, and exactly one error is returned.

    The rows of the table "Requests wrong in two ways" that hold on any input, and four more
    that follow from the same steps: duplicates, then the symbol's presence, then the empty
    limit, then the form of the limit, then whether the symbol is known. UNVERIFIED U-13, U-11.
    """
    assert_error(servers[input_name].get(f"{DEPTH_PATH}?{query}"), case)


@UNVERIFIED
@pytest.mark.parametrize(
    "query, case",
    [
        ("symbol=BTCUSDT&limit=0", E4),
        ("symbol=BTCUSDT&limit=", E3),
        ("symbol=BTCUSDT&limit=7501", E6),
        ("symbol=btcusdt&limit=5", E5),
        ("symbol=btcusdt&limit=0", E4),
        ("symbol=BTCUSDT&symbol=BTCUSDT&limit=0", E1),
    ],
    ids=case_id,
)
def test_ac25_order_of_checks_on_a_server_with_symbols_and_no_book(servers, query, case):
    """AC-25 (design 4.2): the three rows of the same table that are stated for N1, and three more.

    The form of `limit` is judged before the symbol is looked up, and the book comes last.
    The rows with an empty limit, with `btcusdt` and `limit=0`, and with a repeated symbol
    follow from the same steps. UNVERIFIED U-13, U-17, U-11.
    """
    assert_error(servers["N1"].get(f"{DEPTH_PATH}?{query}"), case)


# --- AC-26 ----------------------------------------------------------------------------------

# Each request of AC-13 to AC-22 and AC-25, as the ticket and design section 2 write them.
REQUESTS_OF_AC13_TO_AC22_AND_AC25 = [
    pytest.param("symbol=BTCUSDT&limit=7501", id="AC-13-limit-7501"),
    pytest.param(f"symbol=BTCUSDT&limit={THIRTY_DIGIT_LIMIT}", id="AC-13-limit-30-digits"),
    pytest.param("symbol=BTCUSDT&limit=0", id="AC-14-limit-0"),
    pytest.param("symbol=BTCUSDT&limit=-1", id="AC-15-limit-minus-1"),
    pytest.param("symbol=BTCUSDT&limit=abc", id="AC-16-limit-abc"),
    pytest.param("symbol=BTCUSDT&limit=1.5", id="AC-16-limit-1.5"),
    pytest.param("symbol=BTCUSDT&limit=", id="AC-17-limit-empty"),
    pytest.param("", id="AC-18-no-parameter"),
    pytest.param("limit=5", id="AC-18-limit-5"),
    pytest.param("symbol=", id="AC-19-symbol-empty"),
    pytest.param("symbol=NOSUCHPAIR", id="AC-20-unknown-symbol"),
    pytest.param("symbol=btcusdt", id="AC-21-lower-case"),
    pytest.param("symbol=BTC-USDT", id="AC-22-hyphen"),
    pytest.param("symbol=BTC%2FUSDT", id="AC-22-slash"),
    pytest.param("limit=0", id="AC-25-two-faults"),
]


@WAITS
@pytest.mark.parametrize("query", REQUESTS_OF_AC13_TO_AC22_AND_AC25)
def test_ac26_book_is_answered_as_before_after_each_other_request(servers, query):
    """AC-26: after each request of AC-13 to AC-22 and AC-25, the book is answered as in AC-10.

    On a server started with A: the body of `GET /api/v3/depth?symbol=BTCUSDT` is the body
    of AC-10 before the request, and byte for byte the same after it.
    """
    server = servers["A"]
    before = server.get(depth("BTCUSDT"))
    assert_snapshot(before, "A", "BTCUSDT", None)

    server.get(DEPTH_PATH + ("?" + query if query else ""))

    after = server.get(depth("BTCUSDT"))
    assert after.status == 200, str(after)
    assert after.body == before.body
    assert_snapshot(after, "A", "BTCUSDT", None)


@WAITS
def test_ac26_book_is_answered_as_before_after_all_of_them_in_a_row(servers):
    """AC-26: the same after all fifteen requests in a row, and for the second symbol too."""
    server = servers["A"]
    before_btc = server.get(depth("BTCUSDT"))
    before_eth = server.get(depth("ETHUSDT"))
    assert_snapshot(before_btc, "A", "BTCUSDT", None)
    assert_snapshot(before_eth, "A", "ETHUSDT", None)

    for parameter in REQUESTS_OF_AC13_TO_AC22_AND_AC25:
        query = parameter.values[0]
        server.get(DEPTH_PATH + ("?" + query if query else ""))

    assert server.get(depth("BTCUSDT")).body == before_btc.body
    assert server.get(depth("ETHUSDT")).body == before_eth.body


@UNVERIFIED
@pytest.mark.parametrize("input_name", on_inputs("N1", "A"))
def test_ac26_connection_stays_open_after_an_error(servers, input_name):
    """AC-26 (design 5.4): after an error on a connection, "the connection stays open".

    "Several requests on one connection, an error among them". Three requests are sent on
    one connection: an error, the configured symbol, an error. The answer for
    `symbol=BTCUSDT` is the one the input gives: E-6 on N1, the snapshot of AC-10 on A.
    UNVERIFIED U-9, U-17, U-11 (the error answers).
    """
    server = servers[input_name]
    connection = server.connection()
    try:
        first = server.request("GET", depth("NOSUCHPAIR"), connection=connection)
        socket_after_first = connection.sock
        second = server.request("GET", depth("BTCUSDT"), connection=connection)
        socket_after_second = connection.sock
        third = server.request("GET", DEPTH_PATH + "?limit=0", connection=connection)

        assert_error(first, E5)
        assert first.header("Connection") is None or first.header("Connection").lower() != "close"
        assert socket_after_first is not None, "the server closed the connection after the error"
        assert socket_after_second is socket_after_first, "the second request reconnected"
        assert connection.sock is socket_after_first, "the third request reconnected"
        if input_name == "N1":
            assert_error(second, E6)
        else:
            assert_snapshot(second, input_name, "BTCUSDT", None)
        assert_error(third, E2)
    finally:
        connection.close()
