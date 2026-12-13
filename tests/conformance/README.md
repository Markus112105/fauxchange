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
  If it does not serve the place the scripts would run from, the scripts are not run from
  there. This project does not use or document ways around a regional block; how the
  signed-endpoint check gets done in that case is the owner's decision.
- The market-data-only host `https://data-api.binance.vision` answered public requests from
  the same machine (ping, time, and the public market-data endpoints). It serves the live
  exchange's public data and cannot help with signed endpoints. Whether to rely on it from
  a location the main API declines is the owner's call.
- Signed endpoints need Testnet API keys. Read them from environment variables and never
  commit them.
