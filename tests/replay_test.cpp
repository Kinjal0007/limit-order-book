#include <gtest/gtest.h>

#include "lob/order_book.hpp"

// The venue replay primitives. They apply decisions the venue already made and
// never match. Unknown ids are no-ops, so a feed gap cannot corrupt the book.

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

TEST(ReplayTest, AddRestingPlacesOrderWithGivenId) {
  lob::OrderBook book(config());
  EXPECT_TRUE(book.add_resting(7, lob::Side::Buy, 50, 5));
  ASSERT_NE(book.find(7), nullptr);
  EXPECT_EQ(book.find(7)->remaining, 5u);
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
}

TEST(ReplayTest, AddRestingKeepsArrivalOrderAtALevel) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Sell, 60, 2);
  book.add_resting(2, lob::Side::Sell, 60, 3);
  EXPECT_EQ(book.level_at(lob::Side::Sell, 60)->front()->id, 1u);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 60), 5u);
}

TEST(ReplayTest, AddRestingRejectsDuplicateIdOutOfRangeZeroSizeAndCrossing) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 5);
  book.add_resting(2, lob::Side::Sell, 60, 5);

  EXPECT_FALSE(book.add_resting(1, lob::Side::Buy, 51, 2));  // duplicate id
  EXPECT_FALSE(book.add_resting(3, lob::Side::Buy, 200, 2));  // outside the range
  EXPECT_FALSE(book.add_resting(4, lob::Side::Buy, 50, 0));  // zero size
  EXPECT_FALSE(book.add_resting(5, lob::Side::Buy, 60, 2));  // would cross the ask at 60

  EXPECT_EQ(book.find(3), nullptr);
  EXPECT_EQ(book.find(5), nullptr);
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.best_ask(), 60);
}

TEST(ReplayTest, ReduceLowersSizeAndRemovesAtZero) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 5);

  EXPECT_TRUE(book.reduce(1, 2));
  EXPECT_EQ(book.find(1)->remaining, 3u);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 3u);

  EXPECT_TRUE(book.reduce(1, 3));
  EXPECT_EQ(book.find(1), nullptr);
  EXPECT_EQ(book.level_at(lob::Side::Buy, 50), nullptr);
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(ReplayTest, SetSizeSetsRemainingOutrightAndKeepsPosition) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 2);
  book.add_resting(2, lob::Side::Buy, 50, 4);

  EXPECT_TRUE(book.set_size(1, 6));  // increase in place
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 10u);
  EXPECT_EQ(book.level_at(lob::Side::Buy, 50)->front()->id, 1u);

  EXPECT_TRUE(book.set_size(1, 1));  // decrease in place
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
  EXPECT_EQ(book.level_at(lob::Side::Buy, 50)->front()->id, 1u);
}

TEST(ReplayTest, SetSizeZeroRemovesOrder) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 2);
  EXPECT_TRUE(book.set_size(1, 0));
  EXPECT_EQ(book.find(1), nullptr);
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(ReplayTest, RemoveDeletesOrderById) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 2);
  book.add_resting(2, lob::Side::Buy, 55, 2);

  EXPECT_TRUE(book.remove(2));
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_FALSE(book.remove(2));
}

TEST(ReplayTest, ClearEmptiesTheBook) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 2);
  book.add_resting(2, lob::Side::Sell, 60, 2);
  book.clear();
  EXPECT_EQ(book.find(1), nullptr);
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST(ReplayTest, UnknownIdsAreNoOpsNotErrors) {
  lob::OrderBook book(config());
  book.add_resting(1, lob::Side::Buy, 50, 5);

  EXPECT_FALSE(book.reduce(99, 1));
  EXPECT_FALSE(book.set_size(99, 3));
  EXPECT_FALSE(book.remove(99));
  EXPECT_EQ(book.find(1)->remaining, 5u);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 5u);
}

TEST(ReplayTest, HandBuiltSequenceProducesExpectedBook) {
  lob::OrderBook book(config());
  // open bid 50 x5, open ask 60 x5, change bid to x3, done ask (filled by the venue), open ask 65 x2.
  EXPECT_TRUE(book.add_resting(1, lob::Side::Buy, 50, 5));
  EXPECT_TRUE(book.add_resting(2, lob::Side::Sell, 60, 5));
  EXPECT_TRUE(book.set_size(1, 3));
  EXPECT_TRUE(book.reduce(2, 5));
  EXPECT_TRUE(book.add_resting(3, lob::Side::Sell, 65, 2));

  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.qty_at(lob::Side::Buy, 50), 3u);
  EXPECT_EQ(book.best_ask(), 65);
  EXPECT_EQ(book.qty_at(lob::Side::Sell, 65), 2u);
  EXPECT_EQ(book.find(2), nullptr);
}

}  // namespace
