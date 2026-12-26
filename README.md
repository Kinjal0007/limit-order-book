# limit-order-book

A limit order book and matching engine in C++20. Version 1.0.0 covers the core book: resting orders, matching, cancel, and modify, with the invariants checked by tests.

## What v1 does

- **Order types:** limit orders, which rest any unfilled remainder, and market orders, whose unfilled remainder is dropped.
- **Matching:** an incoming order consumes the opposite side from the best price outward, oldest order first within a level. Each trade happens at the resting order's price.
- **Queue priority:** a size decrease at the same price keeps queue position. A reprice or size increase goes to the back of its level.
- **Prices** are integer ticks inside a range set when the book is created. Quantities are unsigned integers. See `docs/decisions/0001-price-representation.md`.
- **Edge cases** are defined in `docs/decisions/0002-edge-case-policies.md`.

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

## Invariants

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

## Out of scope for v1

- **Speed:** there are no latency benchmarks or performance targets yet. Those are planned for a later version.
- **Market data:** the book does not read or reconstruct any exchange feed. Feed reconstruction is planned for a later version.
- **Other order types:** no stop orders, iceberg orders, or time-in-force options.
- **Self-trade prevention:** v1 has no account ids, so orders from the same owner can match.
- **Persistence and threading:** the book is in memory and single-threaded.

## Project layout

- `include/lob/`: public headers
- `src/`: implementation
- `tests/`: GoogleTest test sources, registered with CTest
- `docs/decisions/`: recorded design decisions
- `CMakeLists.txt`: build configuration

## Contributing

Update the documentation in the same change as the code it describes.
