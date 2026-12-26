#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "lob/types.hpp"

namespace lob {

// Required when the book is created. There are no defaults, so the range is
// always stated explicitly. See docs/decisions/0001-price-representation.md.
struct BookConfig {
  std::int64_t tick_size;  // smallest quote unit per tick (informational to the engine)
  Price min_price;         // inclusive lower bound, in ticks
  Price max_price;         // inclusive upper bound, in ticks
};

enum class Status {
  Accepted,
  InvalidPrice,     // out of range, or a price that does not match the order type
  InvalidQuantity,  // zero quantity
  DuplicateId,      // id already resting in the book
  NotFound,         // modify target does not exist
};

// Returned by add() and modify(). Trades are returned by value and print at
// the resting order's price.
struct AddResult {
  Status status = Status::Accepted;
  std::vector<Trade> trades;
};

class OrderBook {
 public:
  explicit OrderBook(BookConfig config);

  // A limit order requires a price. A market order takes no price (std::nullopt).
  AddResult add(OrderId id, Side side, OrderType type, std::optional<Price> price, Qty qty);
  bool cancel(OrderId id);  // true if an order was removed
  AddResult modify(OrderId id, Price new_price, Qty new_qty);

  std::optional<Price> best_bid() const;
  std::optional<Price> best_ask() const;
  Qty qty_at(Side side, Price price) const;

 private:
  bool price_in_range(Price price) const;
  void check_invariants() const;  // called in debug builds only

  BookConfig config_;
};

}  // namespace lob
