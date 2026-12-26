#pragma once

#include <cstdint>

namespace lob {

// Prices are integer ticks, quantities are integers. No floating point.
// See docs/decisions/0001-price-representation.md.
using OrderId = std::uint64_t;
using Price = std::int64_t;  // in ticks
using Qty = std::uint64_t;

enum class Side { Buy, Sell };
enum class OrderType { Limit, Market };

struct PriceLevel;  // defined in #5

// Intrusive: the list links and the parent level live inside the order,
// so cancel is an O(1) unlink with no lookup.
struct Order {
  OrderId id = 0;
  Side side = Side::Buy;
  OrderType type = OrderType::Limit;
  Price price = 0;
  Qty remaining = 0;

  Order* prev = nullptr;
  Order* next = nullptr;
  PriceLevel* level = nullptr;
};

struct Trade {
  OrderId aggressor_id = 0;
  OrderId resting_id = 0;
  Price price = 0;
  Qty quantity = 0;

  bool operator==(const Trade&) const = default;
};

}  // namespace lob
