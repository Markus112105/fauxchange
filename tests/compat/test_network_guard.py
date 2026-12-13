"""The safety net itself: compat tests must not be able to reach the real exchange."""

from __future__ import annotations

import socket

import pytest


def test_non_local_hosts_are_blocked():
    with pytest.raises(AssertionError, match="may only talk to the local server"):
        socket.getaddrinfo("api.binance.com", 443)


def test_loopback_is_allowed():
    assert socket.getaddrinfo("127.0.0.1", 80)
