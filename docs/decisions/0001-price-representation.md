# 0001: Price representation

Status: Proposed

## Context

Every module in the engine handles prices: the order types, the book's price levels, the matching logic, and the feed reconstruction. The representation affects all of them, so it has to be decided before the core types (#2) are written.

Exchange feeds send prices as decimal strings, such as `"64250.01"`. Floating-point values can't represent most decimal prices exactly, and equality checks on them are unreliable. A price level is a map key, so it must compare exactly.

## Decision

1. **Prices are integers counted in ticks.** A price is a signed 64-bit integer, `Price`, holding the number of ticks above zero. The engine never stores a `double` or a decimal string as a price.
2. **The tick size is a constructor parameter of the order book.** The book is created with a tick size, expressed in the quote currency's smallest unit (for example, cents or satoshis). The tick size is not a global constant, so different instruments can use different increments.
3. **The valid price range is fixed by the constructor.** A price is valid when it lies in `[min_price, max_price]`, both given in ticks. Zero and negative prices are never valid.
4. **Out-of-range prices are rejected, not clamped.** `add()` and `modify()` return an error result for an invalid price, and the book does not change. The error is returned as a value, not thrown, so the hot path has no exception handling cost.
5. **Conversion to and from decimal happens at the boundary only.** The feed reader converts incoming decimal prices to ticks using the tick size. Output and display convert ticks back to decimal. Conversion does not happen inside the matching logic.

## Consequences

- Price comparisons, map keys, and level arithmetic are exact integer operations.
- A price that is not a multiple of the tick size can't be produced inside the engine. The feed reader must reject or round such prices before they reach the book. The rejection policy belongs to #16 and #17.
- The type alias for `Price` in #2 follows this record. Any change to the representation requires a new decision record that supersedes this one.
- The price range is a constructor input, so the engine can run with different limits in tests and in production without a rebuild.

## Alternatives considered

- **`double`:** rejected. Binary floating point can't represent most decimal prices exactly, and equality on a map key becomes unreliable.
- **Decimal strings or a fixed-point decimal class:** rejected. Comparisons and arithmetic are slower, and the matching logic gains no benefit from keeping the decimal form.
- **Hard-coded tick size:** rejected. It ties the engine to one instrument and makes tests that use other increments harder to write.
- **Clamping out-of-range prices:** rejected. It silently changes the order the caller sent, which hides bugs.

## Open questions

- The concrete `min_price` and `max_price` defaults. These are set when the constructor is written in #3.
- Whether the error result is an enum or a small struct carrying the offending value. This is decided in #3.
