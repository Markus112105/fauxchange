"""GET /api/v3/depth: seeded and repeatable (AC-27, AC-28, AC-29, AC-41).

The same start-up input gives the same book, a different seed gives a different book, and
the levels are the ones `tickets/0001-depth/design.md` writes down (sections 6.4 and 6.5).

AC-29 is not met by one run of these tests: it asks for the same strings on Linux and on
macOS. The tests named `test_ac29_` compare string for string with the spec; running them on
both platforms is what checks the criterion. CI runs them on both for every pull request, and
in its first such run (2026-12-28) they passed on both.
"""

from __future__ import annotations

import json
import signal
from decimal import Decimal

import pytest

import depth_spec_tables as tables
from depth_checks import (
    UNVERIFIED,
    WAITS,
    assert_error,
    assert_level_strings,
    assert_snapshot,
    decimals,
    depth,
    on_inputs,
    snapshot,
)
from depth_spec import E5, E6, MAX_LIMIT, SYMBOLS, books_for_symbols, expected_book
from fauxchange_harness import port_accepts_connections

# Requests that return levels, for AC-27 and AC-28: (symbol, limit).
REQUESTS_THAT_RETURN_LEVELS = [
    ("BTCUSDT", None),
    ("BTCUSDT", 1),
    ("BTCUSDT", 7500),
    ("BTCUSDT", 7501),
    ("ETHUSDT", None),
    ("ETHUSDT", 30),
]


def _config(port: int, symbols, seeded_books: dict) -> str:
    return json.dumps(
        {
            "listen": {"host": "127.0.0.1", "rest_port": port},
            "symbols": symbols,
            "seeded_books": seeded_books,
        }
    )


# --- AC-27 ----------------------------------------------------------------------------------


@WAITS
@pytest.mark.parametrize(
    "symbol, limit",
    [pytest.param(s, n, id=f"{s}-limit-{n}") for s, n in REQUESTS_THAT_RETURN_LEVELS],
)
def test_ac27_same_request_twice_gets_the_same_bytes(servers, symbol, limit):
    """AC-27: the same request sent twice to one running server gets two bodies equal byte for byte.

    Shown for requests that return levels, as the ticket requires for the criterion to count.
    """
    first = servers["A"].get(depth(symbol, limit))
    second = servers["A"].get(depth(symbol, limit))

    assert_snapshot(first, "A", symbol, limit)
    assert second.status == 200, str(second)
    assert second.body == first.body


@WAITS
def test_ac27_same_bytes_again_after_other_requests(servers):
    """AC-27: the body does not depend on what was asked in between, or on a counter or a clock."""
    server = servers["A"]
    first = server.get(depth("BTCUSDT"))
    assert_snapshot(first, "A", "BTCUSDT", None)

    for symbol, limit in REQUESTS_THAT_RETURN_LEVELS:
        server.get(depth(symbol, limit))
    again = [server.get(depth("BTCUSDT")) for _ in range(5)]

    assert [response.body for response in again] == [first.body] * 5


@UNVERIFIED
@pytest.mark.parametrize(
    "target", [depth("BTCUSDT"), depth("NOSUCHPAIR"), depth(), depth("BTCUSDT", "0")]
)
def test_ac27_extra_evidence_error_bodies_repeat_byte_for_byte(servers, target):
    """Extra evidence for AC-27, not the criterion: an error body is the same bytes each time.

    On N1, which holds no book. AC-27 counts as met only when shown for a request that
    returns levels. UNVERIFIED U-11 and the entries of the four errors (U-17, U-9, U-8, U-6).
    """
    first = servers["N1"].get(target)
    second = servers["N1"].get(target)

    assert first.status == 400, str(first)
    assert second.status == 400, str(second)
    assert second.body == first.body


# --- AC-28 ----------------------------------------------------------------------------------


@WAITS
def test_ac28_same_bodies_after_a_restart_with_the_same_startup_input(own_server):
    """AC-28: stop the server, start it again with the same config file, get the same bytes.

    "The same start-up input" is the same config file, byte for byte, hence the same port
    (design section 2). Shown for requests that return levels.
    """
    server = own_server.for_input("A")
    targets = [depth(symbol, limit) for symbol, limit in REQUESTS_THAT_RETURN_LEVELS]
    config_before = server.config_path.read_bytes()

    before = [server.get(target) for target in targets]
    for response, (symbol, limit) in zip(before, REQUESTS_THAT_RETURN_LEVELS):
        assert_snapshot(response, "A", symbol, limit)

    assert server.stop() == 0, "SIGTERM: the server exits with status 0 (design 6.1)"
    server.start()
    assert server.config_path.read_bytes() == config_before

    after = [server.get(target) for target in targets]
    for old, new in zip(before, after):
        assert new.status == 200, str(new)
        assert new.body == old.body, f"{new.target}: the body changed over the restart"


