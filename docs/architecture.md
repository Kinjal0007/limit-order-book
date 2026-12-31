# Architecture

The project has two independent parts that share only the basic types, plus the programs that drive them.

- **Matching engine:** an order-level book. Each resting order is tracked by id, and each price holds a queue of orders.
- **Market-data reconstruction:** a price-level book rebuilt from a recorded Coinbase Advanced Trade `level2` session. The venue sends no order ids at this level, so it keeps one total size per price.

## Components and how they connect

```mermaid
flowchart TB
  subgraph shared["Shared types"]
    types["types.hpp<br/>Price, Qty, OrderId, Side, Trade"]
  end

  subgraph engine["Matching engine (order level)"]
    book["OrderBook<br/>add, cancel, modify, queries"]
    level["PriceLevel<br/>intrusive FIFO queue"]
    trades["TradeList<br/>first 4 trades inline"]
    pool[("pmr pool<br/>order and level nodes")]
    book --> level
    book --> trades
    book -. allocates from .-> pool
  end

  subgraph recon["Market-data reconstruction (price level)"]
    reader["level2_reader<br/>parse_level2_line, decimal_to_units"]
    msg["Level2Message<br/>sequence, snapshot, changes"]
    lbook["LevelBook<br/>size per price, apply_message"]
    seq["SequenceTracker<br/>gap detection"]
    rec["LevelReconstructor<br/>seed, apply, gap reseed"]
    replay["replay_stream<br/>counts, seed points"]
    rest["rest_validation<br/>parse_rest_book, validate_stream"]
    reader --> msg
    msg --> lbook
    rec --> reader
    rec --> seq
    rec --> lbook
    replay --> rec
    rest --> rec
    rest --> lbook
  end

  book --> types
  level --> types
  trades --> types
  reader --> types
  lbook --> types

  subgraph programs["Programs and tests"]
    cli["lob_replay<br/>tools/replay.cpp"]
    bench["lob_bench<br/>bench/lob_bench.cpp"]
    workload["SyntheticWorkload<br/>bench/workload.cpp"]
    hist["LatencyHistogram<br/>bench/latency_histogram.hpp"]
    tests["GoogleTest suites<br/>tests/*.cpp"]
    bench --> book
    bench --> workload
    bench --> hist
    workload --> book
    cli --> replay
    cli --> rest
    tests --> book
    tests --> rec
  end

  data[("data/coinbase-btc-usd<br/>level2.jsonl.gz, REST snapshots")]
  data -. read by .-> cli
```

## Reconstruction data flow

```mermaid
flowchart LR
  file["recorded line<br/>(optionally wrapped with received_at)"] --> parse["parse_level2_line"]
  parse -->|"heartbeat or subscription"| skip["NotLevel2"]
  parse -->|"level2 message"| seqcheck{"SequenceTracker<br/>contiguous?"}
  seqcheck -->|"gap or repeat"| clear["clear book<br/>wait for next snapshot"]
  seqcheck -->|"yes"| seeded{"seeded, or a snapshot?"}
  seeded -->|"no"| wait["WaitingForSnapshot"]
  seeded -->|"yes"| apply["LevelBook::apply_message<br/>in place, undo if crossed"]
  apply --> outcome["Applied / OutOfRange / Crossed / OutOfSequence"]
  snap["REST snapshot<br/>at exchange time"] -.-> compare["compare_within_rest_range"]
  apply -.-> compare
```

## Notes

- **Shared types only.** The engine and the reconstruction do not call each other. The reconstruction works on price levels, so it cannot use `OrderBook`, which tracks individual orders.
- **Memory.** `OrderBook` allocates its order and level nodes from a pool owned by the book. `TradeList` keeps the first four trades inline, so typical matches do not allocate.
- **Unused:** `order_event.hpp` (the per-order event type from #16) is no longer used by the reconstruction. It was superseded when the feed changed to `level2`. It can be removed in a cleanup.
- **Recording format.** Lines may be wrapped as `{"received_at": ..., "message": ...}`. `level2_reader` unwraps them.
