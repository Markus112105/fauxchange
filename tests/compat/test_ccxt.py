"""ccxt against the local server.

The only change a ccxt user makes is the base URL. Everything else is the library's normal
Binance code path.
"""

from __future__ import annotations

import re
import time

import ccxt
import pytest


@pytest.fixture
def exchange(server) -> ccxt.binance:
    exchange = ccxt.binance({"enableRateLimit": False})
    # ccxt keeps one base URL per API family (public, private, sapi, ...). Repoint every one
    # of them, so no call from these tests can end up at the real exchange.
    exchange.urls["api"] = {
        name: re.sub(r"^https?://[^/]+", server.base_url, url)
        for name, url in exchange.urls["api"].items()
    }
    return exchange


def test_urls_point_at_the_local_server(exchange, server):
    assert exchange.urls["api"]["public"] == f"{server.base_url}/api/v3"
    assert all(url.startswith(server.base_url) for url in exchange.urls["api"].values())


def test_ping(exchange):
    # GET /api/v3/ping
    assert exchange.public_get_ping() == {}


def test_fetch_time(exchange):
    # GET /api/v3/time, through ccxt's unified method.
    before_ms = int(time.time() * 1000)
    server_time = exchange.fetch_time()
    after_ms = int(time.time() * 1000)

    assert isinstance(server_time, int)
    # The server and this test share a machine and a clock; allow one second of slack.
    assert before_ms - 1000 <= server_time <= after_ms + 1000


def test_time_raw_response_shape(exchange):
    # The raw endpoint, as ccxt parses it: exactly one key, holding integer milliseconds.
    response = exchange.public_get_time()

    assert set(response) == {"serverTime"}
    assert int(response["serverTime"]) > 1_735_689_600_000  # after 2025-01-01
