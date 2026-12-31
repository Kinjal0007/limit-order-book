#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory_resource>
#include <optional>
#include <unordered_map>
#include <vector>

#include "lob/price_level.hpp"
#include "lob/trade_list.hpp"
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
// the resting order's price, in the order they happened.
struct AddResult {
  Status status = Status::Accepted;
  TradeList trades;
};

class OrderBook {
 public:
  explicit OrderBook(BookConfig config);

  // The book holds pointers into its own storage, so it cannot be copied or moved.
  OrderBook(const OrderBook&) = delete;
  OrderBook& operator=(const OrderBook&) = delete;

  // A limit order requires a price. A market order takes no price (std::nullopt).
  // A limit order's unfilled remainder rests; a market order's unfilled remainder is dropped.
  AddResult add(OrderId id, Side side, OrderType type, std::optional<Price> price, Qty qty);
  bool cancel(OrderId id);  // true if an order was removed
  AddResult modify(OrderId id, Price new_price, Qty new_qty);

  std::optional<Price> best_bid() const;
  std::optional<Price> best_ask() const;
  Qty qty_at(Side side, Price price) const;

  // Read-only views for inspection and tests.
  const Order* find(OrderId id) const;
  const PriceLevel* level_at(Side side, Price price) const;

  // Venue replay. These apply decisions the venue has already made and never
  // match. Each returns false and changes nothing when the order is unknown or
  // the request is invalid, so a gap in the feed cannot corrupt the book.
  // add_resting also refuses an order that would cross the book.
  bool add_resting(OrderId id, Side side, Price price, Qty size);
  bool reduce(OrderId id, Qty by);      // removes the order if `by` reaches its size
  bool set_size(OrderId id, Qty size);  // sets the remaining size; zero removes the order
  bool remove(OrderId id);              // same as cancel
  void clear();                         // empties the book, for re-seeding after a gap

 private:
  bool price_in_range(Price price) const;
  void check_invariants() const;  // called in debug builds only

  // All node allocations come from one pool owned by the book. Freed nodes are reused,
  // so after warm-up the add and cancel paths do not call the system allocator.
  // The pool is declared first so it outlives the containers that draw from it.
  std::pmr::unsynchronized_pool_resource pool_;

  using BidMap = std::pmr::map<Price, PriceLevel, std::greater<Price>>;
  using AskMap = std::pmr::map<Price, PriceLevel>;
  using OrderMap = std::pmr::unordered_map<OrderId, Order>;

  BookConfig config_;
  BidMap bids_{std::greater<Price>{}, &pool_};  // best (highest) bid first
  AskMap asks_{&pool_};                         // best (lowest) ask first
  OrderMap orders_{&pool_};                     // every resting order, by id
};

}  // namespace lob
