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
- `rest_start.json`, `rest_mid.json`, `rest_end.json`: REST `product_book` snapshots at the start, midpoint, and end of the window. These carry no sequence number, so they validate by time only.
- `level2.jsonl`: the raw recording, one message per line with its local receive time. It is about 79 MB and is not committed. Regenerate it with the command below.

### Reproducing the capture

```sh
pip install websocket-client certifi
python3 tools/capture_coinbase.py --product BTC-USD --minutes 30 --out data/coinbase-btc-usd
```

The raw file will differ on each run, because the market moves. The sequence numbers, the snapshot format, and the manifest structure will match.

### Reading the recording

- The channel's first `snapshot` message is the sequenced seed for reconstruction. (#21)
- Each later `update` carries changes as `[side, price_level, new_quantity]`. A quantity of zero removes the level. (#17, #19)
- Sequence numbers are per connection and count every message, including heartbeats and subscription confirmations. Gaps are detected across the whole stream. (#22)
