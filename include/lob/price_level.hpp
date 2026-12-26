#pragma once

#include "lob/types.hpp"

namespace lob {

// FIFO queue of resting orders at one price. The head is the oldest order and
// matches first. The queue is intrusive: it links through Order::prev and
// Order::next, so append and remove allocate nothing and remove is O(1).
// Orders are owned elsewhere; the level only links them.
struct PriceLevel {
  Price price = 0;
  Order* head = nullptr;
  Order* tail = nullptr;
  Qty total_qty = 0;  // sum of remaining quantity of the orders in the queue

  // Appends at the tail, preserving time priority. Sets order->level.
  void append(Order* order);

  // Unlinks an order that is in this level, in O(1). Clears its links and level.
  void remove(Order* order);

  // Reduces an order's remaining quantity (a partial fill) and keeps total_qty
  // in step. The order stays queued; the caller removes it when it is fully filled.
  void reduce(Order* order, Qty by);

  // Sets an order's remaining quantity outright, in either direction, keeping
  // total_qty in step. Used by venue replay, where a change can set any size.
  void set_remaining(Order* order, Qty qty);

  bool empty() const { return head == nullptr; }
  Order* front() const { return head; }  // oldest order, next to match
};

}  // namespace lob
