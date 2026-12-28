"""Starting a fauxchange server and talking to it over HTTP on loopback.

This follows `tickets/0001-depth/design.md`, section 6.1, and uses nothing of the server
but its command line, its config file, its exit status, its output and its HTTP port:

- the command is `<binary> --config <file>`; `<binary>` is `build/bin/fauxchange` under the
  repository root, or the path in the environment variable `FAUXCHANGE_BIN`;
- ready means that the port accepts a TCP connection;
- a server that exits before it is ready fails the test that needed it, and the failure shows
  the server's output. Such a test is never skipped and never an expected failure;
- `SIGTERM` or `SIGINT` stops the server.

A server is started by the first request a test sends to it, not by a fixture. So a start
that fails is reported as a failure of that test ("FAILED"), with the server's output.

Requests are sent with `http.client`, which puts the request target on the wire exactly as
the test wrote it.
"""

from __future__ import annotations

import http.client
import json
import os
import signal
import socket
import subprocess
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

import pytest

from depth_spec import ALL_INPUTS, startup_config

REPO_ROOT = Path(__file__).resolve().parents[2]
LOOPBACK_HOSTS = frozenset({"127.0.0.1", "::1", "localhost"})

# Section 6.1 names 10 seconds and lets a harness allow more. A slow start is never a pass.
START_TIMEOUT_S = 30.0
STOP_TIMEOUT_S = 10.0
REQUEST_TIMEOUT_S = 30.0


def server_binary() -> Path:
    return Path(os.environ.get("FAUXCHANGE_BIN", REPO_ROOT / "build" / "bin" / "fauxchange"))


def free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def port_accepts_connections(port: int) -> bool:
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.2):
            return True
    except OSError:
        return False


@dataclass(frozen=True)
class Response:
    method: str
    target: str
    status: int
    headers: tuple[tuple[str, str], ...]
    body: bytes

    def header_values(self, name: str) -> list[str]:
        return [value for key, value in self.headers if key.lower() == name.lower()]

    def header(self, name: str) -> str | None:
        """The value of a header that may occur at most once; `None` when it is absent."""
        values = self.header_values(name)
        assert len(values) <= 1, f"{self}: header {name!r} occurs {len(values)} times: {values}"
        return values[0] if values else None

    def __str__(self) -> str:
        shown = self.body if len(self.body) <= 300 else self.body[:300] + b"..."
        target = self.target if len(self.target) <= 200 else self.target[:200] + "..."
        return f"{self.method} {target} -> {self.status}, body {shown!r}"


