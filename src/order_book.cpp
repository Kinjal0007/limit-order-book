#include "lob/order_book.hpp"

#include <cassert>

namespace lob {

OrderBook::OrderBook(BookConfig config) : config_(config) {}

AddResult OrderBook::add(OrderId /*id*/, Side /*side*/, OrderType type,
                         std::optional<Price> price, Qty /*qty*/) {
  // Stub: validates the price only. Resting and matching land in #6 and #8.
  AddResult result;
  const bool priced = price.has_value();
  const bool valid_for_type = (type == OrderType::Limit) ? priced : !priced;
  if (!valid_for_type || (priced && !price_in_range(*price))) {
    result.status = Status::InvalidPrice;
  }
  assert((check_invariants(), true));
  return result;
}

bool OrderBook::cancel(OrderId /*id*/) {
  // Stub: nothing rests yet, so nothing can be removed. Implemented in #9.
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
  // Stub: no resting orders yet. Implemented in #7.
  return std::nullopt;
}

std::optional<Price> OrderBook::best_ask() const {
  // Stub: no resting orders yet. Implemented in #7.
  return std::nullopt;
}

Qty OrderBook::qty_at(Side /*side*/, Price /*price*/) const {
  // Stub: no resting orders yet. Implemented in #7.
  return 0;
}

bool OrderBook::price_in_range(Price price) const {
  return price >= config_.min_price && price <= config_.max_price;
}

void OrderBook::check_invariants() const {
  // Stub: the six invariants are encoded in #4.
}

}  // namespace lob
