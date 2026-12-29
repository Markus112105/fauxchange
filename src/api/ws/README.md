# src/api/ws

WebSocket servers. **Nothing is implemented here yet**; this is Phase 3 of
[`docs/PLAN.md`](../../../docs/PLAN.md).

Planned:

- The market stream server: `<symbol>@depth`, `<symbol>@trade`, `<symbol>@bookTicker`, on
  raw (`/ws/<streamName>`) and combined (`/stream?streams=...`) endpoints.
- A small WebSocket API endpoint (`/ws-api/v3`) for user data subscriptions. Binance removed
  the listenKey mechanism in February 2026, so user data can no longer be delivered through
  the stream server. Details are in
  [`docs/COMPATIBILITY.md`](../../../docs/COMPATIBILITY.md#user-data-stream).
