"""python-binance against the local server: GET /api/v3/depth (ticket 0001-depth, AC-33).

The client is set up as in `test_python_binance.py`: `ping=False`, then the base URL.

Expected levels come from the spec: the procedure of tickets/0001-depth/design.md 6.4 as
written in `tests/conformance/depth_spec.py`, never from a server's answer.
"""

from __future__ import annotations

from decimal import Decimal

import pytest
from binance.client import Client
from binance.exceptions import BinanceAPIException

from depth_spec import expected_book


def _client(base_url: str) -> Client:
    # ping=False matters: by default the constructor pings the real exchange before there is
    # a chance to change the base URL.
    client = Client("fauxchange-test-key", "fauxchange-test-secret", ping=False)
    client.API_URL = f"{base_url}/api"
    return client


def _as_numbers(levels) -> list[tuple[Decimal, Decimal]]:
    return [(Decimal(price), Decimal(quantity)) for price, quantity in levels]


@pytest.mark.waits_for_engine
@pytest.mark.parametrize("limit", [5, 1000])
def test_ac33_python_binance_get_order_book_returns_the_first_n_levels(seeded_server, limit):
    """AC-33: `client.get_order_book(symbol="BTCUSDT", limit=N)` returns the first N levels.

    Against start-up input A (seed 42): the call returns without raising, `lastUpdateId` is
    730214, and `bids` and `asks`, each string converted to `Decimal`, equal the first N
    levels of each side of the seeded book of BTCUSDT. Checked for N = 5 and N = 1000.
    """
    client = _client(seeded_server.started().base_url)
    book = expected_book("A", "BTCUSDT")

    response = client.get_order_book(symbol="BTCUSDT", limit=limit)

    assert response["lastUpdateId"] == 730214
    assert len(response["bids"]) == limit
    assert len(response["asks"]) == limit
    assert _as_numbers(response["bids"]) == [level.decimals for level in book.bids[:limit]]
    assert _as_numbers(response["asks"]) == [level.decimals for level in book.asks[:limit]]


@pytest.mark.unverified
def test_ac20_python_binance_get_order_book_raises_for_an_unknown_symbol(server):
    """Extra evidence for AC-20 and AC-24 through a client library, not AC-33.

    On the server of the existing tests, which holds no symbol, python-binance raises
    `BinanceAPIException` for `symbol=NOSUCHPAIR`, with the status, code and message of the
    spec: 400, -1121, "Invalid symbol.". This needs no seeded book.
    UNVERIFIED U-9 (the code and message), U-11 (status 400).
    """
    client = _client(server.base_url)

    with pytest.raises(BinanceAPIException) as raised:
        client.get_order_book(symbol="NOSUCHPAIR")

    assert raised.value.status_code == 400
    assert raised.value.code == -1121
    assert raised.value.message == "Invalid symbol."
