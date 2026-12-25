#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "lob/types.hpp"

namespace lob {

// Configured when the book is created. See docs/decisions/0001-price-representation.md.
struct BookConfig {
  std::int64_t tick_size = 1;  // smallest quote unit per tick (informational to the engine)
  Price min_price = 1;         // placeholder default, to be reviewed
  Price max_price = 1'000'000; // placeholder default, to be reviewed
};

enum class Status {
  Accepted,
  InvalidPrice,     // outside [min_price, max_price]; the book is unchanged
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

  AddResult add(OrderId id, Side side, OrderType type, Price price, Qty qty);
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
