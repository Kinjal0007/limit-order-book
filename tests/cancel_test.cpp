#include <gtest/gtest.h>

#include "lob/order_book.hpp"

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

TEST(CancelTest, CancelRemovesRestingOrder) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 50, 3);

  EXPECT_TRUE(book.cancel(1));
  EXPECT_EQ(book.find(1), nullptr);
  ASSERT_NE(book.find(2), nullptr);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 3u);
  EXPECT_EQ(book.level_at(lob::Side::Buy, 50)->front()->id, 2u);
}

TEST(CancelTest, CancelLastOrderAtLevelRemovesLevelAndUpdatesBest) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 2);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 55, 3);
  book.add(3, lob::Side::Sell, lob::OrderType::Limit, 70, 4);

  EXPECT_TRUE(book.cancel(2));
  EXPECT_EQ(book.level_at(lob::Side::Buy, 55), nullptr);
  EXPECT_EQ(book.best_bid(), 50);

  EXPECT_TRUE(book.cancel(3));
  EXPECT_EQ(book.level_at(lob::Side::Sell, 70), nullptr);
  EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST(CancelTest, CancelUnknownIdReturnsFalseAndChangesNothing) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);

  EXPECT_FALSE(book.cancel(99));
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
  EXPECT_EQ(book.best_bid(), 50);
}

TEST(CancelTest, CancelTwiceSecondReturnsFalse) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);

  EXPECT_TRUE(book.cancel(1));
  EXPECT_FALSE(book.cancel(1));
}

}  // namespace
