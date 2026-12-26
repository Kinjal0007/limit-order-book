#include <gtest/gtest.h>

#include "lob/order_book.hpp"

// One test per boundary policy in docs/decisions/0002-edge-case-policies.md.

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

TEST(EdgeCaseTest, SelfTradeMatchesAnyRestingOrderInV1) {
  // v1 has no account ids, so there is no self-trade prevention.
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 5);
  auto result = book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 5);
  ASSERT_EQ(result.trades.size(), 1u);
  EXPECT_EQ(result.trades[0].resting_id, 1u);
}

TEST(EdgeCaseTest, ZeroQuantityOnAddIsRejected) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 0).status,
            lob::Status::InvalidQuantity);
  EXPECT_EQ(book.find(1), nullptr);
}

TEST(EdgeCaseTest, ZeroQuantityOnModifyIsRejectedAndOrderUnchanged) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  EXPECT_EQ(book.modify(1, 50, 0).status, lob::Status::InvalidQuantity);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
}

TEST(EdgeCaseTest, PriceOutsideConfiguredRangeIsRejected) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 9, 5).status,
            lob::Status::InvalidPrice);
  EXPECT_EQ(book.add(2, lob::Side::Buy, lob::OrderType::Limit, -1, 5).status,
            lob::Status::InvalidPrice);
  EXPECT_EQ(book.find(1), nullptr);
}

TEST(EdgeCaseTest, DuplicateIdOnAddIsRejectedWhileResting) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  EXPECT_EQ(book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 2).status,
            lob::Status::DuplicateId);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
}

TEST(EdgeCaseTest, IdCanBeReusedOnceOrderLeavesTheBook) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  EXPECT_TRUE(book.cancel(1));
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 55, 2).status,
            lob::Status::Accepted);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 55), 2u);
}

TEST(EdgeCaseTest, MarketOrderWithNoLiquidityIsAcceptedAndDropped) {
  lob::OrderBook book(config());
  auto result = book.add(1, lob::Side::Buy, lob::OrderType::Market, std::nullopt, 5);
  EXPECT_EQ(result.status, lob::Status::Accepted);
  EXPECT_TRUE(result.trades.empty());
  EXPECT_EQ(book.find(1), nullptr);
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(EdgeCaseTest, CancelOnFilledIdReturnsFalse) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 5);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 5);  // fully fills order 1
  EXPECT_FALSE(book.cancel(1));
}

TEST(EdgeCaseTest, ModifyOnFilledIdReturnsNotFound) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 5);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 5);  // fully fills order 1
  EXPECT_EQ(book.modify(1, 60, 3).status, lob::Status::NotFound);
}

}  // namespace
