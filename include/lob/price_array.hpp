#pragma once

#include <cassert>
#include <cstddef>
#include <optional>
#include <vector>

#include "lob/price_level.hpp"
#include "lob/types.hpp"

namespace lob {

// One side of an order book as a bounded array: a slot per tick in the configured range.
// Finding a level is an index, not a tree walk. The best price is cached; when the best
// level empties, the next best is found by scanning toward the worse prices. The scan is
// bounded by the price range, which is the trade-off for O(1) level access.
class PriceArray {
 public:
  // `best_is_high` is true for bids (highest price is best) and false for asks.
  PriceArray(Price min_price, Price max_price, bool best_is_high)
      : min_(min_price), max_(max_price), best_is_high_(best_is_high),
        slots_(static_cast<std::size_t>(max_price - min_price + 1)) {
    for (std::size_t i = 0; i < slots_.size(); ++i) {
      slots_[i].price = min_ + static_cast<Price>(i);
    }
  }

  bool in_range(Price price) const { return price >= min_ && price <= max_; }

  // The level at an in-range price. It may be empty.
  PriceLevel& level(Price price) { return slots_[index(price)]; }

  // The level at a price with resting orders, or nullptr.
  const PriceLevel* find(Price price) const {
    if (!in_range(price) || slots_[index(price)].empty()) return nullptr;
    return &slots_[index(price)];
  }

  std::optional<Price> best() const { return best_; }

  // Call after a level gains its first order.
  void inserted(Price price) {
    if (!best_ || (best_is_high_ ? price > *best_ : price < *best_)) best_ = price;
  }

  // Call after a level loses its last order. If it was the best, find the next best.
  void emptied(Price price) {
    if (!best_ || *best_ != price) return;
    const Price step = best_is_high_ ? -1 : 1;
    for (Price p = price + step; in_range(p); p += step) {
      if (!slots_[index(p)].empty()) {
        best_ = p;
        return;
      }
    }
    best_.reset();
  }

  void clear() {
    for (PriceLevel& level : slots_) {
      level.head = nullptr;
      level.tail = nullptr;
      level.total_qty = 0;
    }
    best_.reset();
  }

  // Calls f(level) for each non-empty level, from best to worst.
  template <typename F>
  void for_each_nonempty(F f) const {
    if (best_is_high_) {
      for (Price p = max_; p >= min_; --p) {
        if (!slots_[index(p)].empty()) f(slots_[index(p)]);
      }
    } else {
      for (Price p = min_; p <= max_; ++p) {
        if (!slots_[index(p)].empty()) f(slots_[index(p)]);
      }
    }
  }

 private:
  std::size_t index(Price price) const {
    assert(in_range(price));
    return static_cast<std::size_t>(price - min_);
  }

  Price min_;
  Price max_;
  bool best_is_high_;
  std::vector<PriceLevel> slots_;  // fixed size, so level addresses stay stable
  std::optional<Price> best_;
};

}  // namespace lob
