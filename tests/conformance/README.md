# Conformance tests

**No scripts exist yet.** They are Phase 2 work; see [`docs/PLAN.md`](../../docs/PLAN.md).

The idea: send the same request to the Binance Spot Testnet and to a local fauxchange
server, then compare the *shapes* of the two responses, meaning keys and value types but not
values. A difference is either a bug in fauxchange or a documented exception in
[`docs/COMPATIBILITY.md`](../../docs/COMPATIBILITY.md).

Unlike everything else in this repository, these scripts talk to a real external service.
They are run by hand, never as part of the normal test suite or CI.

## Before writing them

- The Testnet (`https://testnet.binance.vision`) returned **HTTP 451, "Service unavailable
  from a restricted location"** from the machine this project was started on (2026-12-13).
  Check that it is reachable from where the scripts will run.
- For public endpoints there is an alternative that was reachable from the same machine:
  the market-data-only host `https://data-api.binance.vision`. It serves the live exchange's
  public data, so it can confirm response shapes for ping, time, exchangeInfo, depth, trades
  and bookTicker. It cannot help with signed endpoints.
- Signed endpoints need Testnet API keys. Read them from environment variables and never
  commit them.
