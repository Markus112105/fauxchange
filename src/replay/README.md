# src/replay

Record and replay. **Nothing is implemented here yet**; this is Phase 4 of
[`docs/PLAN.md`](../../docs/PLAN.md).

Planned contents:

- **Recorder**: a separate binary that captures public depth and trade streams into a log.
- **Log format**: versioned, compact binary, with a dump tool.
- **Replay driver**: advances a `VirtualClock` (`src/common/clock.hpp`) through the log and
  re-emits market data.
- **Fill model**: decides how user orders fill against the recording. See
  [`docs/FILL_MODEL.md`](../../docs/FILL_MODEL.md).

No interfaces are declared here on purpose. The fill model's shape depends on questions that
are still open, and a guessed interface would only get in the way.
