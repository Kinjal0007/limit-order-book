#include <gtest/gtest.h>

#include "lob/order_book.hpp"

// The six book invariants from #4, written as behavior through the public
// interface. Each test is DISABLED_ until the feature it needs exists, and
// the comment names that issue. Enable a test by removing its DISABLED_
// prefix in the PR that lands the feature. Run them early with
// --gtest_also_run_disabled_tests to see them fail.

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

// Invariants 1 and 6: when both sides have a best price, bid is strictly below ask.
void expect_not_crossed(const lob::OrderBook& book) {
  auto bid = book.best_bid();
  auto ask = book.best_ask();
  if (bid && ask) {
    EXPECT_LT(*bid, *ask);
  }
}

// Invariant 5: the best price on each side always has nonzero resting quantity.
void expect_best_has_quantity(const lob::OrderBook& book) {
  if (auto bid = book.best_bid()) {
    EXPECT_GT(book.qty_at(lob::Side::Buy, *bid), 0u);
  }
  if (auto ask = book.best_ask()) {
    EXPECT_GT(book.qty_at(lob::Side::Sell, *ask), 0u);
  }
}

// Invariant 1: never crossed or locked after matching settles. Needs #6 (rest) and #8 (match).
TEST(InvariantTest, DISABLED_BookIsNeverCrossedOrLocked) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  book.add(2, lob::Side::Sell, lob::OrderType::Limit, 60, 5);
  expect_not_crossed(book);
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.best_ask(), 60);

  // A sell at 49 crosses the bid at 50 and must match, not rest.
  auto result = book.add(3, lob::Side::Sell, lob::OrderType::Limit, 49, 5);
  EXPECT_EQ(result.trades.size(), 1u);
  expect_not_crossed(book);
}

// Invariant 2: FIFO within a level, better prices first across levels. Needs #5, #6, #8.
TEST(InvariantTest, DISABLED_PriceTimePriorityIsRespected) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);  // earlier, same price
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 50, 1);  // later, same price
  book.add(3, lob::Side::Buy, lob::OrderType::Limit, 55, 1);  // better price

  // Aggressor at 40 hits the best bid first (55, id 3), then the earliest at 50 (id 1).
  auto result = book.add(4, lob::Side::Sell, lob::OrderType::Limit, 40, 2);
  ASSERT_EQ(result.trades.size(), 2u);
  EXPECT_EQ(result.trades[0].resting_id, 3u);
  EXPECT_EQ(result.trades[1].resting_id, 1u);
}

// Invariant 3: shares are conserved. Needs #8.
TEST(InvariantTest, DISABLED_SharesConservedAcrossMatch) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  auto result = book.add(2, lob::Side::Sell, lob::OrderType::Limit, 50, 3);

  lob::Qty traded = 0;
  for (const auto& t : result.trades) traded += t.quantity;
  EXPECT_EQ(traded, 3u);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u - traded);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 50), 0u);  // aggressor fully filled, never rests
}

// Invariant 4: every resting id is reachable, and cancelled or filled ids are gone. Needs #6, #9.
TEST(InvariantTest, DISABLED_LookupMatchesLiveOrders) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  EXPECT_TRUE(book.cancel(1));
  EXPECT_FALSE(book.cancel(1));  // already gone
  EXPECT_EQ(book.modify(1, 60, 5).status, lob::Status::NotFound);
  EXPECT_FALSE(book.cancel(999));  // never existed
}

// Invariant 5: a level with zero quantity never remains as the best price. Needs #7, #8, #9.
TEST(InvariantTest, DISABLED_EmptiedLevelIsNotBest) {
  lob::OrderBook book(config());
  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 55, 1);
  book.cancel(2);  // the best level is now empty and must be dropped
  EXPECT_EQ(book.best_bid(), 50);
  expect_best_has_quantity(book);
}

// Invariant 6: tracked best prices equal the real best, or nullopt when empty. Needs #7.
TEST(InvariantTest, DISABLED_BestPricesTrackRealLevels) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);

  book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 1);
  book.add(2, lob::Side::Buy, lob::OrderType::Limit, 55, 1);
  EXPECT_EQ(book.best_bid(), 55);

  book.cancel(2);
  EXPECT_EQ(book.best_bid(), 50);
}

}  // namespace
