#include "lob/order_book.hpp"

#include <algorithm>
#include <cassert>

namespace lob {

namespace {

// Fills the aggressor against the best level of one side, oldest order first.
// Removes fully filled resting orders, and advances the side's best price once the
// best level empties. Returns the aggressor quantity still unfilled.
template <typename Orders>
Qty fill_best_level(PriceArray& side, Orders& orders, OrderId aggressor_id, Qty remaining,
                    TradeList& trades) {
  const Price price = *side.best();
  PriceLevel& level = side.level(price);

  while (remaining > 0 && !level.empty()) {
    Order* resting = level.front();
    const Qty fill = std::min(remaining, resting->remaining);

    trades.push_back(Trade{.aggressor_id = aggressor_id,
                           .resting_id = resting->id,
                           .price = resting->price,
                           .quantity = fill});
    level.reduce(resting, fill);
    remaining -= fill;

    if (resting->remaining == 0) {
      const OrderId resting_id = resting->id;
      level.remove(resting);
      orders.erase(resting_id);  // invalidates resting; do not touch it after this
    }
  }

  if (level.empty()) {
    side.emptied(price);
  }
  return remaining;
}

// Adds an order to the tail of its level, and tells the side if the level was empty.
void rest_order(PriceArray& side, Price price, Order* order) {
  PriceLevel& level = side.level(price);
  const bool was_empty = level.empty();
  level.price = price;
  level.append(order);
  if (was_empty) side.inserted(price);
}

}  // namespace

OrderBook::OrderBook(BookConfig config)
    : config_(config),
      bids_(config.min_price, config.max_price, /*best_is_high=*/true),
      asks_(config.min_price, config.max_price, /*best_is_high=*/false) {}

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
  } else {
    // Match against the opposite side while the price crosses. A market order has
    // no limit, so it keeps matching until it is filled or the side is empty.
    Qty remaining = qty;
    PriceArray& opposite = (side == Side::Buy) ? asks_ : bids_;
    while (remaining > 0 && opposite.best() &&
           (!price || (side == Side::Buy ? *price >= *opposite.best() : *price <= *opposite.best()))) {
      remaining = fill_best_level(opposite, orders_, id, remaining, result.trades);
    }

    // Only a limit order rests, and only the part that did not fill.
    if (type == OrderType::Limit && remaining > 0) {
      auto [it, inserted] = orders_.emplace(
          id, Order{.id = id, .side = side, .type = type, .price = *price, .remaining = remaining});
      assert(inserted);
      rest_order((side == Side::Buy) ? bids_ : asks_, *price, &it->second);
    }
  }

  assert((check_invariants(), true));
  return result;
}

bool OrderBook::cancel(OrderId id) {
  auto it = orders_.find(id);
  if (it == orders_.end()) {
    assert((check_invariants(), true));
    return false;
  }

  Order& order = it->second;
  PriceLevel* level = order.level;
  const Price price = order.price;
  PriceArray& side = (order.side == Side::Buy) ? bids_ : asks_;

  level->remove(&order);
  orders_.erase(it);  // order is invalid after this

  // An emptied level is no longer a level; if it was the best, the next best takes over.
  if (level->empty()) side.emptied(price);

  assert((check_invariants(), true));
  return true;
}

AddResult OrderBook::modify(OrderId id, Price new_price, Qty new_qty) {
  AddResult result;

  auto it = orders_.find(id);
  if (it == orders_.end()) {
    result.status = Status::NotFound;
  } else if (!price_in_range(new_price)) {
    result.status = Status::InvalidPrice;
  } else if (new_qty == 0) {
    result.status = Status::InvalidQuantity;
  } else {
    Order& order = it->second;
    if (new_price == order.price && new_qty <= order.remaining) {
      // Size decrease at the same price keeps queue position.
      order.level->reduce(&order, order.remaining - new_qty);
    } else {
      // A reprice or size increase loses priority: cancel, then re-add at the tail.
      // add() matches the order if the new price crosses the book.
      const Side side = order.side;
      cancel(id);  // order is invalid after this
      return add(id, side, OrderType::Limit, new_price, new_qty);
    }
  }

  assert((check_invariants(), true));
  return result;
}

std::optional<Price> OrderBook::best_bid() const { return bids_.best(); }

std::optional<Price> OrderBook::best_ask() const { return asks_.best(); }

Qty OrderBook::qty_at(Side side, Price price) const {
  const PriceLevel* level = level_at(side, price);
  return level ? level->total_qty : 0;
}

const Order* OrderBook::find(OrderId id) const {
  auto it = orders_.find(id);
  return it == orders_.end() ? nullptr : &it->second;
}

const PriceLevel* OrderBook::level_at(Side side, Price price) const {
  return (side == Side::Buy ? bids_ : asks_).find(price);
}

bool OrderBook::add_resting(OrderId id, Side side, Price price, Qty size) {
  if (!price_in_range(price) || size == 0 || orders_.contains(id)) return false;

  const std::optional<Price> opposite_best = (side == Side::Buy) ? asks_.best() : bids_.best();
  const bool crosses = opposite_best && (side == Side::Buy ? price >= *opposite_best : price <= *opposite_best);
  if (crosses) return false;

  auto [it, inserted] = orders_.emplace(
      id, Order{.id = id, .side = side, .type = OrderType::Limit, .price = price, .remaining = size});
  assert(inserted);
  rest_order((side == Side::Buy) ? bids_ : asks_, price, &it->second);

  assert((check_invariants(), true));
  return true;
}

bool OrderBook::reduce(OrderId id, Qty by) {
  auto it = orders_.find(id);
  if (it == orders_.end()) return false;

  Order& order = it->second;
  if (by >= order.remaining) return remove(id);

  order.level->reduce(&order, by);
  assert((check_invariants(), true));
  return true;
}

bool OrderBook::set_size(OrderId id, Qty size) {
  auto it = orders_.find(id);
  if (it == orders_.end()) return false;
  if (size == 0) return remove(id);

  Order& order = it->second;
  order.level->set_remaining(&order, size);
  assert((check_invariants(), true));
  return true;
}

bool OrderBook::remove(OrderId id) {
  if (!orders_.contains(id)) return false;
  return cancel(id);
}

void OrderBook::clear() {
  bids_.clear();
  asks_.clear();
  orders_.clear();
  assert((check_invariants(), true));
}

bool OrderBook::price_in_range(Price price) const {
  return price >= config_.min_price && price <= config_.max_price;
}

void OrderBook::check_invariants() const {
  // Not crossed or locked: the best bid is strictly below the best ask.
  if (bids_.best() && asks_.best()) {
    assert(*bids_.best() < *asks_.best());
  }

  // Each side's cached best is the best non-empty level, and every level's total matches
  // its orders. Every resting order is in the lookup map, and every queued order is in a level.
  [[maybe_unused]] std::size_t queued = 0;
  auto check_side = [&](const PriceArray& side) {
    std::optional<Price> expected_best;
    side.for_each_nonempty([&](const PriceLevel& level) {
      if (!expected_best) expected_best = level.price;  // first non-empty level is the best
      assert(level.price == level.head->price);
      [[maybe_unused]] Qty sum = 0;
      for (const Order* o = level.head; o != nullptr; o = o->next) {
        assert(o->level == &level);
        assert(o->price == level.price);
        assert(o->remaining > 0);
        assert(orders_.contains(o->id));
        sum += o->remaining;
        ++queued;
      }
      assert(sum == level.total_qty);
    });
    assert(side.best() == expected_best);
  };
  check_side(bids_);
  check_side(asks_);
  assert(queued == orders_.size());
}

}  // namespace lob
