#pragma once

#include <cstdint>
#include <optional>

#include "lob/types.hpp"

namespace lob {

// One venue event, after the raw wire format has been decoded. Reconstruction
// consumes these, so it never depends on the feed's JSON. Plain value type with
// no transport or parser dependency. See docs/decisions/0003-order-id-interning.md
// for how venue order ids become OrderId.
enum class EventKind {
  Received,  // an order was accepted by the venue; it may or may not rest
  Open,      // a limit order is now resting on the book
  Done,      // an order left the book (filled or cancelled)
  Match,     // a trade: the resting order `order_id` was filled by a taker
  Change,    // a resting order's size or price was changed
};

// Field meaning depends on `kind`:
//   Received  side, size (requested), price (absent for market orders)
//   Open      side, price, size (remaining size when it rests)
//   Done      side, price, size (remaining size when it left the book)
//   Match     side, price, size (quantity traded), order_id is the resting order
//   Change    side, price, size (new remaining size)
struct OrderEvent {
  std::uint64_t sequence = 0;
  EventKind kind = EventKind::Received;
  OrderId order_id = 0;
  Side side = Side::Buy;
  std::optional<Price> price;
  Qty size = 0;

  bool operator==(const OrderEvent&) const = default;
};

}  // namespace lob
