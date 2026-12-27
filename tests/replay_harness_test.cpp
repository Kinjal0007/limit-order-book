#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "lob/replay.hpp"

namespace {

constexpr lob::Level2Scale kScale{.price_decimals = 2, .size_decimals = 8};

// A small session: a heartbeat before any snapshot, a snapshot, updates, a
// heartbeat, a gap, then a fresh connection that starts with its own snapshot.
std::string synthetic_session() {
  return std::string(
             R"({"channel": "heartbeats", "sequence_num": 0})") + "\n" +
         R"({"channel": "l2_data", "sequence_num": 1, "events": [{"type": "update", "updates": [{"side": "bid", "price_level": "1.00", "new_quantity": "1.00000000"}]}]})" "\n" +
         R"({"channel": "l2_data", "sequence_num": 2, "events": [{"type": "snapshot", "updates": [{"side": "bid", "price_level": "100.00", "new_quantity": "1.00000000"}, {"side": "offer", "price_level": "101.00", "new_quantity": "2.00000000"}]}]})" "\n" +
         R"({"channel": "l2_data", "sequence_num": 3, "events": [{"type": "update", "updates": [{"side": "bid", "price_level": "100.50", "new_quantity": "0.50000000"}]}]})" "\n" +
         R"({"channel": "heartbeats", "sequence_num": 4})" "\n" +
         R"({"channel": "l2_data", "sequence_num": 6, "events": [{"type": "update", "updates": [{"side": "bid", "price_level": "99.00", "new_quantity": "1.00000000"}]}]})" "\n" +
         R"({"channel": "l2_data", "sequence_num": 0, "events": [{"type": "snapshot", "updates": [{"side": "bid", "price_level": "70.00", "new_quantity": "3.00000000"}]}]})" "\n";
}

TEST(ReplayHarnessTest, ReportCountsAddUpAndSeedPointsAreRecorded) {
  std::istringstream in(synthetic_session());
  lob::LevelReconstructor rebuilt(1, 10000000000, kScale);
  auto report = lob::replay_stream(in, rebuilt);

  EXPECT_EQ(report.lines, 7u);
  EXPECT_EQ(report.not_level2, 2u);            // two heartbeats
  EXPECT_EQ(report.waiting_for_snapshot, 1u);  // the update before the first snapshot
  EXPECT_EQ(report.applied, 3u);               // snapshot, update 3, and the fresh snapshot
  EXPECT_EQ(report.gaps, 1u);                  // sequence 5 missing before the update at 6
  EXPECT_EQ(report.rejected, 0u);
  EXPECT_EQ(report.lines, report.not_level2 + report.waiting_for_snapshot + report.applied + report.gaps + report.rejected);
}

TEST(ReplayHarnessTest, SeedPointsRecordTheBookAtEachSnapshot) {
  std::istringstream in(synthetic_session());
  lob::LevelReconstructor rebuilt(1, 10000000000, kScale);
  auto report = lob::replay_stream(in, rebuilt);

  ASSERT_EQ(report.seeds.size(), 2u);
  EXPECT_EQ(report.seeds[0], (lob::SeedPoint{.sequence = 2, .best_bid = 10000, .best_ask = 10100}));
  EXPECT_EQ(report.seeds[1], (lob::SeedPoint{.sequence = 0, .best_bid = 7000, .best_ask = std::nullopt}));
  EXPECT_TRUE(report.ended_seeded);
  EXPECT_EQ(report.final_best_bid, 7000);
}

// Set LOB_RECORDING to the uncompressed level2.jsonl. The counts must match the
// manifest written at capture time.
TEST(ReplayHarnessTest, WholeRecordingMatchesManifest) {
  const char* path = std::getenv("LOB_RECORDING");
  if (path == nullptr) GTEST_SKIP() << "set LOB_RECORDING to the uncompressed level2.jsonl";

  std::ifstream in(path);
  ASSERT_TRUE(in.is_open()) << path;
  lob::LevelReconstructor rebuilt(1, 10000000000, kScale);
  auto report = lob::replay_stream(in, rebuilt);

  EXPECT_EQ(report.lines, 35230u);
  EXPECT_EQ(report.not_level2, 1802u);  // 1,800 heartbeats and 2 subscription confirmations
  EXPECT_EQ(report.applied, 33428u);    // the snapshot and 33,427 updates
  EXPECT_EQ(report.waiting_for_snapshot, 0u);
  EXPECT_EQ(report.gaps, 0u);
  EXPECT_EQ(report.rejected, 0u);
  EXPECT_EQ(report.seeds.size(), 1u);
  EXPECT_TRUE(report.ended_seeded);
  EXPECT_TRUE(report.final_best_bid.has_value());
  EXPECT_TRUE(report.final_best_ask.has_value());
  EXPECT_LT(*report.final_best_bid, *report.final_best_ask);
}

}  // namespace
