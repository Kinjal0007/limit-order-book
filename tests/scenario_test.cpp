#include <gtest/gtest.h>

#include <vector>

#include "lob/order_book.hpp"

// A fixed sequence of adds, cancels, modifies and crossing orders. The expected
// trades and final book were worked out by hand, step by step, before the test
// was run. Each step's comment shows the book after that step.

namespace {

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 10, .max_price = 100};
}

using lob::Side;
using lob::OrderType;
using lob::Trade;

TEST(ScenarioTest, FixedSequenceProducesExpectedTradesAndFinalBook) {
  lob::OrderBook book(config());
  std::vector<Trade> trades;
  auto run = [&](lob::AddResult r) { trades.insert(trades.end(), r.trades.begin(), r.trades.end()); };

  // 1. Two bids rest. bids: 50:[1 q10]
  run(book.add(1, Side::Buy, OrderType::Limit, 50, 10));
  // 2. bids: 52:[2 q4], 50:[1 q10]
  run(book.add(2, Side::Buy, OrderType::Limit, 52, 4));
  // 3. An ask rests. asks: 55:[3 q6]
  run(book.add(3, Side::Sell, OrderType::Limit, 55, 6));
  // 4. An ask at 53 rests inside the spread. asks: 53:[4 q5], 55:[3 q6]
  run(book.add(4, Side::Sell, OrderType::Limit, 53, 5));

  // 5. Buy 7 at 54 crosses the ask at 53. It fills 5 at 53, then stops because 55 > 54.
  //    The unfilled 2 rests as a bid. bids: 54:[5 q2], 52:[2 q4], 50:[1 q10]. asks: 55:[3 q6]
  run(book.add(5, Side::Buy, OrderType::Limit, 54, 7));
  EXPECT_EQ(trades.size(), 1u);

  // 6. Cancel bid 2. bids: 54:[5 q2], 50:[1 q10]
  EXPECT_TRUE(book.cancel(2));

  // 7. Size decrease on bid 1 at the same price keeps its place. bids: 50:[1 q6]
  EXPECT_EQ(book.modify(1, 50, 6).status, lob::Status::Accepted);

  // 8. Reprice ask 3 to 56, which does not cross bid 54. asks: 56:[3 q6]
  EXPECT_EQ(book.modify(3, 56, 6).status, lob::Status::Accepted);

  // 9. Sell 4 at 54 hits bid 5 (q2) at 54. The unfilled 2 rests as an ask.
  //    bids: 50:[1 q6]. asks: 54:[6 q2], 56:[3 q6]
  run(book.add(6, Side::Sell, OrderType::Limit, 54, 4));

  // 10. Market buy 5 takes ask 6 (q2) at 54, then ask 3 (3 of 6) at 56. Remainder dropped.
  //     asks: 56:[3 q3]
  run(book.add(7, Side::Buy, OrderType::Market, std::nullopt, 5));

  // 11. Sell 10 at 50 hits bid 1 (q6) at 50. The unfilled 4 rests as an ask at 50.
  //     bids: none. asks: 50:[8 q4], 56:[3 q3]
  run(book.add(8, Side::Sell, OrderType::Limit, 50, 10));

  // 12. Buy 2 at 49 is below ask 50, so it rests. bids: 49:[9 q2]
  run(book.add(9, Side::Buy, OrderType::Limit, 49, 2));

  // 13. Cancel ask 8. asks: 56:[3 q3]
  EXPECT_TRUE(book.cancel(8));

  // 14. Reprice bid 9 to 56, which crosses ask 3 (q3). Fills 2, leaves ask 3 with q1.
  //     bids: none. asks: 56:[3 q1]
  run(book.modify(9, 56, 2));

  const std::vector<Trade> expected = {
      {.aggressor_id = 5, .resting_id = 4, .price = 53, .quantity = 5},
      {.aggressor_id = 6, .resting_id = 5, .price = 54, .quantity = 2},
      {.aggressor_id = 7, .resting_id = 6, .price = 54, .quantity = 2},
      {.aggressor_id = 7, .resting_id = 3, .price = 56, .quantity = 3},
      {.aggressor_id = 8, .resting_id = 1, .price = 50, .quantity = 6},
      {.aggressor_id = 9, .resting_id = 3, .price = 56, .quantity = 2},
  };
  EXPECT_EQ(trades, expected);

  // Final book.
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), 56);
  EXPECT_EQ(book.qty_at(Side::Sell, 56), 1u);
  EXPECT_EQ(book.find(1), nullptr);
  EXPECT_EQ(book.find(2), nullptr);
  EXPECT_EQ(book.find(3)->remaining, 1u);
  EXPECT_EQ(book.find(9), nullptr);
}

}  // namespace
