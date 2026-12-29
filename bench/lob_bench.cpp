// lob_bench: latency of the order book under a fixed-rate workload.
//
// Operations are scheduled at a fixed rate. Each latency is measured from the
// operation's scheduled start, not from when it actually began, so a slow operation
// cannot hide the ones queued behind it (coordinated omission). The first part of the
// run warms the cache and branch predictors and is not recorded.
//
// Usage: lob_bench [--seconds S] [--rate OPS_PER_SEC] [--warmup-seconds S]
//                  [--seed N] [--pin CPU] [--csv]

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#ifdef __linux__
#include <sched.h>
#endif
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

#include "latency_histogram.hpp"
#include "lob/order_book.hpp"
#include "workload.hpp"

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
  double seconds = 10.0;
  double warmup_seconds = 2.0;
  double rate = 200000.0;
  std::uint64_t seed = 1;
  int pin_cpu = -1;  // -1: do not pin
  bool csv = false;
  int add_percent = 50;     // share of operations that add a limit order
  int cancel_percent = 40;  // share that cancel a live order; the rest are market orders
  int cross_percent = 10;   // share of limit adds that cross the book
};

enum class Kind { Add, Match, Cancel, kCount };
const char* kind_name(int k) {
  switch (k) {
    case 0: return "add";
    case 1: return "match";
    case 2: return "cancel";
    default: return "all";
  }
}

constexpr lob::BookConfig kConfig{.tick_size = 1, .min_price = 1, .max_price = 10000};

bool parse(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) throw std::runtime_error(arg + " needs a value");
      return argv[++i];
    };
    if (arg == "--seconds") o.seconds = std::stod(next());
    else if (arg == "--warmup-seconds") o.warmup_seconds = std::stod(next());
    else if (arg == "--rate") o.rate = std::stod(next());
    else if (arg == "--seed") o.seed = std::stoull(next());
    else if (arg == "--pin") o.pin_cpu = std::stoi(next());
    else if (arg == "--csv") o.csv = true;
    else if (arg == "--add-percent") o.add_percent = std::stoi(next());
    else if (arg == "--cancel-percent") o.cancel_percent = std::stoi(next());
    else if (arg == "--cross-percent") o.cross_percent = std::stoi(next());
    else return false;
  }
  return true;
}

// On macOS, cores cannot be pinned. Requesting the highest QoS class keeps the
// benchmark thread from being demoted to efficiency cores and background priority.
void request_high_priority() {
#ifdef __APPLE__
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}

void pin_to_cpu(int cpu) {
#ifdef __linux__
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  if (sched_setaffinity(0, sizeof(set), &set) != 0) {
    std::cerr << "lob_bench: could not pin to CPU " << cpu << "\n";
    std::exit(2);
  }
#else
  (void)cpu;
  std::cerr << "lob_bench: --pin is only supported on Linux; running unpinned\n";
#endif
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  try {
    if (!parse(argc, argv, options)) {
      std::cerr << "usage: lob_bench [--seconds S] [--rate OPS] [--warmup-seconds S] [--seed N] [--pin CPU] [--csv]\n";
      return 2;
    }
  } catch (const std::exception& e) {
    std::cerr << "lob_bench: " << e.what() << "\n";
    return 2;
  }
  if (options.pin_cpu >= 0) pin_to_cpu(options.pin_cpu);
  request_high_priority();
#ifndef NDEBUG
  std::cerr << "lob_bench: built without NDEBUG (Debug); invariant checks run on every operation and the "
               "numbers are not representative. Build with -DCMAKE_BUILD_TYPE=Release.\n";
#endif

  const auto total_ops = static_cast<std::uint64_t>(options.seconds * options.rate);
  const auto warmup_ops = static_cast<std::uint64_t>(options.warmup_seconds * options.rate);
  const auto interval = std::chrono::duration<double, std::nano>(1e9 / options.rate);

  lob::OrderBook book(kConfig);
  WorkloadConfig config;
  config.seed = options.seed;
  config.add_percent = options.add_percent;
  config.cancel_percent = options.cancel_percent;
  config.cross_percent = options.cross_percent;
  config.min_price = kConfig.min_price;
  config.max_price = kConfig.max_price;
  SyntheticWorkload workload(config);
  LatencyHistogram histograms[static_cast<int>(Kind::kCount) + 1];
  constexpr int kAll = static_cast<int>(Kind::kCount);

  const auto start = Clock::now();
  for (std::uint64_t i = 0; i < total_ops; ++i) {
    const auto scheduled = start + std::chrono::duration_cast<Clock::duration>(interval * static_cast<double>(i));
    while (Clock::now() < scheduled) {
    }  // spin until the scheduled time; sleeping is too coarse for microseconds

    const OperationResult outcome = workload.apply(book, static_cast<lob::OrderId>(i + 1));
    const auto done = Clock::now();
    const int kind = static_cast<int>(outcome.kind);

    if (i < warmup_ops) continue;
    const auto latency = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(done - scheduled).count());
    histograms[kind].record(latency);
    histograms[kAll].record(latency);
  }

  const double quantiles[] = {0.50, 0.90, 0.99, 0.999, 0.9999};
  const char* headers[] = {"p50", "p90", "p99", "p99.9", "p99.99", "max"};
  if (options.csv) {
    std::cout << "operation,count";
    for (const char* h : headers) std::cout << "," << h << "_ns";
    std::cout << "\n";
  } else {
    std::cout << "rate " << options.rate << " ops/s, measured " << (total_ops - warmup_ops) << " ops after "
              << warmup_ops << " warm-up\n"
              << "workload: seed " << options.seed << ", add " << options.add_percent << "%, cancel "
              << options.cancel_percent << "%, market " << (100 - options.add_percent - options.cancel_percent)
              << "%, crossing " << options.cross_percent << "% of adds, prices " << kConfig.min_price << " to "
              << kConfig.max_price << "\n";
    std::cout << "operation     count";
    for (const char* h : headers) std::cout << "   " << h;
    std::cout << "  (ns)\n";
  }
  for (int k = 0; k <= kAll; ++k) {
    const LatencyHistogram& h = histograms[k];
    if (h.count() == 0 && k != kAll) continue;
    const char* name = kind_name(k);
    if (options.csv) {
      std::cout << name << "," << h.count();
      for (double q : quantiles) std::cout << "," << h.value_at(q);
      std::cout << "," << h.max() << "\n";
    } else {
      std::cout << name << "\t" << h.count();
      for (double q : quantiles) std::cout << "\t" << h.value_at(q);
      std::cout << "\t" << h.max() << "\n";
    }
  }
  return 0;
}
