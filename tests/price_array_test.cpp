#include <gtest/gtest.h>

#include "lob/price_array.hpp"

namespace {

TEST(PriceArrayTest, BestIsHighestForBidsAndLowestForAsks) {
  lob::PriceArray bids(10, 100, /*best_is_high=*/true);
  lob::PriceArray asks(10, 100, /*best_is_high=*/false);
  for (lob::Price p : {50, 60, 55}) {
    bids.inserted(p);
    asks.inserted(p);
  }
  EXPECT_EQ(bids.best(), 60);
  EXPECT_EQ(asks.best(), 50);
}

TEST(PriceArrayTest, EmptyingBestScansToNextBest) {
  lob::PriceArray bids(10, 100, true);
  lob::Order at50{.id = 1, .side = lob::Side::Buy, .price = 50, .remaining = 1};
  lob::Order at60{.id = 2, .side = lob::Side::Buy, .price = 60, .remaining = 1};
  bids.level(50).append(&at50);
  bids.inserted(50);
  bids.level(60).append(&at60);
  bids.inserted(60);
  ASSERT_EQ(bids.best(), 60);

  bids.level(60).remove(&at60);  // the best level empties
  bids.emptied(60);
  EXPECT_EQ(bids.best(), 50);
}

TEST(PriceArrayTest, EmptyingLastLevelLeavesNoBest) {
  lob::PriceArray asks(10, 100, false);
  lob::Order at70{.id = 1, .side = lob::Side::Sell, .price = 70, .remaining = 1};
  asks.level(70).append(&at70);
  asks.inserted(70);
  asks.level(70).remove(&at70);
  asks.emptied(70);
  EXPECT_EQ(asks.best(), std::nullopt);
}

TEST(PriceArrayTest, EmptyingANonBestLevelKeepsBest) {
  lob::PriceArray bids(10, 100, true);
  lob::Order at50{.id = 1, .side = lob::Side::Buy, .price = 50, .remaining = 1};
  lob::Order at60{.id = 2, .side = lob::Side::Buy, .price = 60, .remaining = 1};
  bids.level(50).append(&at50);
  bids.inserted(50);
  bids.level(60).append(&at60);
  bids.inserted(60);
  bids.level(50).remove(&at50);
  bids.emptied(50);
  EXPECT_EQ(bids.best(), 60);
}

TEST(PriceArrayTest, FindReturnsNullForEmptyOrOutOfRange) {
  lob::PriceArray bids(10, 100, true);
  EXPECT_EQ(bids.find(50), nullptr);
  EXPECT_EQ(bids.find(200), nullptr);
  EXPECT_FALSE(bids.in_range(9));
  EXPECT_TRUE(bids.in_range(100));
}

}  // namespace
