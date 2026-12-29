#include <gtest/gtest.h>

#include <set>
#include <vector>

#include "lob/order_book.hpp"
#include "workload.hpp"

namespace {

lob::BookConfig book_config() {
  return lob::BookConfig{.tick_size = 1, .min_price = 1, .max_price = 10000};
}

// Runs the workload for `count` operations and records each outcome.
std::vector<OperationResult> run(WorkloadConfig config, int count) {
  lob::OrderBook book(book_config());
  SyntheticWorkload workload(config);
  std::vector<OperationResult> outcomes;
  for (int i = 0; i < count; ++i) {
    outcomes.push_back(workload.apply(book, static_cast<lob::OrderId>(i + 1)));
  }
  return outcomes;
}

TEST(SyntheticWorkloadTest, SameSeedGivesTheSameSequence) {
  WorkloadConfig config;
  config.seed = 42;
  auto a = run(config, 2000);
  auto b = run(config, 2000);
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].kind, b[i].kind) << "operation " << i;
    EXPECT_EQ(a[i].trades, b[i].trades) << "operation " << i;
  }
}

TEST(SyntheticWorkloadTest, DifferentSeedsGiveDifferentSequences) {
  WorkloadConfig first, second;
  first.seed = 1;
  second.seed = 2;
  auto a = run(first, 500);
  auto b = run(second, 500);
  bool differ = false;
  for (std::size_t i = 0; i < a.size(); ++i) differ = differ || a[i].kind != b[i].kind || a[i].trades != b[i].trades;
  EXPECT_TRUE(differ);
}

TEST(SyntheticWorkloadTest, MixIsWeightedTowardAddsAndCancels) {
  WorkloadConfig config;
  config.seed = 7;
  auto outcomes = run(config, 20000);
  std::size_t adds = 0, cancels = 0, matches = 0;
  for (const auto& o : outcomes) {
    if (o.kind == OperationKind::Add) ++adds;
    if (o.kind == OperationKind::Cancel) ++cancels;
    if (o.kind == OperationKind::Match) ++matches;
  }
  // Adds and cancels make up most of the operations; matches are a minority.
  EXPECT_GT(adds + cancels, outcomes.size() * 7 / 10);
  EXPECT_GT(matches, 0u);
  EXPECT_LT(matches, outcomes.size() / 4);
}

TEST(SyntheticWorkloadTest, NoCrossingWhenCrossShareIsZero) {
  // With no crossing adds, passive orders never trade; market orders are not generated here.
  WorkloadConfig config;
  config.seed = 3;
  config.cross_percent = 0;
  config.add_percent = 60;
  config.cancel_percent = 40;
  auto outcomes = run(config, 5000);
  for (const auto& o : outcomes) EXPECT_EQ(o.trades, 0u);
}

TEST(SyntheticWorkloadTest, CrossingAddsProduceMatches) {
  WorkloadConfig config;
  config.seed = 5;
  config.cross_percent = 50;
  auto outcomes = run(config, 5000);
  std::size_t matches = 0;
  for (const auto& o : outcomes) matches += o.kind == OperationKind::Match ? 1 : 0;
  EXPECT_GT(matches, 100u);
}

TEST(SyntheticWorkloadTest, LiveOrderIdsAreNotReusedByTheWorkload) {
  // Ids are supplied by the caller, one per operation, so the workload never repeats one.
  WorkloadConfig config;
  config.seed = 9;
  lob::OrderBook book(book_config());
  SyntheticWorkload workload(config);
  std::set<lob::OrderId> seen;
  for (lob::OrderId id = 1; id <= 1000; ++id) {
    workload.apply(book, id);
    EXPECT_TRUE(seen.insert(id).second);
  }
}

}  // namespace
