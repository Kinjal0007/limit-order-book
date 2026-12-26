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

namespace {

TEST(OrderBookRestingTest, SingleRestingOrderIsPresentAndQueryable) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5).status,
            lob::Status::Accepted);

  ASSERT_NE(book.find(1), nullptr);
  EXPECT_EQ(book.find(1)->remaining, 5u);
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
}

TEST(OrderBookRestingTest, SamePriceKeepsFifoOrder) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 50, 2);
  book.add(3, lob::Side::Buy, lob::OrderType::Limit, 50, 3);

  const lob::PriceLevel* level = book.level_at(lob::Side::Buy, 50);
  ASSERT_NE(level, nullptr);
  EXPECT_EQ(level->front()->id, 1u);
  EXPECT_EQ(level->tail->id, 3u);
  EXPECT_EQ(level->total_qty, 6u);
}

TEST(OrderBookRestingTest, DifferentPricesCoexistOnEachSide) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 55, 2);
  book.add(3, lob::Side::Sell, lob::OrderType::Limit, 70, 4);

  EXPECT_EQ(book.best_bid(), 55);
  EXPECT_EQ(book.best_ask(), 70);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 1u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 70), 4u);
}

TEST(OrderBookRestingTest, DuplicateIdIsRejectedAndBookUnchanged) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);

  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 60, 9).status,
            lob::Status::DuplicateId);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 60), 0u);
}

TEST(OrderBookRestingTest, ZeroQuantityIsRejected) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 0).status,
            lob::Status::InvalidQuantity);
  EXPECT_EQ(book.find(1), nullptr);
}

TEST(OrderBookRestingTest, CrossingLimitOrderIsRejectedUntilMatchingExists) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Sell, lob::OrderType::Limit, 60, 5);

  EXPECT_EQ(book.add(2, lob::Side::Buy, lob::OrderType::Limit, 60, 5).status,
            lob::Status::CrossesBook);
  EXPECT_EQ(book.find(2), nullptr);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 60), 5u);
}

}  // namespace

namespace {

TEST(OrderBookQueryTest, EmptyBookReturnsSentinel) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 0u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 50), 0u);
}

TEST(OrderBookQueryTest, BestPricesAndQuantityAfterAdds) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 2);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 55, 3);
  book.add(3, lob::Side::Buy, lob::OrderType::Limit, 55, 4);
  book.add(4, lob::Side::Sell, lob::OrderType::Limit, 70, 6);
  book.add(5, lob::Side::Sell, lob::OrderType::Limit, 65, 1);

  EXPECT_EQ(book.best_bid(), 55);
  EXPECT_EQ(book.best_ask(), 65);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 55), 7u);  // two orders at the level
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 2u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 70), 6u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 65), 1u);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 65), 0u);  // no bids at an ask price
}

// Needs #9 (cancel) to empty the top level.
TEST(OrderBookQueryTest, DISABLED_BestMovesToNextLevelWhenTopEmpties) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 2);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 55, 3);
  book.add(3, lob::Side::Sell, lob::OrderType::Limit, 65, 1);
  book.add(4, lob::Side::Sell, lob::OrderType::Limit, 70, 1);

  EXPECT_TRUE(book.cancel(2));
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_TRUE(book.cancel(3));
  EXPECT_EQ(book.best_ask(), 70);
}

}  // namespace
