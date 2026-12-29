#pragma once

#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "lob/order_book.hpp"

// A seeded synthetic workload for the order book. The mix is weighted toward adds and
// cancels, as a real book is. Each add may cross the book with a set probability, and a
// small share of operations are market orders. Prices stay in a bounded range around a mid.
struct WorkloadConfig {
  std::uint64_t seed = 1;
  lob::Price mid = 5000;
  lob::Price min_price = 1;
  lob::Price max_price = 10000;
  int add_percent = 50;     // limit adds
  int cancel_percent = 40;  // cancels of a live order; the rest are market orders
  int cross_percent = 10;   // share of limit adds priced to cross the book
  lob::Qty max_qty = 20;
};

enum class OperationKind { Add, Match, Cancel };

struct OperationResult {
  OperationKind kind = OperationKind::Add;
  std::size_t trades = 0;
};

class SyntheticWorkload {
 public:
  explicit SyntheticWorkload(WorkloadConfig config);

  // Generates the next operation, applies it to the book, and reports what happened.
  // `id` is the id to give a new order.
  OperationResult apply(lob::OrderBook& book, lob::OrderId id);

  std::size_t live_count() const { return live_.size(); }
  const WorkloadConfig& config() const { return config_; }

 private:
  std::int64_t pick(std::int64_t lo, std::int64_t hi);

  WorkloadConfig config_;
  std::mt19937_64 rng_;
  std::vector<lob::OrderId> live_;
};
