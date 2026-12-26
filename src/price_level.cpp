#include "lob/price_level.hpp"

#include <cassert>

namespace lob {

void PriceLevel::append(Order* order) {
  assert(order != nullptr);
  assert(order->level == nullptr);

  order->level = this;
  order->prev = tail;
  order->next = nullptr;
  if (tail != nullptr) {
    tail->next = order;
  } else {
    head = order;
  }
  tail = order;
  total_qty += order->remaining;
}

void PriceLevel::remove(Order* order) {
  assert(order != nullptr);
  assert(order->level == this);

  if (order->prev != nullptr) {
    order->prev->next = order->next;
  } else {
    head = order->next;
  }
  if (order->next != nullptr) {
    order->next->prev = order->prev;
  } else {
    tail = order->prev;
  }

  total_qty -= order->remaining;
  order->prev = nullptr;
  order->next = nullptr;
  order->level = nullptr;
}

void PriceLevel::reduce(Order* order, Qty by) {
  assert(order != nullptr);
  assert(order->level == this);
  assert(by <= order->remaining);

  order->remaining -= by;
  total_qty -= by;
}

void PriceLevel::set_remaining(Order* order, Qty qty) {
  assert(order != nullptr);
  assert(order->level == this);

  total_qty -= order->remaining;
  total_qty += qty;
  order->remaining = qty;
}

}  // namespace lob
