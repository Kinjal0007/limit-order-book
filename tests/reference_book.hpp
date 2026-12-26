#pragma once

// A deliberately simple order book used as an oracle for the real engine.
// It keeps resting orders in a vector in arrival order and finds the best
// price with linear scans. It is slow and easy to read on purpose.

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

#include "lob/order_book.hpp"

namespace lobtest {

struct SnapshotEntry {
  lob::Side side;
  lob::Price price;
  lob::OrderId id;
  lob::Qty remaining;

  bool operator==(const SnapshotEntry&) const = default;
};

class ReferenceBook {
 public:
  explicit ReferenceBook(lob::BookConfig config) : config_(config) {}

  lob::AddResult add(lob::OrderId id, lob::Side side, lob::OrderType type,
                     std::optional<lob::Price> price, lob::Qty qty) {
    lob::AddResult result;
    const bool priced = price.has_value();
    const bool valid_for_type = (type == lob::OrderType::Limit) ? priced : !priced;
    if (!valid_for_type || (priced && !in_range(*price))) {
      result.status = lob::Status::InvalidPrice;
      return result;
    }
    if (qty == 0) {
      result.status = lob::Status::InvalidQuantity;
      return result;
    }
    if (index_of(id) != npos) {
      result.status = lob::Status::DuplicateId;
      return result;
    }

    lob::Qty remaining = qty;
    while (remaining > 0) {
      const std::size_t best = best_opposite(side, priced ? price : std::nullopt);
      if (best == npos) break;
      Resting& resting = orders_[best];
      const lob::Qty fill = std::min(remaining, resting.remaining);
      result.trades.push_back(lob::Trade{.aggressor_id = id,
                                         .resting_id = resting.id,
                                         .price = resting.price,
                                         .quantity = fill});
      resting.remaining -= fill;
      remaining -= fill;
      if (resting.remaining == 0) {
        orders_.erase(orders_.begin() + static_cast<std::ptrdiff_t>(best));
      }
    }

    if (type == lob::OrderType::Limit && remaining > 0) {
      orders_.push_back(Resting{id, side, *price, remaining});
    }
    return result;
  }

  bool cancel(lob::OrderId id) {
    const std::size_t index = index_of(id);
    if (index == npos) return false;
    orders_.erase(orders_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
  }

  lob::AddResult modify(lob::OrderId id, lob::Price new_price, lob::Qty new_qty) {
    lob::AddResult result;
    const std::size_t index = index_of(id);
    if (index == npos) {
      result.status = lob::Status::NotFound;
      return result;
    }
    if (!in_range(new_price)) {
      result.status = lob::Status::InvalidPrice;
      return result;
    }
    if (new_qty == 0) {
      result.status = lob::Status::InvalidQuantity;
      return result;
    }

    Resting& resting = orders_[index];
    if (new_price == resting.price && new_qty <= resting.remaining) {
      resting.remaining = new_qty;  // size decrease keeps queue position
      return result;
    }
    const lob::Side side = resting.side;
    orders_.erase(orders_.begin() + static_cast<std::ptrdiff_t>(index));
    return add(id, side, lob::OrderType::Limit, new_price, new_qty);
  }

  // Bids by price descending, then asks by price ascending; within a price, arrival order.
  std::vector<SnapshotEntry> snapshot() const {
    std::vector<SnapshotEntry> out;
    for (lob::Price p = config_.max_price; p >= config_.min_price; --p) {
      for (const Resting& r : orders_) {
        if (r.side == lob::Side::Buy && r.price == p) out.push_back({r.side, r.price, r.id, r.remaining});
      }
    }
    for (lob::Price p = config_.min_price; p <= config_.max_price; ++p) {
      for (const Resting& r : orders_) {
        if (r.side == lob::Side::Sell && r.price == p) out.push_back({r.side, r.price, r.id, r.remaining});
      }
    }
    return out;
  }

 private:
  static constexpr std::size_t npos = static_cast<std::size_t>(-1);

  struct Resting {
    lob::OrderId id;
    lob::Side side;
    lob::Price price;
    lob::Qty remaining;
  };

  bool in_range(lob::Price price) const {
    return price >= config_.min_price && price <= config_.max_price;
  }

  std::size_t index_of(lob::OrderId id) const {
    for (std::size_t i = 0; i < orders_.size(); ++i) {
      if (orders_[i].id == id) return i;
    }
    return npos;
  }

  // Best resting order the aggressor can match: lowest ask for a buy, highest bid for a sell,
  // earliest arrival among equal prices. A limit price restricts the candidates.
  std::size_t best_opposite(lob::Side aggressor, std::optional<lob::Price> limit) const {
    const lob::Side opposite = (aggressor == lob::Side::Buy) ? lob::Side::Sell : lob::Side::Buy;
    std::size_t best = npos;
    for (std::size_t i = 0; i < orders_.size(); ++i) {
      const Resting& r = orders_[i];
      if (r.side != opposite) continue;
      if (limit) {
        const bool crosses = (aggressor == lob::Side::Buy) ? (r.price <= *limit) : (r.price >= *limit);
        if (!crosses) continue;
      }
      if (best == npos) {
        best = i;
        continue;
      }
      const Resting& current = orders_[best];
      const bool better = (aggressor == lob::Side::Buy) ? (r.price < current.price)
                                                        : (r.price > current.price);
      if (better) best = i;  // equal price keeps the earlier entry, which arrived first
    }
    return best;
  }

  lob::BookConfig config_;
  std::vector<Resting> orders_;  // in arrival order
};

}  // namespace lobtest
