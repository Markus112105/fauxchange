"""Shared fixtures for the client-library compatibility tests.

Each test session starts one real fauxchange server on a free loopback port and points
unmodified client libraries (ccxt, python-binance) at it.
"""

from __future__ import annotations

import json
import os
import socket
import subprocess
import time
from dataclasses import dataclass
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
LOOPBACK_HOSTS = {"127.0.0.1", "::1", "localhost"}


@dataclass(frozen=True)
class Server:
    base_url: str  # for example "http://127.0.0.1:49152"
    port: int


def _server_binary() -> Path:
    path = Path(os.environ.get("FAUXCHANGE_BIN", REPO_ROOT / "build" / "bin" / "fauxchange"))
    if not path.is_file():
        pytest.exit(
            f"fauxchange binary not found at {path}. "
            "Build it first (cmake --build build) or set FAUXCHANGE_BIN.",
            returncode=2,
        )
    return path


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def _wait_until_listening(port: int, process: subprocess.Popen, log: Path, timeout: float = 10.0) -> None:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"fauxchange exited with code {process.returncode}:\n{log.read_text()}")
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return
        except OSError:
            time.sleep(0.05)
    raise RuntimeError(f"fauxchange did not start listening on port {port}:\n{log.read_text()}")


@pytest.fixture(scope="session")
def server(tmp_path_factory: pytest.TempPathFactory) -> Server:
    """A running fauxchange server. Shared by the whole test session."""
    binary = _server_binary()
    workdir = tmp_path_factory.mktemp("fauxchange")
    port = _free_port()

    config = workdir / "config.json"
    config.write_text(json.dumps({"listen": {"host": "127.0.0.1", "rest_port": port}}))
    log = workdir / "server.log"

    with log.open("w") as log_file:
        process = subprocess.Popen(
            [str(binary), "--config", str(config)],
            stdout=log_file,
            stderr=subprocess.STDOUT,
        )
        try:
            _wait_until_listening(port, process, log)
            yield Server(base_url=f"http://127.0.0.1:{port}", port=port)
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


@pytest.fixture(autouse=True)
def loopback_only(monkeypatch: pytest.MonkeyPatch) -> None:
    """Fail any test that tries to resolve a host other than this machine.

    fauxchange never talks to the real exchange, and neither may its tests. If a client
    library is left pointing at its default URL, the test fails here instead of quietly
    sending a request to production.
    """
    real_getaddrinfo = socket.getaddrinfo

    def guarded_getaddrinfo(host, *args, **kwargs):
        if host not in LOOPBACK_HOSTS:
            raise AssertionError(
                f"test tried to reach {host!r}; compat tests may only talk to the local server"
            )
        return real_getaddrinfo(host, *args, **kwargs)

    monkeypatch.setattr(socket, "getaddrinfo", guarded_getaddrinfo)


# --- Ticket 0001-depth: a server that holds seeded books ------------------------------------
#
# Everything below is an addition. The `server` fixture and the guard above are unchanged.

import sys  # noqa: E402

# The seeded data of ticket 0001-depth is written down once, in tests/conformance: the
# start-up inputs and the procedure of tickets/0001-depth/design.md, sections 6.2 and 6.4,
# checked there against the levels the spec writes out. The client-library tests take their
# start-up input and their expected levels from that module, `depth_spec`.
CONFORMANCE_DIR = REPO_ROOT / "tests" / "conformance"
if str(CONFORMANCE_DIR) not in sys.path:
    sys.path.insert(0, str(CONFORMANCE_DIR))

from depth_spec import startup_config  # noqa: E402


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


class SeededServer:
    """A fauxchange server with start-up input A of ticket 0001-depth (seed 42).

    It is started by the first test that calls `started()`, not by a fixture, so a server
    that does not come up fails that test and shows the server's output (design.md 6.1). It
    is never skipped and never an expected failure. The outcome of the start is kept for the
    session: the start depends on the config alone.
    """

    def __init__(self, binary: Path, workdir: Path) -> None:
        self._binary = binary
        self._workdir = workdir
        self._process: subprocess.Popen | None = None
        self._server: Server | None = None
        self._failure: str | None = None

    def started(self) -> Server:
        if self._server is not None:
            return self._server
        if self._failure is not None:
            pytest.fail(self._failure, pytrace=False)

        port = _free_port()
        config = self._workdir / "config.json"
        config.write_text(json.dumps(startup_config("A", port)))
        log = self._workdir / "server.log"

        with log.open("w") as log_file:
            process = subprocess.Popen(
                [str(self._binary), "--config", str(config)],
                stdout=log_file,
                stderr=subprocess.STDOUT,
            )
        try:
            _wait_until_listening(port, process, log)
        except RuntimeError as error:
            if process.poll() is None:
                process.kill()
                process.wait()
            self._failure = (
                f"the server with seeded books (start-up input A) did not come up: {error}\n"
                f"config: {config.read_text()}"
            )
        if self._failure is not None:
            pytest.fail(self._failure, pytrace=False)

        self._process = process
        self._server = Server(base_url=f"http://127.0.0.1:{port}", port=port)
        return self._server

    def stop(self) -> None:
        process, self._process = self._process, None
        if process is None:
            return
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


@pytest.fixture(scope="session")
def seeded_server(tmp_path_factory: pytest.TempPathFactory) -> SeededServer:
    """The server with seeded books, shared by the session. Call `.started()` in the test."""
    seeded = SeededServer(_server_binary(), tmp_path_factory.mktemp("fauxchange-seeded"))
    yield seeded
    seeded.stop()