@UNVERIFIED
def test_ac28_extra_evidence_error_bodies_are_the_same_after_a_restart(own_server):
    """Extra evidence for AC-28, not the criterion: on N1 the error bodies survive a restart.

    The restart itself (same file, same port, listening again at once) is the one AC-28
    uses. AC-28 counts as met only when shown for a request that returns levels.
    UNVERIFIED U-17, U-9, U-11 (the two error answers).
    """
    server = own_server.for_input("N1")
    before_configured = server.get(depth("BTCUSDT"))
    before_unknown = server.get(depth("NOSUCHPAIR"))
    assert_error(before_configured, E6)
    assert_error(before_unknown, E5)

    assert server.stop() == 0, "SIGTERM: the server exits with status 0 (design 6.1)"
    server.start()

    assert server.get(depth("BTCUSDT")).body == before_configured.body
    assert server.get(depth("NOSUCHPAIR")).body == before_unknown.body


@pytest.mark.parametrize("input_name", on_inputs("N0", "N1", "A"))
@pytest.mark.parametrize("sig", [signal.SIGTERM, signal.SIGINT], ids=["SIGTERM", "SIGINT"])
def test_ac28_sigterm_and_sigint_stop_the_server_with_status_0(own_server, input_name, sig):
    """AC-28 (design 6.1, "Stopping"): "SIGTERM or SIGINT: the server exits with status 0."

    The restart of AC-28 begins with this stop. After it the port no longer accepts a
    connection.
    """
    server = own_server.for_input(input_name)
    server.ensure_started()

    assert server.stop(sig) == 0
    assert not port_accepts_connections(server.port)


# --- AC-29 ----------------------------------------------------------------------------------


@WAITS
@pytest.mark.parametrize(
    "input_name, symbol",
    [("A", "BTCUSDT"), ("A", "ETHUSDT"), ("B", "BTCUSDT"), ("B", "ETHUSDT")],
)
def test_ac29_returned_levels_equal_the_written_out_levels_string_for_string(
    servers, input_name, symbol
):
    """AC-29: the levels returned equal the levels design 6.5 writes down, string for string.

    Every written-out row that a response can hold (`limit=7500`, so levels 0 to 7499) is
    compared as the two strings the spec prints. Rows 7500 and above "are in the book and in
    no response". Checked on the platform the tests run on; the criterion asks for both.
    """
    body = snapshot(servers[input_name].get(depth(symbol, MAX_LIMIT)))

    for side in ("bids", "asks"):
        compared = 0
        for k, _, _, _, price, quantity, _ in tables.LEVELS[(input_name, symbol, side)]:
            if k >= MAX_LIMIT:
                continue
            assert k < len(body[side]), f"{side}: level {k} is not in the response"
            assert body[side][k] == [price, quantity], f"{side}[{k}]"
            compared += 1
        assert compared > 0


@WAITS
@pytest.mark.parametrize(
    "input_name, symbol",
    [(name, symbol) for name in ("A", "B", "C") for symbol in ("BTCUSDT", "ETHUSDT")],
)
def test_ac29_every_returned_level_is_the_level_of_the_procedure_string_for_string(
    servers, input_name, symbol
):
    """AC-29: every level a response can hold is the string the procedure of design 6.4 gives.

    At `limit=7500`: 7500 bids and 7500 asks of BTCUSDT, the whole book of ETHUSDT. "Every
    other level is defined by 6.4 and by nothing else." Input C has the levels of A.
    """
    body = snapshot(servers[input_name].get(depth(symbol, MAX_LIMIT)))
    book = expected_book(input_name, symbol)

    assert_level_strings(body["bids"], book.bids[:MAX_LIMIT], f"input {input_name}, {symbol}, bids")
    assert_level_strings(body["asks"], book.asks[:MAX_LIMIT], f"input {input_name}, {symbol}, asks")


