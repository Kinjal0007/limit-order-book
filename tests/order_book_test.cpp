#include <gtest/gtest.h>

#include "lob/order_book.hpp"

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

TEST(OrderBookTest, ConstructsAndQueriesOnEmptyBook) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 0u);
}

TEST(OrderBookTest, AddAcceptsLimitPriceInRange) {
  lob::OrderBook book(config());
  auto result = book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  EXPECT_EQ(result.status, lob::Status::Accepted);
  EXPECT_TRUE(result.trades.empty());
}

TEST(OrderBookTest, AddRejectsLimitPriceOutsideRange) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 9, 5).status,
            lob::Status::InvalidPrice);
  EXPECT_EQ(book.add(2, lob::Side::Sell, lob::OrderType::Limit, 101, 5).status,
            lob::Status::InvalidPrice);
}

TEST(OrderBookTest, AddLimitWithoutPriceIsRejected) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, std::nullopt, 5).status,
            lob::Status::InvalidPrice);
}

TEST(OrderBookTest, AddMarketWithoutPriceIsAccepted) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Market, std::nullopt, 5).status,
            lob::Status::Accepted);
}

TEST(OrderBookTest, AddMarketWithPriceIsRejected) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Market, 50, 5).status,
            lob::Status::InvalidPrice);
}

TEST(OrderBookTest, CancelOnEmptyBookReturnsFalse) {
  lob::OrderBook book(config());
  EXPECT_FALSE(book.cancel(1));
}

TEST(OrderBookTest, ModifyRejectsPriceOutsideRange) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.modify(1, 200, 5).status, lob::Status::InvalidPrice);
}

}  // namespace