class Server:
    """One fauxchange process, started on first use and stopped at the end of the session."""

    def __init__(
        self,
        label: str,
        command: list[str],
        port: int,
        log_path: Path,
        *,
        cwd: Path | None = None,
        config_path: Path | None = None,
    ) -> None:
        self.label = label
        self.command = command
        self.port = port
        self.log_path = log_path
        self.cwd = cwd
        self.config_path = config_path  # the file this harness wrote, if it wrote one
        self.base_url = f"http://127.0.0.1:{port}"
        self._process: subprocess.Popen | None = None
        self._start_failure: str | None = None

    # --- the process ---

    def output(self) -> str:
        """Standard output and standard error together, since the first start."""
        if not self.log_path.exists():
            return ""
        return self.log_path.read_text(encoding="utf-8", errors="replace")

    def _describe(self) -> str:
        lines = [f"server: {self.label}", "command: " + " ".join(self.command)]
        if self.cwd is not None:
            lines.append(f"run from: {self.cwd}")
        if self.config_path is not None:
            lines.append(f"config: {self.config_path.read_text(encoding='utf-8')}")
        lines.append("--- server output (stdout and stderr) ---")
        lines.append(self.output().rstrip() or "(none)")
        return "\n".join(lines)

    def _fail_start(self, what: str) -> None:
        self._start_failure = f"{what}\n{self._describe()}"
        pytest.fail(self._start_failure, pytrace=False)

    def start(self) -> None:
        """Run the command and wait until the port accepts a connection."""
        assert self._process is None, f"{self.label} is already running"
        self._start_failure = None
        could_not_run = None
        try:
            with self.log_path.open("ab") as log_file:
                self._process = subprocess.Popen(
                    self.command, cwd=self.cwd, stdout=log_file, stderr=subprocess.STDOUT
                )
        except OSError as error:
            could_not_run = str(error)
        if could_not_run is not None:
            self._fail_start(f"the server command could not be run: {could_not_run}")

        process = self._process
        deadline = time.monotonic() + START_TIMEOUT_S
        while time.monotonic() < deadline:
            status = process.poll()
            if status is not None:
                self._process = None
                self._fail_start(
                    f"fauxchange exited with status {status} before port {self.port} "
                    "accepted a connection"
                )
            if port_accepts_connections(self.port):
                return
            time.sleep(0.05)

        process.kill()
        process.wait()
        self._process = None
        self._fail_start(
            f"fauxchange did not accept a connection on port {self.port} "
            f"within {START_TIMEOUT_S:.0f} seconds"
        )

    def ensure_started(self) -> None:
        if self._process is not None:
            return
        if self._start_failure is not None:
            # The start is a function of the command and the config alone. It failed once in
            # this session, so the same failure is reported to every test that needs it.
            pytest.fail(self._start_failure, pytrace=False)
        self.start()

    def stop(self, sig: signal.Signals = signal.SIGTERM) -> int:
        """Send `sig`, wait for the process to end, and return its exit status."""
        process = self._process
        assert process is not None, f"{self.label} is not running"
        self._process = None
        process.send_signal(sig)
        try:
            return process.wait(timeout=STOP_TIMEOUT_S)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
        pytest.fail(
            f"fauxchange did not exit within {STOP_TIMEOUT_S:.0f} seconds of {sig.name}\n"
            f"{self._describe()}",
            pytrace=False,
        )

    def close(self) -> None:
        """Stop the process if it runs. For teardown: never fails a test."""
        process, self._process = self._process, None
        if process is None or process.poll() is not None:
            return
        process.terminate()
        try:
            process.wait(timeout=STOP_TIMEOUT_S)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()

    # --- HTTP ---

    def connection(self) -> http.client.HTTPConnection:
        """A new connection to the running server. The caller closes it."""
        self.ensure_started()
        return http.client.HTTPConnection("127.0.0.1", self.port, timeout=REQUEST_TIMEOUT_S)

    def request(
        self,
        method: str,
        target: str,
        *,
        body: bytes | None = None,
        headers: dict[str, str] | None = None,
        connection: http.client.HTTPConnection | None = None,
    ) -> Response:
        """Send one request and read the whole response. `target` goes out as written."""
        own_connection = connection is None
        if connection is None:
            connection = self.connection()
        no_response = None
        try:
            connection.request(method, target, body=body, headers=headers or {})
            raw = connection.getresponse()
            return Response(method, target, raw.status, tuple(raw.getheaders()), raw.read())
        except (OSError, http.client.HTTPException) as error:
            no_response = repr(error)
        finally:
            if own_connection:
                connection.close()

        process = self._process
        if process is None:
            state = "is not running"
        elif process.poll() is None:
            state = "is running"
        else:
            state = f"exited with status {process.returncode}"
        pytest.fail(
            f"{method} {target[:200]} got no HTTP response: {no_response}. The server {state}.\n"
            f"{self._describe()}",
            pytrace=False,
        )

    def get(self, target: str) -> Response:
        return self.request("GET", target)


@dataclass(frozen=True)
class Exit:
    """How a server ended that was expected to refuse its config."""

    status: int
    output: str
    config_text: str