@WAITS
@UNVERIFIED
def test_ac29_one_symbol_is_at_position_0_and_gets_the_deep_book(own_server):
    """AC-29 (design 5.5): one symbol "is at position 0 and gets the deep book".

    A config with ETHUSDT alone and seed 42: 7700 bids and 7600 asks, built with `i` = 0 and
    ETHUSDT's step size. Expected strings from the procedure of 6.4. A symbol the config
    does not name is unknown and gets E-5. UNVERIFIED U-9, U-11 (that last answer only).
    """
    symbols = [dict(SYMBOLS[1])]
    seeded_books = {"seed": 42, "last_update_id": 730214}
    server = own_server.for_config(
        "seed 42, ETHUSDT alone", lambda port: _config(port, symbols, seeded_books)
    )
    book = books_for_symbols(42, symbols)["ETHUSDT"]
    assert (len(book.bids), len(book.asks)) == (7700, 7600)

    body = snapshot(server.get(depth("ETHUSDT", MAX_LIMIT)))

    assert_level_strings(body["bids"], book.bids[:MAX_LIMIT], "ETHUSDT alone, bids")
    assert_level_strings(body["asks"], book.asks[:MAX_LIMIT], "ETHUSDT alone, asks")
    assert body["lastUpdateId"] == 730214
    assert_error(server.get(depth("BTCUSDT")), E5)


@WAITS
def test_ac29_position_in_the_config_decides_the_book_not_the_name(own_server):
    """AC-29 (design 6.4): `i` is "the symbol's position in the config's `symbols` array".

    With the two symbols in the other order, ETHUSDT is at position 0 and holds 7700 bids and
    7600 asks, and BTCUSDT is at position 1 and holds 40 and 25. Expected strings from the
    procedure of 6.4.
    """
    symbols = [dict(SYMBOLS[1]), dict(SYMBOLS[0])]
    seeded_books = {"seed": 42, "last_update_id": 730214}
    server = own_server.for_config(
        "seed 42, ETHUSDT before BTCUSDT", lambda port: _config(port, symbols, seeded_books)
    )
    books = books_for_symbols(42, symbols)

    eth = snapshot(server.get(depth("ETHUSDT", MAX_LIMIT)))
    btc = snapshot(server.get(depth("BTCUSDT", MAX_LIMIT)))

    assert (len(eth["bids"]), len(eth["asks"])) == (7500, 7500)
    assert (len(btc["bids"]), len(btc["asks"])) == (40, 25)
    assert_level_strings(eth["bids"], books["ETHUSDT"].bids[:MAX_LIMIT], "ETHUSDT first, bids")
    assert_level_strings(eth["asks"], books["ETHUSDT"].asks[:MAX_LIMIT], "ETHUSDT first, asks")
    assert_level_strings(btc["bids"], books["BTCUSDT"].bids, "BTCUSDT second, bids")
    assert_level_strings(btc["asks"], books["BTCUSDT"].asks, "BTCUSDT second, asks")


@WAITS
@UNVERIFIED
@pytest.mark.parametrize(
    "seed, tick_size, step_size, update_id",
    [
        pytest.param(0, "0.01", "0.00001", 1, id="smallest-seed-and-update-id"),
        pytest.param(
            999999, "10000", "10000", 9007199254740991, id="largest-seed-tick-step-and-update-id"
        ),
    ],
)
def test_ac29_ends_of_the_ranges_design_6_3_admits(
    own_server, seed, tick_size, step_size, update_id
):
    """AC-29 (design 6.3, 6.4): the procedure at the ends of the ranges the config key admits.

    Seed 0 and seed 999999, `tick_size` and `step_size` of 10000 ("at most 10000"), and
    `last_update_id` of 1 and of 9007199254740991. "Largest values that can occur:
    `price_raw` at most 2022818 * 10^12, `quantity_raw` at most 10^16; both are far below
    2^63." Expected strings from the procedure of 6.4. UNVERIFIED U-16 (the range of
    `last_update_id`).
    """
    symbols = [
        {**SYMBOLS[0], "tick_size": tick_size, "step_size": step_size},
        {**SYMBOLS[1], "tick_size": tick_size, "step_size": step_size},
    ]
    seeded_books = {"seed": seed, "last_update_id": update_id}
    server = own_server.for_config(
        f"seed {seed}, tick {tick_size}, step {step_size}",
        lambda port: _config(port, symbols, seeded_books),
    )
    books = books_for_symbols(seed, symbols)

    for symbol in ("BTCUSDT", "ETHUSDT"):
        body = snapshot(server.get(depth(symbol, MAX_LIMIT)))
        assert_level_strings(body["bids"], books[symbol].bids[:MAX_LIMIT], f"{symbol}, bids")
        assert_level_strings(body["asks"], books[symbol].asks[:MAX_LIMIT], f"{symbol}, asks")
        assert type(body["lastUpdateId"]) is int and body["lastUpdateId"] == update_id


