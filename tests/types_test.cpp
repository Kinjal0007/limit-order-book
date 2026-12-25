#include <gtest/gtest.h>

#include <type_traits>

#include "lob/types.hpp"

namespace {

TEST(TypesTest, ScalarAliasesHaveExpectedWidthAndSign) {
  static_assert(std::is_same_v<lob::OrderId, std::uint64_t>);
  static_assert(std::is_same_v<lob::Price, std::int64_t>);
  static_assert(std::is_same_v<lob::Qty, std::uint64_t>);
  SUCCEED();
}

TEST(TypesTest, OrderDefaultsAreUnlinkedAndZeroed) {
  lob::Order order;
  EXPECT_EQ(order.id, 0u);
  EXPECT_EQ(order.price, 0);
  EXPECT_EQ(order.remaining, 0u);
  EXPECT_EQ(order.prev, nullptr);
  EXPECT_EQ(order.next, nullptr);
  EXPECT_EQ(order.level, nullptr);
}

TEST(TypesTest, OrderHoldsIntrusiveLinks) {
  lob::Order a{.id = 1, .side = lob::Side::Buy, .type = lob::OrderType::Limit,
               .price = 100, .remaining = 5};
  lob::Order b{.id = 2, .side = lob::Side::Buy, .type = lob::OrderType::Limit,
               .price = 100, .remaining = 3};
  a.next = &b;
  b.prev = &a;
  EXPECT_EQ(a.next, &b);
  EXPECT_EQ(b.prev, &a);
}

TEST(TypesTest, TradeCarriesAggressorRestingPriceAndQuantity) {
  lob::Trade trade{.aggressor_id = 7, .resting_id = 3, .price = 250, .quantity = 4};
  EXPECT_EQ(trade.aggressor_id, 7u);
  EXPECT_EQ(trade.resting_id, 3u);
  EXPECT_EQ(trade.price, 250);
  EXPECT_EQ(trade.quantity, 4u);
}

}  // namespace
