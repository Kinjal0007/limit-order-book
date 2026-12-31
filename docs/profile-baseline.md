# Baseline profile (v1 order book)

This records where the time goes in the current book, under the synthetic workload (#28), so the optimization order in Sprint 3 is set by measurement rather than intuition.

## Setup

- Build: Release (`-DCMAKE_BUILD_TYPE=Release`), Apple Clang 16, Apple Silicon Mac.
- Workload: `lob_bench`, seed 7, 50% adds, 40% cancels, 10% market orders, 10% of adds crossing.
- Method: the benchmark was run unpaced (`--rate 50000000`) so the measured loop never waits. The process was sampled for 15 seconds with macOS `sample`. The paced runs were not used for this profile, because at 100k ops/s the loop spends most of its time waiting, which shows up as timing-call samples.
- Limits: one run on a laptop with other applications running. Shares are approximate. Cache-miss counts are not captured here (see below).

## Where the samples went

| Category | Share of samples | What it covers |
|---|---|---|
| Allocator (malloc, free) | ~34% | node allocation and release for orders, map nodes, and hash nodes |
| Book logic | ~23% | `OrderBook::add` and `cancel`, `PriceLevel` links, `std::map` and `unordered_map` operations |
| Workload generation | ~22% | the random number generator and operation selection (harness, not book) |
| Timing calls | ~19% | clock reads per operation (harness, not book) |
| Other | ~2% | |

Excluding the harness (workload and timing, about 41% of samples), the book's own work splits roughly 60% allocation and 40% book logic.

## Findings

1. **Allocation is the largest cost.** Every resting order is a heap node in an `unordered_map`, and every price level is a node in a `std::map`. Adding and cancelling churn these allocations constantly. This points to #31 (object pool) first.
2. **Ordered-map traversal and rebalancing are the next cost.** The price levels live in `std::map`, and each insert and removal of a level rebalances the tree. This points to #30 (array of levels) as the next candidate.
3. **Cancels are a large share of book work.** The cancel path does a hash lookup, an unlink, and a level removal. Its cost is dominated by the hash table and the allocator, not the link updates.
4. **Not yet known:** how much of the cost is cache misses. Allocation and pointer chasing suggest misses, but the Mac profile can't count them. That needs `perf stat` on Linux (see below).

## Prioritized optimization list

1. **#31, object pool for orders and levels.** Targets the largest cost, the allocator. Expected to matter most.
2. **#30, array of levels.** Replaces the ordered map for price levels. Worth doing after the pool, and then re-profiled.
3. **#32, cached best bid and offer.** Lower priority: `best_bid()` and `best_ask()` are already a single map lookup, so this is expected to help little. Re-check after #30.
4. **#33, cache locality.** Decide after the Linux cache-miss counts are in. Close it if the misses are not significant.

Each optimization is judged against the #26 harness with the same seed, and any change must keep the invariant tests and the differential test passing.

## Still needed (Linux, `perf`)

- `perf stat -e cycles,instructions,cache-misses,L1-dcache-load-misses ./lob_bench --rate 50000000 --seed 7`
- `perf record -g ./lob_bench ... && perf report`

These results are the basis for deciding whether #33 is worth doing.

## After the object pool (#31)

The order table and the two price-level maps now draw their nodes from a `std::pmr::unsynchronized_pool_resource` owned by the book. Freed nodes are reused, so the steady-state add and cancel paths do not call the system allocator.

| Measure | Before | After |
|---|---|---|
| Allocator share of unpaced samples | ~32% | ~5% |
| Paced p50 (100k ops/s, 5 runs) | 290–292 ns | 250 ns |
| Paced p90 (100k ops/s, 5 runs) | 416 ns | 332–334 ns |
| Paced p99.9 | 2–9 ms | 26 µs–121 ms (one run much worse) |

The median and p90 improved consistently. The tail is still dominated by background load on the laptop, so no tail claim is made here. The residual ~5% of allocator samples is not yet traced to a source.

## Residual allocation, traced (#31)

Counting every `operator new` call in a steady-state run (200,000 operations after 200,000 warm-up operations, seed 7):

| Operation | Operations | Allocations (pool only) | Allocations (inline trade list) |
|---|---|---|---|
| add | 92,773 | 0 | 0 |
| match | 27,859 | 37,891 | 30 |
| cancel | 79,368 | 0 | 0 |

The residual ~5% in the profile came from the trade vector returned by each operation. Each match allocated, and most matches trade only one or two times. `TradeList` stores the first four trades inline, so matches no longer allocate. The 30 remaining allocations most likely come from matches that produce more than four trades, which spill to a vector; this is an inference from the design, not separately measured.

Paced, 100k ops/s, 5 runs, after the inline trade list: p50 208–209 ns, p90 332–334 ns, p99.9 5–28 µs in four runs (one run at about 8 ms). The median keeps improving; the tail is still noisy on this laptop.

## Array of levels (#30)

`OrderBook` now keeps each side's price levels in a `PriceArray`: one slot per tick in the configured range, with the best price cached. Finding a level is an index, not a tree walk. When the best level empties, the next best is found by scanning toward the worse prices, which is bounded by the range. The `std::map` version remains on `main` for comparison.

Paced, 100k ops/s, seed 7, 5 runs, same machine state as the previous measurements:

| Measure | Tree (`std::map`) | Array |
|---|---|---|
| p50 | 208–209 ns | 208–209 ns |
| p90 | 332–334 ns | 290–292 ns |
| p99.9 | 5–28 µs (one run ~8 ms) | 9–37 ms |

The median is unchanged and p90 improves consistently. The p99.9 values are not comparable across the two batches because background load changed between them, so no tail win or loss is claimed. The array makes level access O(1); the scan cost on emptying the best level is bounded by the price range and was not separately measured.

## Inline trade capacity (#31, closed)

Raising `TradeList`'s inline capacity from four to eight removes the remaining match allocations on this workload: matches go from 30 allocations to 0 in 200,000 steady-state operations (seed 7). Paced, 100k ops/s, five runs: p50 208–209 ns and p90 290–292 ns, the same as the array-of-levels version, so there is no latency cost from the larger result object. Matches with more than eight trades would still allocate; this workload never produced one.
