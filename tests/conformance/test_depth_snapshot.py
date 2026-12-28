"""GET /api/v3/depth: the shape of a 200 response and the order of its levels (AC-1 to AC-9).

Every test here needs a server that holds a seeded book (start-up input A, B or C of
`tickets/0001-depth/design.md`, section 6.2), so every test carries `waits_for_engine`.
"""

from __future__ import annotations

import json
import re
from decimal import Decimal
from pathlib import Path

import pytest

from depth_checks import UNVERIFIED, decimals, depth, json_members, snapshot
from depth_spec import JSON_CONTENT_TYPE, SEEDED_BOOKS, expected_book

pytestmark = pytest.mark.waits_for_engine

REPO_ROOT = Path(__file__).resolve().parents[2]
RECORDED = REPO_ROOT / "tests" / "fixtures" / "binance_us_btcusdt_2026-12-13.jsonl"

# AC-5, as design section 2 writes it.
PLAIN_DECIMAL = re.compile(r"^(0|[1-9][0-9]*)\.[0-9]{8}$")

SEEDED_SYMBOLS = [
    pytest.param(input_name, symbol, id=f"input-{input_name}-{symbol}")
    for input_name in ("A", "B", "C")
    for symbol in ("BTCUSDT", "ETHUSDT")
]

# "AC-7 to AC-9 apply to every response with status 200, whatever the limit." The same set of
# responses is used for AC-4 to AC-6: no limit, the smallest, values below and above the
# default, the maximum, one above it, on the deep book and on the short one, under two seeds.
RESPONSES = [
    pytest.param(input_name, symbol, limit, id=f"input-{input_name}-{symbol}-limit-{limit}")
    for input_name, symbol, limit in [
        ("A", "BTCUSDT", None),
        ("A", "BTCUSDT", 1),
        ("A", "BTCUSDT", 5),
        ("A", "BTCUSDT", 100),
        ("A", "BTCUSDT", 5000),
        ("A", "BTCUSDT", 7500),
        ("A", "BTCUSDT", 7501),
        ("A", "ETHUSDT", None),
        ("A", "ETHUSDT", 1),
        ("A", "ETHUSDT", 30),
        ("A", "ETHUSDT", 7500),
        ("B", "BTCUSDT", 7500),
        ("B", "ETHUSDT", None),
    ]
]


# --- AC-1 -----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", SEEDED_SYMBOLS)
def test_ac01_status_200_json_content_type_and_one_json_object(servers, input_name, symbol):
    """AC-1: status 200, `Content-Type: application/json;charset=UTF-8`, one JSON object.

    UNVERIFIED U-12: the official docs do not name the Content-Type of this response.
    """
    response = servers[input_name].get(depth(symbol))

    assert response.status == 200, str(response)
    assert response.header("Content-Type") == JSON_CONTENT_TYPE
    json_members(response)  # fails unless the body is exactly one JSON object


@pytest.mark.parametrize("input_name, symbol", SEEDED_SYMBOLS)
def test_ac01_headers_of_design_section_3(servers, input_name, symbol):
    """AC-1 (design section 3, "Headers"): `Server`, `Content-Length`, no rate-limit header.

    "A 200 response and an error response carry Content-Type ..., Server: fauxchange and
    Content-Length, as the existing JSON responses do. No rate-limit header is sent." The
    rate-limit headers are the `x-mbx-used-weight` ones of `docs/COMPATIBILITY.md`, item 6.
    """
    response = servers[input_name].get(depth(symbol))

    assert response.status == 200, str(response)
    assert response.header("Server") == "fauxchange"
    assert response.header("Content-Length") == str(len(response.body))
    assert not [
        name for name, _ in response.headers if name.lower().startswith("x-mbx-used-weight")
    ]


# --- AC-2 -----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", SEEDED_SYMBOLS)
def test_ac02_exactly_the_members_last_update_id_bids_asks(servers, input_name, symbol):
    """AC-2: exactly `lastUpdateId`, `bids` and `asks`, each with its JSON type, in that order.

    `lastUpdateId` is a JSON integer, `bids` and `asks` are arrays. The order in the body is
    the one design section 2 gives. UNVERIFIED U-1: the docs do not say the list is closed.
    """
    response = servers[input_name].get(depth(symbol))
    assert response.status == 200, str(response)

    members = json_members(response)

    assert [name for name, _ in members] == ["lastUpdateId", "bids", "asks"]
    body = dict(members)
    assert type(body["lastUpdateId"]) is int
    assert type(body["bids"]) is list
    assert type(body["asks"]) is list


def _shape(body: dict) -> tuple:
    """Keys and JSON types of a depth response, and nothing of its values."""
    return (
        sorted(body),
        type(body["lastUpdateId"]).__name__,
        sorted({tuple(type(part).__name__ for part in level) for level in body["bids"]}),
        sorted({tuple(type(part).__name__ for part in level) for level in body["asks"]}),
    )


