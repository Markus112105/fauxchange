# Replay fill model

**Status: planned.** Nothing described here is built. The fill model is Phase 4 work and is
written by the project owner; this file records the intended model and the questions that
have to be answered before it can be implemented. See [PLAN.md](PLAN.md), Phase 4.

## The problem

In replay mode the market is a recording. Depth diffs and trades from a real trading day are
played back on a virtual clock, and a user's bot places orders as if that day were happening
now. The fill model decides when, and for how much, those orders fill.

The recording cannot react to the user. The people who traded that day did not see the
user's orders, so any answer is an approximation. The aim is a model that is simple,
deterministic, and honest about where it is wrong.

## The planned model

1. **Marketable user orders walk the replayed book.** A market order, or a limit order that
   crosses the spread, fills against the recorded resting liquidity at the moment it
   arrives: best price first, level by level, up to its limit price.
2. **Resting user orders fill when recorded trades cross their price.** A user's bid at 100
   fills when the recording shows trades happening at or through 100.
3. **User orders do not alter recorded history.** The replayed depth and trade streams are
   re-emitted exactly as recorded. A user order never removes liquidity from the recording,
   never appears in the replayed book, and never changes a recorded trade.

## Known limits

These are properties of the approach, not bugs to fix later. The README must state them
when replay ships.

- **No market impact.** In reality a large order moves the price and other participants
  respond. Here the recording carries on as if the order never happened. Results for orders
  that are large relative to the book are optimistic.
- **Queue position is approximated.** The recording shows the total quantity at each price,
  not the individual orders or where a new order would stand among them. Whether a resting
  order would have been filled by a given trade can only be estimated.
- **Liquidity can be used twice.** Because user orders do not consume recorded liquidity,
  two user orders can fill against the same resting quantity unless the model tracks it.
- **Recorded data has its own gaps.** Depth diffs arrive in batches (100 ms or 1 s), so the
  book between two diffs is not known exactly.

## Open questions

1. **Queue position for resting orders.** Options, roughly from most optimistic to most
   conservative: fill on any trade at the order's price; fill only when a trade prints
   *through* the price; assume the order joins the back of the queue with the level's
   quantity at placement time ahead of it, and count down as trades print at that price.
   Should cancellations ahead in the queue count? The recording cannot say which orders were
   canceled.
2. **Touch versus cross.** Does a trade exactly at the order's price fill it, or only a
   trade beyond it? This is the single choice that most changes results for market-making
   bots.
3. **Fill size.** When a recorded trade fills a resting user order, is the fill capped by
   the recorded trade's quantity? By what is left after the queue ahead is served?
4. **Reusing liquidity.** After a marketable user order takes the best ask, can the next
   user order take the same quantity? If consumed liquidity is tracked, when does it come
   back: at the next depth update for that level, or never?
5. **Users against each other.** With two bots connected in replay mode, can they trade
   with each other, or does each only see the recording?
6. **What the user sees.** Do a user's own resting orders appear in the depth stream sent to
   that user? Real exchanges show them; rule 3 above says the replayed streams are untouched.
7. **Same-timestamp ordering.** When a user order and a recorded event carry the same
   virtual time, which is applied first? It has to be a fixed rule, or replay is not
   deterministic.
8. **Latency.** Is there a configurable delay between a request arriving and the order
   reaching the book? Without one, bots get zero-latency fills that no real connection gives.
9. **Clocks.** Signed requests carry the bot's own timestamp. In replay the server's time is
   the recorded day. See open decision 6 in [DESIGN.md](DESIGN.md#open-decisions).
10. **Gaps in the recording.** If the recorder flagged a sequence gap, does replay stop,
    resynchronize from the next snapshot, or pass the gap on to clients as a fault?
11. **Fees.** Are commissions modeled, and at what rate?

## Data source

Binance's public data downloads (`data.binance.vision`) offer klines, trades and aggregate
trades for spot. They do not include depth diffs or order book snapshots, so they cannot
drive this model. The recorder planned for Phase 4 is the only source of replayable data,
and it can only capture from the moment it is started: a past day that nobody recorded
cannot be replayed.

## Determinism requirement

Whatever the answers above, the model must satisfy the Phase 4 exit test: the same log and
the same user orders produce the same final state hash on every run, on Linux and macOS.
That rules out anything that depends on wall-clock time, thread scheduling, or unseeded
randomness.
