# Test fixtures

Recorded and hand-written market data that the tests replay. Nothing here is read at run
time by the server; the viewer's DEMO mode is the only program that opens these files.

## File format

JSON Lines, one record per line. Blank lines and lines that start with `#` are ignored.
The reader and writer are `src/feed/fixture.hpp`.

```
{"kind":"meta","format":1,"exchange":"...","symbol":"...","synthetic":false,"description":"..."}
{"kind":"stream","t":1797198038614681,"data":{ ...one WebSocket text frame... }}
{"kind":"snapshot","t":1797198039266657,"limit":5000,"data":{ ...one REST depth response... }}
```

- The first record is always `meta`.
- `t` is when the message was received, in microseconds since the Unix epoch.
- `data` is always the last key, and its value is the message exactly as the exchange sent
  it, byte for byte. Tests parse it with the same parser the live feed uses.
- `limit` on a snapshot is the `limit` the depth request asked for.

## Recorded

| File | What it is |
| --- | --- |
| `binance_us_btcusdt_2026-12-13.jsonl` | 119 seconds of BTCUSDT from binance.us, recorded on 2026-12-13 with `tools/capture`: 349 depth diffs (`btcusdt@depth@100ms`), 11 trades (`btcusdt@trade`), and 12 depth snapshots. |

The first snapshot (`limit` 5000) was requested right after the first diff arrived and is
the one a book syncs from. The other eleven (`limit` 100) were fetched ten seconds apart.
They are reference points: the exchange's own statement of the top 100 levels at that update
ID. In this recording all eleven fall on an update ID where a diff ends, and there are no
gaps in the update IDs.

It holds public market data only. No account, key, or order of ours is in it.

To record another one:

```sh
./build/bin/capture --config config/viewer.example.jsonc --symbol BTCUSDT \
    --seconds 120 --snapshot-every 10 --snapshot-limit 100 \
    --out tests/fixtures/<name>.jsonl
```

A new recording will not pass `test_book_sync.cpp` as it stands: that test states this
file's diff count, final update ID, and final best prices.

## Synthetic

Hand-written, a few records each, with `"synthetic": true` in the meta line and
`"exchange": "synthetic"`. Each one sets up a single situation. The comments inside the file
say what every record is for, and the tests refer to records by number, counting from 0 and
skipping the meta line.

| File | Situation |
| --- | --- |
| `synthetic/sync_basic.jsonl` | The documented procedure from start to finish: buffer, snapshot, discard, bridge, continue. |
| `synthetic/snapshot_too_old.jsonl` | A snapshot older than the first buffered diff, then a usable one. |
| `synthetic/snapshot_ahead.jsonl` | A snapshot newer than everything buffered; diffs it already covers arrive afterwards. |
| `synthetic/gap.jsonl` | Missing update IDs, and the resync that follows. |
| `synthetic/buffered_gap.jsonl` | Update IDs missing among the buffered diffs: a snapshot from before the hole, then one from after it. |
| `synthetic/one_update_missing.jsonl` | Exactly one update ID missing, before the first buffered diff and between two diffs. |
| `synthetic/out_of_order_and_duplicates.jsonl` | Repeated, late, overlapping, and early diffs. |

The prices in these files are made up and so is the symbol (`TESTUSDT`).