class Servers:
    """The servers of one test session."""

    def __init__(self, workdir: Path) -> None:
        self._workdir = workdir
        self._by_input: dict[str, Server] = {}
        self._others: list[Server] = []
        self._counter = 0

    def _new_dir(self, label: str) -> Path:
        self._counter += 1
        directory = self._workdir / f"{self._counter:03d}-{label}"
        directory.mkdir()
        return directory

    def _binary(self) -> Path:
        binary = server_binary()
        if not binary.is_file():
            pytest.fail(
                f"fauxchange binary not found at {binary}. "
                "Build it first (cmake --build build) or set FAUXCHANGE_BIN.",
                pytrace=False,
            )
        return binary

    def __getitem__(self, name: str) -> Server:
        """The shared server of start-up input A, B, C, N1 or N0 (design.md 6.2)."""
        if name not in ALL_INPUTS:
            raise KeyError(name)
        if name not in self._by_input:
            self._by_input[name] = self.new(
                f"start-up input {name}", lambda port: json.dumps(startup_config(name, port))
            )
        return self._by_input[name]

    def new(self, label: str, config_text_for_port: Callable[[int], str]) -> Server:
        """A server of its own, with a config file written for a free port. Not started yet."""
        binary = self._binary()
        directory = self._new_dir("server")
        port = free_port()
        config_text = config_text_for_port(port)
        config_path = directory / "config.json"
        config_path.write_text(config_text, encoding="utf-8")
        server = Server(
            label,
            [str(binary), "--config", str(config_path)],
            port,
            directory / "server.log",
            config_path=config_path,
        )
        self._others.append(server)
        return server

    def new_for_input(self, name: str) -> Server:
        """A server of its own for a start-up input, for tests that stop and restart it."""
        if name not in ALL_INPUTS:
            raise KeyError(name)
        return self.new(
            f"start-up input {name} (own process)",
            lambda port: json.dumps(startup_config(name, port)),
        )

    def from_command(self, label: str, command: list[str], port: int, cwd: Path) -> Server:
        """A server started by a command the test gives in full (AC-37)."""
        server = Server(label, command, port, self._new_dir("command") / "server.log", cwd=cwd)
        self._others.append(server)
        return server

    def run_until_exit(self, label: str, config_text_for_port: Callable[[int], str]) -> Exit:
        """Start a server that is expected to refuse its config, and return how it ended.

        Fails the test if the server accepts a connection instead, or does not end in time.
        """
        binary = self._binary()
        directory = self._new_dir("refused")
        port = free_port()
        config_text = config_text_for_port(port)
        config_path = directory / "config.json"
        config_path.write_text(config_text, encoding="utf-8")
        log_path = directory / "server.log"

        with log_path.open("wb") as log_file:
            process = subprocess.Popen(
                [str(binary), "--config", str(config_path)],
                stdout=log_file,
                stderr=subprocess.STDOUT,
            )
        try:
            deadline = time.monotonic() + START_TIMEOUT_S
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    output = log_path.read_text(encoding="utf-8", errors="replace")
                    return Exit(process.returncode, output, config_text)
                if port_accepts_connections(port):
                    pytest.fail(
                        f"{label}: the server accepted a connection, so it accepted this "
                        f"config: {config_text}",
                        pytrace=False,
                    )
                time.sleep(0.02)
            pytest.fail(
                f"{label}: the server neither exited nor listened within "
                f"{START_TIMEOUT_S:.0f} seconds. config: {config_text}",
                pytrace=False,
            )
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()

    def close(self) -> None:
        for server in self._others:
            server.close()


class OwnServers:
    """Servers that belong to one test. Each is stopped when the test ends."""

    def __init__(self, servers: Servers) -> None:
        self._servers = servers
        self._mine: list[Server] = []

    def _keep(self, server: Server) -> Server:
        self._mine.append(server)
        return server

    def for_input(self, name: str) -> Server:
        """A separate process for start-up input A, B, C, N1 or N0."""
        return self._keep(self._servers.new_for_input(name))

    def for_config(self, label: str, config_text_for_port: Callable[[int], str]) -> Server:
        """A separate process for a config the test writes."""
        return self._keep(self._servers.new(label, config_text_for_port))

    def from_command(self, label: str, command: list[str], port: int, cwd: Path) -> Server:
        """A process started by a command the test gives in full."""
        return self._keep(self._servers.from_command(label, command, port, cwd))

    def close(self) -> None:
        for server in self._mine:
            server.close()
