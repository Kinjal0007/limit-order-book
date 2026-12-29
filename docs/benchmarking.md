# Benchmarking

`lob_bench` measures the order book under a fixed-rate workload and prints a percentile table.

## Running it

Build in Release. A Debug build runs the invariant checks after every operation, so its numbers are not representative, and the program warns when it is built that way.

```sh
cmake -B build-rel -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel --target lob_bench
./build-rel/lob_bench --seconds 10 --warmup-seconds 2 --rate 100000 --seed 7 --pin 2
```

Options:
- `--rate`: operations per second. The workload is scheduled at this rate.
- `--seconds`, `--warmup-seconds`: total run length, and the part at the start that is not recorded.
- `--seed`: the workload seed. The same seed gives the same operation sequence.
- `--pin CPU`: pins the benchmark thread to a CPU (Linux only).
- `--csv`: prints CSV for diffing between runs.

## What is measured

- Each latency runs from the operation's **scheduled** start to its completion. A slow operation therefore delays the ones behind it, and their latency includes the wait. This avoids coordinated omission.
- Operations are classed as `add` (rests without trading), `match` (produced at least one trade), and `cancel`. `all` covers everything.
- Percentiles come from a log-linear histogram with 128 sub-buckets per power of two. The error is under 1%.

## Stable numbers

Tail latency is sensitive to the machine. For numbers that can be compared across runs:

1. **Pin the thread** to one core that is not running other work (`--pin`, Linux).
2. **Fix the CPU frequency.** On Linux: `sudo cpupower frequency-set -g performance`. Restore the previous governor afterwards.
3. **Stop other load.** Close browsers, editors, and virtual machines, and avoid running builds during a measurement.
4. **Repeat the run** with the same seed and rate, and compare the tail across runs. Report the spread, not a single run.

On macOS, cores cannot be pinned and the frequency cannot be set. The harness requests the highest QoS class for its thread, which helps only a little. Expect large run-to-run variation on a desktop machine with other applications running. Use a quiet Linux machine for the numbers that are compared.
