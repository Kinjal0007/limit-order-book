#include <gtest/gtest.h>

#include <vector>

#include "lob/order_book.hpp"

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

std::vector<lob::OrderId> ids_at(const lob::OrderBook& book, lob::Side side, lob::Price price) {
  std::vector<lob::OrderId> ids;
  const lob::PriceLevel* level = book.level_at(side, price);
  if (level == nullptr) return ids;
  for (const lob::Order* o = level->head; o != nullptr; o = o->next) ids.push_back(o->id);
  return ids;
}

TEST(ModifyTest, SizeDecreaseKeepsQueuePosition) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 50, 3);

  EXPECT_EQ(book.modify(1, 50, 2).status, lob::Status::Accepted);
  EXPECT_EQ(ids_at(book, lob::Side::Buy, 50), (std::vector<lob::OrderId>{1, 2}));
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);

  // The head still matches first: a sell of 2 fills order 1 before order 2.
  auto result = book.add(3, lob::Side::Sell, lob::OrderType::Limit, 50, 2);
  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0].resting_id, 1u);
}

TEST(ModifyTest, RepriceMovesBehindRestingOrders) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 1);
  book.add(3, lob::Side::Buy, lob::OrderType::Limit, 60, 1);

  EXPECT_EQ(book.modify(1, 60, 1).status, lob::Status::Accepted);
  EXPECT_EQ(ids_at(book, lob::Side::Buy, 60), (std::vector<lob::OrderId>{2, 3, 1}));
  EXPECT_EQ(book.level_at(lob::Side::Buy, 50), nullptr);
}

TEST(ModifyTest, SizeIncreaseLosesQueuePosition) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 50, 1);

  EXPECT_EQ(book.modify(1, 50, 3).status, lob::Status::Accepted);
  EXPECT_EQ(ids_at(book, lob::Side::Buy, 50), (std::vector<lob::OrderId>{2, 1}));
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 4u);
}

TEST(ModifyTest, ModifyThatCrossesProducesTrades) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 5);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 50, 5);

  auto result = book.modify(2, 60, 5);
  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0], (lob::Trade{.aggressor_id = 2, .resting_id = 1, .price = 60, .quantity = 5}));
  EXPECT_EQ(book.find(2), nullptr);
  EXPECT_EQ(book.best_ask(), std::nullopt);
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(ModifyTest, UnknownIdReturnsNotFound) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.modify(42, 50, 1).status, lob::Status::NotFound);
}

TEST(ModifyTest, OutOfRangePriceLeavesOrderUnchanged) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);

  EXPECT_EQ(book.modify(1, 200, 5).status, lob::Status::InvalidPrice);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
  EXPECT_EQ(book.best_bid(), 50);
}

TEST(ModifyTest, ZeroQuantityLeavesOrderUnchanged) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);

  EXPECT_EQ(book.modify(1, 50, 0).status, lob::Status::InvalidQuantity);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
}

}  // namespace
