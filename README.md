# limit-order-book

A limit order book and matching engine in C++20. Version 2.0.0 covers the core book: resting orders, matching, cancel, and modify, with the invariants checked by tests.

## What it does

Two parts, with different scopes:

- **The matching engine (v1):** an order-level book. Limit orders rest any unfilled remainder, and market orders drop theirs. An incoming order consumes the opposite side from the best price outward, oldest order first within a level. A size decrease at the same price keeps queue position; a reprice or size increase goes to the back of its level. Prices are integer ticks inside a range set when the book is created; quantities are unsigned integers. See `docs/decisions/0001-price-representation.md` and `docs/decisions/0002-edge-case-policies.md`.
- **Market-data reconstruction (v2):** rebuilds a price-level book from a recorded Coinbase Advanced Trade `level2` session, and checks it against REST snapshots. See the next section.

## Reconstruction (v2)

`lob_replay` replays a recording and reports what happened:

```sh
gunzip -k data/coinbase-btc-usd/level2.jsonl.gz
./build/lob_replay data/coinbase-btc-usd/level2.jsonl \
    --rest data/coinbase-btc-usd/rest_start.json \
    --rest data/coinbase-btc-usd/rest_mid.json \
    --rest data/coinbase-btc-usd/rest_end.json
```

It prints the line counts by outcome, the book at each snapshot that seeded it, and the final best prices. With `--rest`, it also compares the rebuilt book with each REST snapshot at its exchange time, and lists any differing levels.

- Exit status is 0 when the replay had no gaps and no rejected messages, 1 when it did, and 2 for bad usage or unreadable input.
- `--price-decimals`, `--size-decimals`, and `--max-price-units` set the venue scale. The defaults match BTC-USD (cents and 10^-8 units), with a range up to 100,000,000.00.

What the reconstruction covers, and what it doesn't:

- **Price levels only.** `level2` carries no order ids, so the reconstructed book has the total size at each price, not the queue of orders. Queue position cannot be checked against live data.
- **Sequence gaps** are detected across the whole stream, including heartbeats. A gap clears the book, which is reseeded from the next snapshot. The venue does not resend a snapshot mid-connection, so a real recovery needs a new connection.
- **REST snapshots** carry no sequence number. They are compared by exchange time, and only within the price range each snapshot covers, since REST lists 1,000 levels per side.
- **Known differences:** on the recorded session, the start snapshot matches exactly, but the mid and end snapshots differ in a few levels (6 and 29). A live run reproduced short bursts of similar differences, so they come from the venue's REST and websocket data disagreeing briefly. The cause is not established.

## Public interface

All of it is in `include/lob/order_book.hpp`.

| Method | Returns |
|---|---|
| `OrderBook(BookConfig)` | Creates a book with a tick size and a price range. There are no defaults. |
| `add(id, side, type, price, qty)` | `AddResult`: a status and the trades produced. A market order passes `std::nullopt` for the price. |
| `cancel(id)` | `bool`: `true` if an order was removed. |
| `modify(id, new_price, new_qty)` | `AddResult`: a status and any trades produced. |
| `best_bid()`, `best_ask()` | `std::optional<Price>`: empty when that side has no orders. |
| `qty_at(side, price)` | Total resting quantity at a price. |
| `find(id)`, `level_at(side, price)` | Read-only views for inspection. |

`Status` values: `Accepted`, `InvalidPrice`, `InvalidQuantity`, `DuplicateId`, `NotFound`.

## Invariants (matching engine)

These are checked by tests in `tests/invariants_test.cpp`, and the book checks its structure after every mutation in Debug builds.

1. The book is never crossed or locked: the best bid is strictly below the best ask.
2. Price-time priority: better prices fill first, and orders within a level fill in arrival order.
3. Shares are conserved across a match.
4. Every resting order is reachable by id, and every id in the lookup maps to a live order.
5. A price level with zero quantity never remains as the best bid or ask.
6. The best bid and ask always equal the real best price on each side, or are empty.

A randomized property test (`tests/property_test.cpp`) checks invariants and share conservation over 100,000 operations. Set `LOB_SEED` to replay a seed it printed.

## Requirements

- CMake 3.24 or newer
- A C++20 compiler (verified with AppleClang 16)
- Git, because GoogleTest is downloaded automatically at configure time

## Build and test

From the project root:

```sh
cmake -B build                 # configure (Debug by default)
cmake --build build            # compile
ctest --test-dir build         # run the tests
```

For an optimized build:

```sh
cmake -B build-rel -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel
ctest --test-dir build-rel
```

The first configure downloads GoogleTest v1.15.2 into `build/_deps/`. Delete the `build/` directory to start clean.

## Out of scope

- **Speed:** there are no latency benchmarks or performance targets yet. Those are planned for a later version.
- **Live feeds:** reconstruction runs on recorded sessions only. There is no live connection or reconnect logic.
- **Order-level reconstruction:** the venue's public `level2` feed is price-level only, so queue position from live data is not reconstructed.
- **Other order types:** no stop orders, iceberg orders, or time-in-force options.
- **Self-trade prevention:** the matching engine has no account ids, so orders from the same owner can match.
- **Persistence and threading:** the book is in memory and single-threaded.

## Project layout

- `include/lob/`: public headers
- `src/`: implementation
- `tests/`: GoogleTest test sources, registered with CTest
- `docs/decisions/`: recorded design decisions
- `CMakeLists.txt`: build configuration

## Contributing

Update the documentation in the same change as the code it describes.
