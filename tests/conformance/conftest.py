"""Shared fixtures for the black-box conformance tests.

The tests here are written from a ticket and its spec. They start the real `fauxchange`
binary on a free loopback port and talk to it over HTTP. See `README.md` in this directory.
"""

from __future__ import annotations

import socket

import pytest

# Give the shared checks the same assertion messages as the test modules.
pytest.register_assert_rewrite("depth_checks")

from fauxchange_harness import LOOPBACK_HOSTS, OwnServers, Servers  # noqa: E402


def pytest_configure(config: pytest.Config) -> None:
    config.addinivalue_line(
        "markers",
        "waits_for_engine: the test needs a server that holds a seeded book. Such a server "
        "could not start before the engine's OrderBook::add() and OrderBook::depth() existed, "
        "so these tests could not pass then. Both methods exist since 2026-12-28, and these "
        "tests pass since: CI runs the whole suite on Linux and macOS for every pull request, "
        "and its first such run (2026-12-28) passed on both. The marker keeps its name. Today "
        "the whole suite must pass; -m 'not waits_for_engine' runs only the tests that need "
        "no seeded book.",
    )
    config.addinivalue_line(
        "markers",
        "unverified: the expected value rests on a choice the official docs do not settle "
        "(an UNVERIFIED entry of the spec; the test's docstring names it).",
    )


@pytest.fixture(scope="session")
def servers(tmp_path_factory: pytest.TempPathFactory) -> Servers:
    """The servers of this session, by start-up input: `servers["A"]`, `servers["N1"]`, ...

    Nothing is started here. A server starts when a test first sends it a request, so a
    server that does not come up fails that test and shows the server's output.
    """
    registry = Servers(tmp_path_factory.mktemp("fauxchange"))
    yield registry
    registry.close()


@pytest.fixture
def own_server(servers: Servers) -> OwnServers:
    """Servers for one test alone: one it stops and restarts, or one with a config of its own.

    `own_server.for_input("A")`, `own_server.for_config(label, config_text_for_port)`. Like
    the shared ones they start on first use, and each is stopped when the test ends.
    """
    mine = OwnServers(servers)
    yield mine
    mine.close()


@pytest.fixture(autouse=True)
def loopback_only(monkeypatch: pytest.MonkeyPatch) -> None:
    """Fail any test that tries to resolve a host other than this machine.

    The tests are offline: they talk to the local server and to nothing else. This is the
    guard of `tests/compat/conftest.py`, kept here as the spec asks (AC-34).
    """
    real_getaddrinfo = socket.getaddrinfo

    def guarded_getaddrinfo(host, *args, **kwargs):
        if host not in LOOPBACK_HOSTS:
            raise AssertionError(
                f"test tried to reach {host!r}; conformance tests may only talk to the local server"
            )
        return real_getaddrinfo(host, *args, **kwargs)

    monkeypatch.setattr(socket, "getaddrinfo", guarded_getaddrinfo)
