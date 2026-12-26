#include <gtest/gtest.h>

#include "lob/order_book.hpp"

// Each test encodes one of the six book invariants from #4. Until the
// matching, level, and lookup code exists (#5 to #10), the tests check the
// part of each invariant that the public interface can observe, and state
// what they will check once the feature lands.

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

// Invariant 1 and 6 helper: when both sides have a best price, bid < ask.
void expect_not_crossed(const lob::OrderBook& book) {
  auto bid = book.best_bid();
  auto ask = book.best_ask();
  if (bid && ask) {
    EXPECT_LT(*bid, *ask);
  }
}

// Invariant 6 helper: the best price has nonzero resting quantity.
void expect_best_has_quantity(const lob::OrderBook& book) {
  if (auto bid = book.best_bid()) {
    EXPECT_GT(book.qty_at(lob::Side::Buy, *bid), 0u);
  }
  if (auto ask = book.best_ask()) {
    EXPECT_GT(book.qty_at(lob::Side::Sell, *ask), 0u);
  }
}

// Invariant 1: the book is never crossed or locked after matching settles.
// Checks: bid strictly below ask. Gains teeth once #6 and #8 rest and match orders.
TEST(InvariantTest, BookIsNeverCrossedOrLocked) {
  lob::OrderBook book(config());
  expect_not_crossed(book);
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);
}

// Invariant 2: price-time priority (FIFO within a level, better prices first).
// Checks now: a rejected order does not change the book. Priority checks land with #5 to #8.
TEST(InvariantTest, PriceTimePriorityHoldsForRejectedOrders) {
  lob::OrderBook book(config());
  auto result = book.add(1, lob::Side::Buy, lob::OrderType::Limit, 5, 1);  // out of range
  EXPECT_EQ(result.status, lob::Status::InvalidPrice);
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 5), 0u);
}

// Invariant 3: shares are conserved across a match.
// Checks now: a resting, non-crossing add produces no trades.
// Conservation (sum of trade quantities equals the reduction on both sides) lands with #8.
TEST(InvariantTest, SharesConservedWhenNoMatchOccurs) {
  lob::OrderBook book(config());
  auto result = book.add(1, lob::Side::Buy, lob::OrderType::Limit, 50, 5);
  EXPECT_EQ(result.status, lob::Status::Accepted);
  EXPECT_TRUE(result.trades.empty());
}

// Invariant 4: every resting order is reachable by id, and every id in the lookup maps to a live order.
// Checks now: cancelling an id that was never added removes nothing.
// Full lookup consistency lands with #6 and #9.
TEST(InvariantTest, LookupHasNoPhantomIds) {
  lob::OrderBook book(config());
  EXPECT_FALSE(book.cancel(42));
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

// Invariant 5: a price level with zero resting quantity never persists as the best bid or offer.
// Checks now: an empty book exposes no best price and no zero-quantity best.
TEST(InvariantTest, EmptyLevelIsNeverBest) {
  lob::OrderBook book(config());
  expect_best_has_quantity(book);
  EXPECT_EQ(book.best_ask(), std::nullopt);
}

// Invariant 6: the tracked best bid and offer equal the real best price on each side, or the empty sentinel (nullopt).
// Checks now: an empty book reports the empty sentinel on both sides.
// Tracking against real levels lands with #7.
TEST(InvariantTest, BestPricesMatchRealOrEmptySentinel) {
  lob::OrderBook book(config());
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);
  expect_not_crossed(book);
}

}  // namespace