# --- AC-41 ----------------------------------------------------------------------------------


@WAITS
@pytest.mark.parametrize("symbol, limit", [("BTCUSDT", None), ("BTCUSDT", 7500), ("ETHUSDT", None)])
def test_ac41_two_seeds_give_two_books(servers, symbol, limit):
    """AC-41: two servers whose inputs differ in the seed only (42 and 271828) return two books.

    The first returns the levels the spec gives for seed 42, the second those for 271828, and
    the two responses differ in at least one price or quantity. Design section 2 says more:
    level for level, every price and every quantity differs.
    """
    from_a = assert_snapshot(servers["A"].get(depth(symbol, limit)), "A", symbol, limit)
    from_b = assert_snapshot(servers["B"].get(depth(symbol, limit)), "B", symbol, limit)

    assert from_a["bids"] != from_b["bids"] or from_a["asks"] != from_b["asks"]
    for side in ("bids", "asks"):
        levels_a = decimals(from_a[side], f"A {side}")
        levels_b = decimals(from_b[side], f"B {side}")
        assert len(levels_a) == len(levels_b)
        for index, (a, b) in enumerate(zip(levels_a, levels_b)):
            assert a[0] != b[0], f"{side}[{index}]: the same price under both seeds"
            assert a[1] != b[1], f"{side}[{index}]: the same quantity under both seeds"
    # The inputs differ in the seed only: the update ID is the same.
    assert from_a["lastUpdateId"] == from_b["lastUpdateId"] == 730214


@WAITS
def test_ac41_best_bids_under_the_two_seeds(servers):
    """AC-41: "the best bids are `10000.42000000` and `12718.28000000`" (design section 2)."""
    from_a = snapshot(servers["A"].get(depth("BTCUSDT", 1)))
    from_b = snapshot(servers["B"].get(depth("BTCUSDT", 1)))

    assert Decimal(from_a["bids"][0][0]) == Decimal("10000.42000000")
    assert Decimal(from_b["bids"][0][0]) == Decimal("12718.28000000")


@WAITS
@pytest.mark.parametrize("symbol", ["BTCUSDT", "ETHUSDT"])
def test_ac41_seed_271828_returns_the_written_out_levels_of_input_b(servers, symbol):
    """AC-41: under B the levels are the rows of design 6.5.4 and 6.5.5, compared as numbers.

    These expected values are the spec's written-out rows themselves, not the procedure.
    """
    body = snapshot(servers["B"].get(depth(symbol, MAX_LIMIT)))

    for side in ("bids", "asks"):
        for k, _, _, _, price, quantity, _ in tables.LEVELS[("B", symbol, side)]:
            if k >= MAX_LIMIT:
                continue
            assert Decimal(body[side][k][0]) == Decimal(price), f"{side}[{k}]: {body[side][k]!r}"
            assert Decimal(body[side][k][1]) == Decimal(quantity), f"{side}[{k}]: {body[side][k]!r}"


@WAITS
@UNVERIFIED
@pytest.mark.parametrize("symbol, limit", [("BTCUSDT", None), ("BTCUSDT", 7500), ("ETHUSDT", None)])
def test_ac03_input_c_differs_from_input_a_in_the_update_id_only(servers, symbol, limit):
    """AC-3 (design 6.2): input C has the levels of A, and `lastUpdateId` 9007199254740991.

    A and C differ in `last_update_id` only, so the two responses hold the same levels and
    two different update IDs. UNVERIFIED U-16.
    """
    from_a = assert_snapshot(servers["A"].get(depth(symbol, limit)), "A", symbol, limit)
    from_c = assert_snapshot(servers["C"].get(depth(symbol, limit)), "C", symbol, limit)

    assert from_c["bids"] == from_a["bids"]
    assert from_c["asks"] == from_a["asks"]
    assert from_a["lastUpdateId"] == 730214
    assert from_c["lastUpdateId"] == 9007199254740991
