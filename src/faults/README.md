# src/faults

Fault injection. **Nothing is implemented here yet**; this is Phase 5 of
[`docs/PLAN.md`](../../docs/PLAN.md).

Planned: added latency on REST and WebSocket, dropped WebSocket messages, forced
disconnects, depth sequence gaps, HTTP 429 and 418 with `Retry-After`, delayed or duplicated
execution reports, and rejected orders. Faults are driven by config and by a local admin
endpoint that is separate from the Binance-compatible API, and all randomness is seeded so
a failing scenario can be reproduced exactly.
