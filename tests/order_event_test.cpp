#include <gtest/gtest.h>

#include <set>

#include "lob/order_event.hpp"

namespace {

TEST(OrderEventTest, EachKindCanBeConstructed) {
  const lob::OrderEvent received{.sequence = 1, .kind = lob::EventKind::Received, .order_id = 10,
                                 .side = lob::Side::Buy, .price = std::nullopt, .size = 5};
  const lob::OrderEvent open{.sequence = 2, .kind = lob::EventKind::Open, .order_id = 10,
                             .side = lob::Side::Buy, .price = 50, .size = 5};
  const lob::OrderEvent done{.sequence = 3, .kind = lob::EventKind::Done, .order_id = 10,
                             .side = lob::Side::Buy, .price = 50, .size = 0};
  const lob::OrderEvent match{.sequence = 4, .kind = lob::EventKind::Match, .order_id = 10,
                              .side = lob::Side::Buy, .price = 50, .size = 2};
  const lob::OrderEvent change{.sequence = 5, .kind = lob::EventKind::Change, .order_id = 10,
                               .side = lob::Side::Buy, .price = 50, .size = 3};

  EXPECT_EQ(received.kind, lob::EventKind::Received);
  EXPECT_EQ(open.kind, lob::EventKind::Open);
  EXPECT_EQ(done.kind, lob::EventKind::Done);
  EXPECT_EQ(match.kind, lob::EventKind::Match);
  EXPECT_EQ(change.kind, lob::EventKind::Change);
  EXPECT_EQ(received.price, std::nullopt);
  EXPECT_EQ(open.price, 50);
}

TEST(OrderEventTest, KindsAreDistinct) {
  std::set<int> values = {
      static_cast<int>(lob::EventKind::Received), static_cast<int>(lob::EventKind::Open),
      static_cast<int>(lob::EventKind::Done),     static_cast<int>(lob::EventKind::Match),
      static_cast<int>(lob::EventKind::Change),
  };
  EXPECT_EQ(values.size(), 5u);
}

TEST(OrderEventTest, EventsCompareByAllFields) {
  const lob::OrderEvent a{.sequence = 1, .kind = lob::EventKind::Open, .order_id = 7,
                          .side = lob::Side::Sell, .price = 60, .size = 4};
  lob::OrderEvent b = a;
  EXPECT_EQ(a, b);
  b.size = 5;
  EXPECT_NE(a, b);
}

}  // namespace
