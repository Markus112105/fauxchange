"""python-binance against the local server."""

from __future__ import annotations

import time

import pytest
from binance.client import Client


@pytest.fixture
def client(server) -> Client:
    # ping=False matters: by default the constructor pings the real exchange before there is
    # a chance to change the base URL.
    client = Client("fauxchange-test-key", "fauxchange-test-secret", ping=False)
    client.API_URL = f"{server.base_url}/api"
    return client


def test_ping(client):
    # GET /api/v3/ping
    assert client.ping() == {}


def test_get_server_time(client):
    # GET /api/v3/time
    before_ms = int(time.time() * 1000)
    response = client.get_server_time()
    after_ms = int(time.time() * 1000)

    assert set(response) == {"serverTime"}
    assert isinstance(response["serverTime"], int)
    assert before_ms - 1000 <= response["serverTime"] <= after_ms + 1000
