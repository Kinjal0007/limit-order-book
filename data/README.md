# Market data

## coinbase-btc-usd

A bounded recording of the Coinbase Advanced Trade public `level2` channel, for BTC-USD.

| Field | Value |
|---|---|
| Venue | Coinbase Advanced Trade (public, no API key) |
| Websocket | `wss://advanced-trade-ws.coinbase.com` |
| Channels | `level2`, `heartbeats` |
| Product | BTC-USD |
| Window | 30 minutes, from 2026-12-27 11:28:25 UTC to 11:58:25 UTC |
| Sequence numbers | first 0, last 35229, contiguous (no gaps or duplicates) |
| Messages | 33,428 level2, 1,800 heartbeats, 2 subscription confirmations |

### Files

- `manifest.json`: the capture parameters and counts above.
- `rest_start.json`, `rest_mid.json`, `rest_end.json`: REST `product_book` snapshots at the start, midpoint, and end of the window. They carry no sequence number. Align them by `pricebook.time`, the exchange's clock, not by `captured_at`, which is the local clock and can be up to about 1.3 s later.
- `level2.jsonl.gz`: the raw recording, gzipped (about 5 MB, 79 MB uncompressed), one message per line with its local receive time. Decompress with `gunzip -k`, which keeps the `.gz` file. The uncompressed file is gitignored.

### Reproducing the capture

```sh
pip install websocket-client certifi
python3 tools/capture_coinbase.py --product BTC-USD --minutes 30 --out data/coinbase-btc-usd
```

A new run will differ, because the market moves. Its sequence numbers, snapshot format, and manifest structure will match.

### Reading the recording

- The channel's first `snapshot` message is the sequenced seed for reconstruction. (#21)
- Each later `update` carries changes as `[side, price_level, new_quantity]`. A quantity of zero removes the level. (#17, #19)
- Sequence numbers are per connection and count every message, including heartbeats and subscription confirmations. Gaps are detected across the whole stream. (#22)
