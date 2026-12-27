#!/usr/bin/env python3
"""Record a bounded Coinbase Advanced Trade level2 session plus REST book snapshots.

Uses the public `level2` channel, which needs no API key. Every websocket message
is written in arrival order with its `sequence_num`. The channel's first message
is a full snapshot at a known sequence, so that snapshot is the sequenced seed for
reconstruction.

REST book snapshots carry no sequence number, so they are timestamped only and are
used to validate by time, not by sequence.

Dependencies: websocket-client and certifi (pip install websocket-client certifi).

Output, in the chosen directory:
    level2.jsonl        every websocket message, with local receive time
    rest_start.json     REST book taken once the subscription is confirmed
    rest_mid.json       REST book taken at the midpoint of the window
    rest_end.json       REST book taken at the end of the window
    manifest.json       product, window, message counts, and first and last sequence
"""

import argparse
import json
import os
import ssl
import sys
import time
import urllib.request
from datetime import datetime, timezone

import certifi
import websocket

WS_URL = "wss://advanced-trade-ws.coinbase.com"
REST_URL = "https://api.coinbase.com/api/v3/brokerage/market/product_book"
SSL_CONTEXT = ssl.create_default_context(cafile=certifi.where())


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


def fetch_book(product: str, limit: int = 1000) -> dict:
    url = f"{REST_URL}?product_id={product}&limit={limit}"
    with urllib.request.urlopen(url, timeout=30, context=SSL_CONTEXT) as response:
        body = json.load(response)
    body["captured_at"] = utc_now()
    return body


def write_json(path: str, value: dict) -> None:
    with open(path, "w") as f:
        json.dump(value, f)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--product", default="BTC-USD")
    parser.add_argument("--minutes", type=float, default=30.0)
    parser.add_argument("--out", default="data/coinbase-btc-usd")
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)
    window_seconds = args.minutes * 60

    ws = websocket.create_connection(WS_URL, timeout=30, sslopt={"ca_certs": certifi.where()})
    # Heartbeats keep the connection alive when a product is quiet.
    ws.send(json.dumps({"type": "subscribe", "product_ids": [args.product], "channel": "level2"}))
    ws.send(json.dumps({"type": "subscribe", "product_ids": [args.product], "channel": "heartbeats"}))

    counts: dict[str, int] = {}
    first_sequence = None
    last_sequence = None
    started = time.monotonic()
    started_at = utc_now()
    snapshots: dict[str, dict] = {}
    mid_taken = False
    start_taken = False

    with open(os.path.join(args.out, "level2.jsonl"), "w") as out:
        while time.monotonic() - started < window_seconds:
            message = json.loads(ws.recv())
            channel = message.get("channel", "unknown")
            counts[channel] = counts.get(channel, 0) + 1

            if channel == "error":
                sys.exit(f"websocket error: {message}")

            if "sequence_num" in message:
                sequence = message["sequence_num"]
                first_sequence = sequence if first_sequence is None else first_sequence
                last_sequence = sequence

            # Take the first REST book once the subscription is confirmed.
            if channel == "subscriptions" and not start_taken:
                snapshots["start"] = fetch_book(args.product)
                write_json(os.path.join(args.out, "rest_start.json"), snapshots["start"])
                start_taken = True

            if start_taken and not mid_taken and time.monotonic() - started >= window_seconds / 2:
                snapshots["mid"] = fetch_book(args.product)
                write_json(os.path.join(args.out, "rest_mid.json"), snapshots["mid"])
                mid_taken = True

            out.write(json.dumps({"received_at": utc_now(), "message": message}) + "\n")

    ws.close()
    snapshots["end"] = fetch_book(args.product)
    write_json(os.path.join(args.out, "rest_end.json"), snapshots["end"])

    manifest = {
        "product": args.product,
        "venue": "coinbase-advanced-trade",
        "channels": ["level2", "heartbeats"],
        "window_started_at": started_at,
        "window_ended_at": utc_now(),
        "window_minutes": args.minutes,
        "message_counts": counts,
        "first_sequence_num": first_sequence,
        "last_sequence_num": last_sequence,
        "rest_snapshots": {name: snap["captured_at"] for name, snap in snapshots.items()},
        "rest_snapshots_have_sequence": False,
    }
    write_json(os.path.join(args.out, "manifest.json"), manifest)
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
