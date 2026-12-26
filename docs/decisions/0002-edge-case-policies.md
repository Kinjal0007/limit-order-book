# 0002: Edge-case policies

Status: Accepted

## Context

Several boundary behaviors of the order book were left implicit. Issue #11 asks for each one to be decided, written down, and tested, so that they are intentional rather than accidental.

## Decisions

1. **Self-trade.** The v1 book has no account ids, so it cannot tell whether two orders belong to the same owner. An incoming order matches any resting order on the opposite side that its price allows, regardless of who placed it. Self-trade prevention is deferred until account ids exist.

2. **Zero quantity.** An order with zero quantity is rejected with `Status::InvalidQuantity` and never reaches the book. The same applies to `modify` with a new quantity of zero.

3. **Negative quantity.** `Qty` is unsigned, so a negative quantity cannot be passed to the book. The type makes this case impossible.

4. **Negative or out-of-range price.** A price outside `[min_price, max_price]` from `BookConfig` is rejected with `Status::InvalidPrice`. Whether a negative price is valid depends on the configured range. The engine does not add a separate rule for sign.

5. **Duplicate id on add.** An id that is currently resting is rejected with `Status::DuplicateId`, and the book is unchanged.

6. **Id reuse.** An id becomes free again once its order leaves the book, either by being fully filled or by being cancelled. Reusing it is allowed.

7. **Market order with no opposite liquidity.** The order is accepted with no trades and does not rest. Its quantity is dropped.

8. **Cancel or modify on a filled or unknown id.** `cancel` returns `false`. `modify` returns `Status::NotFound`. Neither changes the book.

## Consequences

- Each policy has a test in `tests/edge_cases_test.cpp`.
- Changing any of these later means updating this record and its test together.
