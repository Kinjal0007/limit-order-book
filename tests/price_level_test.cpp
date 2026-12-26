#include <gtest/gtest.h>

#include <vector>

#include "lob/price_level.hpp"

namespace {

// Collects ids in queue order, head to tail.
std::vector<lob::OrderId> ids_in_order(const lob::PriceLevel& level) {
  std::vector<lob::OrderId> ids;
  for (const lob::Order* o = level.head; o != nullptr; o = o->next) {
    ids.push_back(o->id);
  }
  return ids;
}

lob::Order make_order(lob::OrderId id, lob::Qty qty) {
  return lob::Order{.id = id, .side = lob::Side::Buy, .type = lob::OrderType::Limit,
                    .price = 100, .remaining = qty};
}

TEST(PriceLevelTest, StartsEmpty) {
  lob::PriceLevel level;
  EXPECT_TRUE(level.empty());
  EXPECT_EQ(level.front(), nullptr);
  EXPECT_EQ(level.total_qty, 0u);
}

TEST(PriceLevelTest, AppendOneOrder) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 5);
  level.append(&a);

  EXPECT_FALSE(level.empty());
  EXPECT_EQ(level.front(), &a);
  EXPECT_EQ(level.tail, &a);
  EXPECT_EQ(a.level, &level);
  EXPECT_EQ(level.total_qty, 5u);
}

TEST(PriceLevelTest, AppendKeepsFifoOrder) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 1), b = make_order(2, 2), c = make_order(3, 3);
  level.append(&a);
  level.append(&b);
  level.append(&c);

  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{1, 2, 3}));
  EXPECT_EQ(level.front(), &a);
  EXPECT_EQ(level.total_qty, 6u);
}

TEST(PriceLevelTest, RemoveHeadMakesNextOrderFront) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 1), b = make_order(2, 2), c = make_order(3, 3);
  level.append(&a);
  level.append(&b);
  level.append(&c);

  level.remove(&a);
  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{2, 3}));
  EXPECT_EQ(level.front(), &b);
  EXPECT_EQ(a.level, nullptr);
  EXPECT_EQ(level.total_qty, 5u);
}

TEST(PriceLevelTest, RemoveMiddleOrderRelinksNeighbours) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 1), b = make_order(2, 2), c = make_order(3, 3);
  level.append(&a);
  level.append(&b);
  level.append(&c);

  level.remove(&b);
  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{1, 3}));
  EXPECT_EQ(a.next, &c);
  EXPECT_EQ(c.prev, &a);
  EXPECT_EQ(b.prev, nullptr);
  EXPECT_EQ(b.next, nullptr);
  EXPECT_EQ(level.total_qty, 4u);
}

TEST(PriceLevelTest, RemoveTailMakesPreviousOrderTail) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 1), b = make_order(2, 2), c = make_order(3, 3);
  level.append(&a);
  level.append(&b);
  level.append(&c);

  level.remove(&c);
  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{1, 2}));
  EXPECT_EQ(level.tail, &b);
  EXPECT_EQ(level.total_qty, 3u);
}

TEST(PriceLevelTest, RemovingLastOrderEmptiesLevel) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 7);
  level.append(&a);

  level.remove(&a);
  EXPECT_TRUE(level.empty());
  EXPECT_EQ(level.tail, nullptr);
  EXPECT_EQ(level.total_qty, 0u);
}

TEST(PriceLevelTest, AppendAfterEmptyingWorks) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 2), b = make_order(2, 3);
  level.append(&a);
  level.remove(&a);
  level.append(&b);

  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{2}));
  EXPECT_EQ(level.total_qty, 3u);
}

TEST(PriceLevelTest, ReduceKeepsTotalInStep) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 5), b = make_order(2, 3);
  level.append(&a);
  level.append(&b);

  level.reduce(&a, 2);  // partial fill of the head
  EXPECT_EQ(a.remaining, 3u);
  EXPECT_EQ(level.total_qty, 6u);
  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{1, 2}));
}

TEST(PriceLevelTest, RemoveAfterReduceSubtractsOnlyRemaining) {
  lob::PriceLevel level;
  lob::Order a = make_order(1, 5), b = make_order(2, 3);
  level.append(&a);
  level.append(&b);

  level.reduce(&a, 4);  // a now has 1 left
  level.remove(&a);
  EXPECT_EQ(level.total_qty, 3u);
  EXPECT_EQ(ids_in_order(level), (std::vector<lob::OrderId>{2}));
}

}  // namespace
