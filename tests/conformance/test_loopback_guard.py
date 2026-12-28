"""The guard itself: a conformance test must not be able to reach any host but this machine.

AC-34 as a whole cannot be checked over HTTP. What can be checked here is the harness half
of it: the guard of `conftest.py` is in force for every test in this directory. That the
server opens no outbound connection is for the reviewer, and the run with the network
switched off is for whoever runs the suites.
"""

from __future__ import annotations

import socket

import pytest


def test_ac34_a_host_other_than_loopback_is_refused():
    """AC-34: resolving any host other than loopback fails the test that tries it."""
    with pytest.raises(AssertionError, match="may only talk to the local server"):
        socket.getaddrinfo("api.binance.com", 443)


def test_ac34_loopback_is_allowed():
    """AC-34: the guard lets the local server through, by address and by name."""
    assert socket.getaddrinfo("127.0.0.1", 80)
    assert socket.getaddrinfo("localhost", 80)
