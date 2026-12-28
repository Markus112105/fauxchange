"""ccxt against the local server: GET /api/v3/depth (ticket 0001-depth, AC-32).

The only change a ccxt user makes is the base URL, as in `test_ccxt.py`. The order book is
asked for through ccxt's endpoint method `public_get_depth`, which is what AC-32 means by
"its own order-book call" (tickets/0001-depth/design.md, section 9, OQ-2). ccxt's unified
`fetch_order_book` is not part of the criterion: in the pinned version it first loads the
markets from `GET /api/v3/exchangeInfo`, which fauxchange does not have yet.

Expected levels come from the spec: the procedure of design.md 6.4 as written in
`tests/conformance/depth_spec.py`, never from a server's answer.
"""

from __future__ import annotations

import re
from decimal import Decimal

import ccxt
import pytest

from depth_spec import expected_book


def _exchange(base_url: str) -> ccxt.binance:
    exchange = ccxt.binance({"enableRateLimit": False})
    # ccxt keeps one base URL per API family (public, private, sapi, ...). Repoint every one
    # of them, so no call from these tests can end up at the real exchange.
    exchange.urls["api"] = {
        name: re.sub(r"^https?://[^/]+", base_url, url)
        for name, url in exchange.urls["api"].items()
    }
    return exchange


@pytest.fixture
def exchange_without_books(server) -> ccxt.binance:
    """ccxt pointed at the server of the existing tests, which holds no symbol and no book."""
    return _exchange(server.base_url)


def _as_numbers(levels) -> list[tuple[Decimal, Decimal]]:
    return [(Decimal(price), Decimal(quantity)) for price, quantity in levels]


@pytest.mark.waits_for_engine
@pytest.mark.parametrize("limit", [5, 1000])
def test_ac32_ccxt_public_get_depth_returns_the_first_n_levels(seeded_server, limit):
    """AC-32: ccxt's `public_get_depth` for BTCUSDT with a limit of N returns the first N levels.

    Against start-up input A (seed 42): the call returns without raising, `lastUpdateId` is
    730214, and `bids` and `asks`, each string converted to `Decimal`, equal the first N
    levels of each side of the seeded book of BTCUSDT. Checked for N = 5 and N = 1000.
    """
    exchange = _exchange(seeded_server.started().base_url)
    book = expected_book("A", "BTCUSDT")

    response = exchange.public_get_depth({"symbol": "BTCUSDT", "limit": limit})

    # ccxt hands numbers in a raw response back as it parsed them; compare the value.
    assert int(response["lastUpdateId"]) == 730214
    assert len(response["bids"]) == limit
    assert len(response["asks"]) == limit
    assert _as_numbers(response["bids"]) == [level.decimals for level in book.bids[:limit]]
    assert _as_numbers(response["asks"]) == [level.decimals for level in book.asks[:limit]]


@pytest.mark.unverified
def test_ac20_ccxt_public_get_depth_raises_for_an_unknown_symbol(exchange_without_books):
    """Extra evidence for AC-20 and AC-24 through a client library, not AC-32.

    On the server of the existing tests, which holds no symbol, ccxt turns the error response
    for `symbol=NOSUCHPAIR` into one of its exceptions, and the exception carries the code
    and the message of the spec: -1121, "Invalid symbol.". This needs no seeded book.
    UNVERIFIED U-9 (the code and message), U-11 (status 400).
    """
    with pytest.raises(ccxt.BaseError) as raised:
        exchange_without_books.public_get_depth({"symbol": "NOSUCHPAIR"})

    assert "-1121" in str(raised.value)
    assert "Invalid symbol." in str(raised.value)

