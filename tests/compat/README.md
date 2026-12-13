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
