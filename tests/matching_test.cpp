#include <gtest/gtest.h>

#include <vector>

#include "lob/order_book.hpp"

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

TEST(MatchingTest, ExactFillLeavesNoRestingOrders) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 5);
  auto result = book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 5);

  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0], (lob::Trade{.aggressor_id = 2, .resting_id = 1, .price = 60, .quantity = 5}));
  EXPECT_EQ(book.find(1), nullptr);
  EXPECT_EQ(book.find(2), nullptr);
  EXPECT_EQ(book.best_ask(), std::nullopt);
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(MatchingTest, PartialFillLeavesRestingRemainder) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 3);
  auto result = book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 5);

  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0].quantity, 3u);
  ASSERT_NE(book.find(2), nullptr);
  EXPECT_EQ(book.find(2)->remaining, 2u);
  EXPECT_EQ(book.best_bid(), 60);
  EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST(MatchingTest, PartialFillThatConsumesIncomingOrderDoesNotRest) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 10);
  auto result = book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 4);

  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0].quantity, 4u);
  EXPECT_EQ(book.find(2), nullptr);
  ASSERT_NE(book.find(1), nullptr);
  EXPECT_EQ(book.find(1)->remaining, 6u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 60), 6u);
}

TEST(MatchingTest, MultiLevelSweepTradesBestFirstAtRestingPrices) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 2);
  book.add(2, lob::Side::Sell, lob::OrderType::Limit, 62, 2);
  book.add(3, lob::Side::Sell, lob::OrderType::Limit, 65, 2);  // beyond the limit
  auto result = book.add(4, lob::Side::Buy, lob::OrderType::Limit, 63, 5);

  ASSERT_EQ(result.trades.size(), 2u);
  EXPECT_EQ(result.trades[0], (lob::Trade{.aggressor_id = 4, .resting_id = 1, .price = 60, .quantity = 2}));
  EXPECT_EQ(result.trades[1], (lob::Trade{.aggressor_id = 4, .resting_id = 2, .price = 62, .quantity = 2}));
  // The unfilled 1 rests at the limit, and the ask at 65 is untouched.
  EXPECT_EQ(book.best_bid(), 63);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 63), 1u);
  EXPECT_EQ(book.best_ask(), 65);
}

TEST(MatchingTest, MarketOrderFillsAcrossLevelsAndDropsRemainder) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 2);
  book.add(2, lob::Side::Sell, lob::OrderType::Limit, 62, 2);
  auto result = book.add(3, lob::Side::Buy, lob::OrderType::Market, std::nullopt, 10);

  ASSERT_EQ(result.trades.size(), 2u);
  EXPECT_EQ(result.trades[0].price, 60);
  EXPECT_EQ(result.trades[1].price, 62);
  EXPECT_EQ(book.find(3), nullptr);  // remainder of 6 is dropped, not rested
  EXPECT_EQ(book.best_ask(), std::nullopt);
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(MatchingTest, MarketOrderAgainstThinBookFillsWhatIsAvailable) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 3);
  auto result = book.add(2, lob::Side::Buy, lob::OrderType::Market, std::nullopt, 10);

  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0].quantity, 3u);
  EXPECT_EQ(book.find(2), nullptr);
}

TEST(MatchingTest, MarketOrderAgainstEmptyBookTradesNothing) {
  lob::OrderBook book(config());
  auto result = book.add(1, lob::Side::Sell, lob::OrderType::Market, std::nullopt, 5);

  EXPECT_EQ(result.status, lob::Status::Accepted);
  EXPECT_TRUE(result.trades.empty());
  EXPECT_EQ(book.find(1), nullptr);
}

TEST(MatchingTest, SharesAreConservedAcrossAMatch) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 4);
  book.add(2, lob::Side::Sell, lob::OrderType::Limit, 61, 4);
  auto result = book.add(3, lob::Side::Buy, lob::OrderType::Limit, 61, 6);

  lob::Qty traded = 0;
  for (const auto& t : result.trades) traded += t.quantity;
  EXPECT_EQ(traded, 6u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 60) + book.qty_at(lob::Side::Sell, 61), 8u - traded);
}

}  // namespace
