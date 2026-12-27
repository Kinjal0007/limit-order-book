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

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
  double seconds = 10.0;
  double warmup_seconds = 2.0;
  double rate = 200000.0;
  std::uint64_t seed = 1;
  int pin_cpu = -1;  // -1: do not pin
  bool csv = false;
};

enum class Kind { Add, Match, Cancel, kCount };
const char* kind_name(Kind k) {
  switch (k) {
    case Kind::Add: return "add";
    case Kind::Match: return "match";
    case Kind::Cancel: return "cancel";
    default: return "all";
  }
}

constexpr lob::Price kMid = 5000;
constexpr lob::BookConfig kConfig{.tick_size = 1, .min_price = 1, .max_price = 10000};

// Deterministic workload around a fixed mid price: mostly passive adds, some aggressive
// orders that cross, some cancels of live orders, and a few market orders.
class Workload {
 public:
  explicit Workload(std::uint64_t seed) : rng_(seed) {}

  // Applies one operation to the book and returns its kind and the trades it produced.
  Kind apply(lob::OrderBook& book, lob::OrderId id, std::size_t& trades_out) {
    const int roll = static_cast<int>(pick(0, 99));
    if (roll < 50 || (live_.empty() && roll < 90)) {
      const bool buy = pick(0, 1) == 0;
      const bool aggressive = pick(0, 9) == 0;
      lob::Price price;
      if (aggressive) {
        price = buy ? kMid + pick(1, 25) : kMid - pick(0, 24);
      } else {
        price = buy ? kMid - pick(0, 40) : kMid + pick(1, 41);
      }
      auto result = book.add(id, buy ? lob::Side::Buy : lob::Side::Sell, lob::OrderType::Limit, price,
                             static_cast<lob::Qty>(pick(1, 20)));
      trades_out = result.trades.size();
      if (book.find(id) != nullptr) live_.push_back(id);
      return trades_out > 0 ? Kind::Match : Kind::Add;
    }
    if (roll < 90) {
      // Cancel a live order. Orders that were filled are dropped from the list first.
      while (!live_.empty()) {
        const std::size_t i = static_cast<std::size_t>(pick(0, static_cast<std::int64_t>(live_.size()) - 1));
        const lob::OrderId target = live_[i];
        live_[i] = live_.back();
        live_.pop_back();
        if (book.cancel(target)) break;
      }
      trades_out = 0;
      return Kind::Cancel;
    }
    // A market order: it crosses whatever is resting and drops any remainder.
    auto result = book.add(id, pick(0, 1) == 0 ? lob::Side::Buy : lob::Side::Sell, lob::OrderType::Market,
                           std::nullopt, static_cast<lob::Qty>(pick(1, 10)));
    trades_out = result.trades.size();
    return trades_out > 0 ? Kind::Match : Kind::Add;
  }

 private:
  std::int64_t pick(std::int64_t lo, std::int64_t hi) {
    return std::uniform_int_distribution<std::int64_t>(lo, hi)(rng_);
  }

  std::mt19937_64 rng_;
  std::vector<lob::OrderId> live_;
};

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
  Workload workload(options.seed);
  LatencyHistogram histograms[static_cast<int>(Kind::kCount) + 1];
  constexpr int kAll = static_cast<int>(Kind::kCount);

  const auto start = Clock::now();
  for (std::uint64_t i = 0; i < total_ops; ++i) {
    const auto scheduled = start + std::chrono::duration_cast<Clock::duration>(interval * static_cast<double>(i));
    while (Clock::now() < scheduled) {
    }  // spin until the scheduled time; sleeping is too coarse for microseconds

    std::size_t trades = 0;
    const Kind kind = workload.apply(book, static_cast<lob::OrderId>(i + 1), trades);
    const auto done = Clock::now();

    if (i < warmup_ops) continue;
    const auto latency = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(done - scheduled).count());
    histograms[static_cast<int>(kind)].record(latency);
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
              << warmup_ops << " warm-up, seed " << options.seed << "\n";
    std::cout << "operation     count";
    for (const char* h : headers) std::cout << "   " << h;
    std::cout << "  (ns)\n";
  }
  for (int k = 0; k <= kAll; ++k) {
    const LatencyHistogram& h = histograms[k];
    if (h.count() == 0 && k != kAll) continue;
    const char* name = kind_name(static_cast<Kind>(k));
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
