# Client-library compatibility tests

These tests run real, unmodified client libraries against a local fauxchange server. They
are the check behind the project's main claim: a bot changes its base URL and nothing else.

| Library | Version tested |
|---|---|
| ccxt | 4.5.97 |
| python-binance | 1.0.38 |

## Run

Build the server first, then:

```sh
python3 -m venv tests/compat/.venv
tests/compat/.venv/bin/pip install -r tests/compat/requirements.txt
tests/compat/.venv/bin/python -m pytest tests/compat -v
```

The tests start `build/bin/fauxchange` themselves on a free port. Set `FAUXCHANGE_BIN` to
test a binary somewhere else.

### Tests that waited for the engine

The order-book tests (`test_depth_ccxt.py`, `test_depth_python_binance.py`, ticket
0001-depth) ask for `GET /api/v3/depth` on a server that holds a seeded book. Such a server
could not start until `OrderBook::add()` and `OrderBook::depth()` existed, so the tests
marked `waits_for_engine` could not pass until then. That was the expected state: they were
not skipped and not made to pass by other means. Both methods were written on 2026-12-28, and
the marked tests pass since. CI runs this directory and `tests/conformance` on Linux and on
macOS for every pull request and every push to `main`
([`.github/workflows/ci.yml`](../../.github/workflows/ci.yml), step "Black-box tests"); the
first run with that step, on 2026-12-28, passed with every test passing on both. The marker
keeps its name and marks the tests that need a seeded book. What must pass today is the whole
directory:

```sh
tests/compat/.venv/bin/python -m pytest tests/compat -v
```

Add `-m "not waits_for_engine"` to run only the tests that need no seeded book.

A second marker, `unverified`, is on tests whose expected value rests on a choice the
official API docs do not settle; the docstring names the entry of the ticket's spec. The
expected order-book levels come from the spec, through `tests/conformance/depth_spec.py`,
and never from a server's answer. The raw-HTTP tests of the same endpoint are in
[`tests/conformance`](../conformance/README.md).

## Rules for tests in this directory

- Use the library the way a bot author would. Changing the base URL is the only allowed
  adjustment; if a test needs more than that, it has found an incompatibility, and that goes
  in `docs/COMPATIBILITY.md`.
- Never reach the real exchange. `conftest.py` blocks every non-loopback host, so a client
  left on its default URL fails the test instead of sending a request to production.

## Pointing each library at fauxchange

**ccxt** keeps one base URL per API family. Replace the host in each:

```python
exchange = ccxt.binance()
exchange.urls["api"] = {
    name: re.sub(r"^https?://[^/]+", "http://127.0.0.1:8080", url)
    for name, url in exchange.urls["api"].items()
}
```

**python-binance** has one base URL attribute. Pass `ping=False`, because the constructor
otherwise pings the real exchange before the URL can be changed:

```python
client = Client(api_key, api_secret, ping=False)
client.API_URL = "http://127.0.0.1:8080/api"
```
