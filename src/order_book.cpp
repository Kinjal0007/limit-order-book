#include "lob/order_book.hpp"

#include <cassert>

namespace lob {

OrderBook::OrderBook(BookConfig config) : config_(config) {}

AddResult OrderBook::add(OrderId id, Side side, OrderType type,
                         std::optional<Price> price, Qty qty) {
  AddResult result;

  const bool priced = price.has_value();
  const bool valid_for_type = (type == OrderType::Limit) ? priced : !priced;
  if (!valid_for_type || (priced && !price_in_range(*price))) {
    result.status = Status::InvalidPrice;
  } else if (qty == 0) {
    result.status = Status::InvalidQuantity;
  } else if (orders_.contains(id)) {
    result.status = Status::DuplicateId;
  } else if (type == OrderType::Limit) {
    // Crossing would need matching (#8), which does not exist yet. Reject so the
    // book is never crossed. Market orders are accepted but do not rest yet.
    const bool crosses = (side == Side::Buy)
                             ? (!asks_.empty() && *price >= asks_.begin()->first)
                             : (!bids_.empty() && *price <= bids_.begin()->first);
    if (crosses) {
      result.status = Status::CrossesBook;
    } else {
      auto [it, inserted] = orders_.emplace(
          id, Order{.id = id, .side = side, .type = type, .price = *price, .remaining = qty});
      assert(inserted);
      Order& order = it->second;

      PriceLevel& level = (side == Side::Buy) ? bids_[*price] : asks_[*price];
      level.price = *price;
      level.append(&order);
    }
  }

  assert((check_invariants(), true));
  return result;
}

bool OrderBook::cancel(OrderId /*id*/) {
  // Stub: removal is implemented in #9.
  assert((check_invariants(), true));
  return false;
}

AddResult OrderBook::modify(OrderId /*id*/, Price new_price, Qty /*new_qty*/) {
  // Stub: validates the price only. Implemented in #10.
  AddResult result;
  if (!price_in_range(new_price)) {
    result.status = Status::InvalidPrice;
  }
  assert((check_invariants(), true));
  return result;
}

std::optional<Price> OrderBook::best_bid() const {
  if (bids_.empty()) return std::nullopt;
  return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask() const {
  if (asks_.empty()) return std::nullopt;
  return asks_.begin()->first;
}

Qty OrderBook::qty_at(Side side, Price price) const {
  const PriceLevel* level = level_at(side, price);
  return level ? level->total_qty : 0;
}

const Order* OrderBook::find(OrderId id) const {
  auto it = orders_.find(id);
  return it == orders_.end() ? nullptr : &it->second;
}

const PriceLevel* OrderBook::level_at(Side side, Price price) const {
  if (side == Side::Buy) {
    auto it = bids_.find(price);
    return it == bids_.end() ? nullptr : &it->second;
  }
  auto it = asks_.find(price);
  return it == asks_.end() ? nullptr : &it->second;
}

bool OrderBook::price_in_range(Price price) const {
  return price >= config_.min_price && price <= config_.max_price;
}

void OrderBook::check_invariants() const {
  // Not crossed or locked: the best bid is strictly below the best ask.
  if (!bids_.empty() && !asks_.empty()) {
    assert(bids_.begin()->first < asks_.begin()->first);
  }

  // Every level is non-empty, and its total matches the sum of its orders.
  // Every resting order is in the lookup map, and every queued order is in a level.
  [[maybe_unused]] std::size_t queued = 0;
  auto check_side = [&](const auto& levels) {
    for (const auto& [price, level] : levels) {
      assert(!level.empty());
      assert(level.price == price);
      [[maybe_unused]] Qty sum = 0;
      for (const Order* o = level.head; o != nullptr; o = o->next) {
        assert(o->level == &level);
        assert(o->price == price);
        assert(orders_.contains(o->id));
        sum += o->remaining;
        ++queued;
      }
      assert(sum == level.total_qty);
    }
  };
  check_side(bids_);
  check_side(asks_);
  assert(queued == orders_.size());
}

}  // namespace lob
