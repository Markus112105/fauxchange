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