def _recorded_snapshots() -> list[dict]:
    snapshots = []
    for line in RECORDED.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        record = json.loads(line)
        if record["kind"] == "snapshot":
            snapshots.append(record["data"])
    return snapshots


def test_ac02_ac04_extra_evidence_same_shape_as_the_recorded_binance_us_snapshots(servers):
    """Extra evidence for AC-2 and AC-4, not either criterion: the shape of recorded responses.

    The twelve depth snapshots in `tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl` were
    recorded from Binance.US, a separate service, on 2026-12-13 with `tools/capture`
    (`tests/fixtures/README.md`). They are used as evidence of the shape of a 200 response
    only: its keys and JSON types. No value is taken from them, and nothing they show is
    verified for the API the mock targets (AC-46). The expected shape itself is the spec's
    (AC-2, AC-4), which the tests of those criteria check without this file.
    """
    recorded = _recorded_snapshots()
    assert len(recorded) == 12, "the fixture holds twelve depth snapshots"

    for symbol in ("BTCUSDT", "ETHUSDT"):
        body = snapshot(servers["A"].get(depth(symbol)))
        for index, recorded_body in enumerate(recorded):
            assert _shape(body) == _shape(recorded_body), f"{symbol}, recorded snapshot {index}"


# --- AC-3 -----------------------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol", SEEDED_SYMBOLS)
def test_ac03_last_update_id_is_the_constant_of_the_startup_input(servers, input_name, symbol):
    """AC-3: `lastUpdateId` equals `seeded_books.last_update_id` of the config.

    730214 under A and B, 9007199254740991 under C. UNVERIFIED U-16: the docs give no type
    and no range for it.
    """
    response = servers[input_name].get(depth(symbol))
    assert response.status == 200, str(response)
    value = dict(json_members(response)).get("lastUpdateId")

    assert type(value) is int
    assert value == SEEDED_BOOKS[input_name]["last_update_id"]
    assert value == {"A": 730214, "B": 730214, "C": 9007199254740991}[input_name]


@UNVERIFIED
@pytest.mark.parametrize(
    "input_name, digits", [("A", b"730214"), ("B", b"730214"), ("C", b"9007199254740991")]
)
def test_ac03_last_update_id_is_written_with_digits_only(servers, input_name, digits):
    """AC-3: a JSON integer, "digits only: no quotes, no fraction, no exponent".

    Read from the raw body, where a `730214.0`, a `7.30214e5` or a `"730214"` would show.
    UNVERIFIED U-16.
    """
    response = servers[input_name].get(depth("BTCUSDT", 1))
    assert response.status == 200, str(response)

    written = re.search(rb'"lastUpdateId"\s*:\s*([^,}\s]+)', response.body)

    assert written is not None, str(response)
    assert written.group(1) == digits


@UNVERIFIED
def test_ac03_body_under_input_a_begins_with_the_bytes_of_design_section_2(servers):
    """AC-3: "the raw body under A begins with the bytes `{"lastUpdateId":730214,"bids":[`".

    Design section 2, AC-3: the body is compact and `lastUpdateId` comes first.
    UNVERIFIED U-16.
    """
    for target in (depth("BTCUSDT"), depth("BTCUSDT", 7500), depth("ETHUSDT")):
        response = servers["A"].get(target)
        assert response.status == 200, str(response)
        assert response.body.startswith(b'{"lastUpdateId":730214,"bids":['), str(response)


@UNVERIFIED
def test_ac03_last_update_id_is_the_same_on_every_request(servers):
    """AC-3 (Q-5): a constant, "the same number on every request while the server runs".

    UNVERIFIED U-16.
    """
    seen = set()
    for target in (
        depth("BTCUSDT"),
        depth("ETHUSDT"),
        depth("BTCUSDT", 1),
        depth("BTCUSDT", 7500),
        depth("ETHUSDT", 30),
        depth("BTCUSDT"),
    ):
        seen.add(snapshot(servers["A"].get(target)).get("lastUpdateId"))

    assert seen == {730214}


@UNVERIFIED
def test_ac02_ac03_limit_1_body_is_the_body_design_section_3_writes_out(servers):
    """AC-2, AC-3 (design section 3, "The bytes of a body"): the body of `limit=1` under A.

    The spec writes this body out in full: compact JSON, the members in the order
    `lastUpdateId`, `bids`, `asks`, no escapes. UNVERIFIED U-1, U-2, U-16.
    """
    response = servers["A"].get(depth("BTCUSDT", 1))

    assert response.status == 200, str(response)
    assert response.body == (
        b'{"lastUpdateId":730214,"bids":[["10000.42000000","0.00295000"]],'
        b'"asks":[["10000.59000000","0.05295000"]]}'
    )


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac02_body_is_compact_json(servers, input_name, symbol, limit):
    """AC-2 (design section 3): "no space, tab or line break outside strings".

    No string of a 200 body holds whitespace either (digits and a point), so the body holds
    none at all. UNVERIFIED U-12: the docs print their examples indented and say nothing of
    the bytes.
    """
    response = servers[input_name].get(depth(symbol, limit))

    assert response.status == 200, str(response)
    assert re.search(rb"\s", response.body) is None


# --- AC-4, AC-5, AC-6 -----------------------------------------------------------------------


@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac04_every_level_is_an_array_of_two_strings(servers, input_name, symbol, limit):
    """AC-4: `bids` and `asks` are arrays of arrays of exactly two JSON strings, price first.

    "Price first" is checked against the seeded book: the first string of the best level of
    each side is the price the spec gives, the second its quantity.
    """
    response = servers[input_name].get(depth(symbol, limit))
    assert response.status == 200, str(response)
    body = dict(json_members(response))

    for side in ("bids", "asks"):
        assert type(body[side]) is list
        assert body[side], f"{side} holds no level"
        for index, level in enumerate(body[side]):
            assert type(level) is list, f"{side}[{index}]: {level!r}"
            assert len(level) == 2, f"{side}[{index}]: {level!r}"
            assert type(level[0]) is str and type(level[1]) is str, f"{side}[{index}]: {level!r}"

        best = getattr(expected_book(input_name, symbol), side)[0]
        assert Decimal(body[side][0][0]) == Decimal(best.price), f"{side}: the price comes first"
        assert Decimal(body[side][0][1]) == Decimal(best.quantity), f"{side}: then the quantity"


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac05_prices_and_quantities_are_plain_decimals_with_eight_digits(
    servers, input_name, symbol, limit
):
    """AC-5: digits, a point, exactly eight digits; no sign, exponent, space or grouping.

    Every string matches `^(0|[1-9][0-9]*)\\.[0-9]{8}$`. UNVERIFIED U-2: eight digits is what
    the docs' examples show, not a stated rule.
    """
    body = snapshot(servers[input_name].get(depth(symbol, limit)))

    for side in ("bids", "asks"):
        for index, level in enumerate(body[side]):
            for part in level:
                assert type(part) is str and PLAIN_DECIMAL.fullmatch(part), (
                    f"{side}[{index}]: {level!r}"
                )


@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac06_every_price_and_quantity_is_greater_than_zero(servers, input_name, symbol, limit):
    """AC-6: every price and every quantity in the response is greater than zero."""
    body = snapshot(servers[input_name].get(depth(symbol, limit)))

    for side in ("bids", "asks"):
        for index, (price, quantity) in enumerate(decimals(body[side], side)):
            assert price > 0, f"{side}[{index}]: {body[side][index]!r}"
            assert quantity > 0, f"{side}[{index}]: {body[side][index]!r}"


# --- AC-7, AC-8, AC-9 -----------------------------------------------------------------------


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac07_bids_run_from_the_highest_price_down(servers, input_name, symbol, limit):
    """AC-7: in `bids` each price is lower than the one before it; no price appears twice.

    UNVERIFIED U-3 concerns what the docs say of the order; the criterion itself fixes it.
    """
    body = snapshot(servers[input_name].get(depth(symbol, limit)))
    prices = [price for price, _ in decimals(body["bids"], "bids")]

    assert prices, "bids holds no level"
    for index in range(1, len(prices)):
        assert prices[index] < prices[index - 1], (
            f"bids[{index}] {prices[index]} is not below bids[{index - 1}] {prices[index - 1]}"
        )
    assert prices[0] == max(prices)


@UNVERIFIED
@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac08_asks_run_from_the_lowest_price_up(servers, input_name, symbol, limit):
    """AC-8: in `asks` each price is higher than the one before it; no price appears twice.

    UNVERIFIED U-3 concerns what the docs say of the order; the criterion itself fixes it.
    """
    body = snapshot(servers[input_name].get(depth(symbol, limit)))
    prices = [price for price, _ in decimals(body["asks"], "asks")]

    assert prices, "asks holds no level"
    for index in range(1, len(prices)):
        assert prices[index] > prices[index - 1], (
            f"asks[{index}] {prices[index]} is not above asks[{index - 1}] {prices[index - 1]}"
        )
    assert prices[0] == min(prices)


@pytest.mark.parametrize("input_name, symbol, limit", RESPONSES)
def test_ac09_the_book_is_not_crossed(servers, input_name, symbol, limit):
    """AC-9: the first bid price is lower than the first ask price; equal counts as crossed."""
    body = snapshot(servers[input_name].get(depth(symbol, limit)))
    bids = decimals(body["bids"], "bids")
    asks = decimals(body["asks"], "asks")

    assert bids and asks, "a seeded book is never empty on a side (design 6.6, P9)"
    assert bids[0][0] < asks[0][0]
