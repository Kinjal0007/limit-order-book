#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <string>

#include "lob/level_reconstructor.hpp"

namespace {

constexpr lob::Level2Scale kScale{.price_decimals = 2, .size_decimals = 8};

const char* kSnapshot =
    R"({"channel": "l2_data", "sequence_num": 2, "events": [{"type": "snapshot", "updates": [)"
    R"({"side": "bid", "price_level": "100.00", "new_quantity": "1.00000000"},)"
    R"({"side": "offer", "price_level": "101.00", "new_quantity": "2.00000000"}]}]})";

const char* kUpdate =
    R"({"channel": "l2_data", "sequence_num": 3, "events": [{"type": "update", "updates": [)"
    R"({"side": "bid", "price_level": "100.50", "new_quantity": "0.50000000"}]}]})";

const char* kHeartbeat = R"({"channel": "heartbeats", "sequence_num": 3})";

TEST(LevelReconstructorTest, UpdateBeforeSnapshotIsDiscarded) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  EXPECT_EQ(rebuilt.consume(kUpdate), lob::LevelReconstructor::Outcome::WaitingForSnapshot);
  EXPECT_FALSE(rebuilt.seeded());
  EXPECT_EQ(rebuilt.book().best_bid(), std::nullopt);
}

TEST(LevelReconstructorTest, SnapshotSeedsTheBookAndUpdatesFollow) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  EXPECT_EQ(rebuilt.consume(kSnapshot), lob::LevelReconstructor::Outcome::Applied);
  EXPECT_TRUE(rebuilt.seeded());
  EXPECT_EQ(rebuilt.book().best_bid(), 10000);
  EXPECT_EQ(rebuilt.book().best_ask(), 10100);

  EXPECT_EQ(rebuilt.consume(kUpdate), lob::LevelReconstructor::Outcome::Applied);
  EXPECT_EQ(rebuilt.book().best_bid(), 10050);
  EXPECT_EQ(rebuilt.book().size_at(lob::Side::Buy, 10050), 50000000u);
}

TEST(LevelReconstructorTest, NonLevel2MessagesAreReportedNotApplied) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  rebuilt.consume(kSnapshot);
  EXPECT_EQ(rebuilt.consume(kHeartbeat), lob::LevelReconstructor::Outcome::NotLevel2);
  EXPECT_EQ(rebuilt.book().best_bid(), 10000);
}

TEST(LevelReconstructorTest, RepeatedMessageIsAGapThatClearsTheBook) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  rebuilt.consume(kSnapshot);
  rebuilt.consume(kUpdate);
  EXPECT_EQ(rebuilt.consume(kUpdate), lob::LevelReconstructor::Outcome::Gap);
  EXPECT_EQ(rebuilt.gaps(), 1u);
  EXPECT_FALSE(rebuilt.seeded());
  EXPECT_EQ(rebuilt.book().best_bid(), std::nullopt);
}

// Set LOB_RECORDING to the uncompressed level2.jsonl. The whole session must
// reconstruct with no rejected messages.
TEST(LevelReconstructorTest, WholeRecordingReconstructsWithoutRejections) {
  const char* path = std::getenv("LOB_RECORDING");
  if (path == nullptr) GTEST_SKIP() << "set LOB_RECORDING to the uncompressed level2.jsonl";

  std::ifstream in(path);
  ASSERT_TRUE(in.is_open()) << path;

  // Price ticks are cents. The venue's snapshot includes levels up to 100,000,000.00,
  // so the range must cover that; a narrower range rejects the snapshot.
  lob::LevelReconstructor rebuilt(1, 10000000000, kScale);
  std::string line;
  std::size_t applied = 0;
  std::size_t rejected = 0;
  while (std::getline(in, line)) {
    switch (rebuilt.consume(line)) {
      case lob::LevelReconstructor::Outcome::Applied:
        ++applied;
        break;
      case lob::LevelReconstructor::Outcome::WaitingForSnapshot:
      case lob::LevelReconstructor::Outcome::NotLevel2:
        break;
      default:
        ++rejected;
        break;
    }
  }
  EXPECT_TRUE(rebuilt.seeded());
  EXPECT_EQ(applied, 33428u);  // the snapshot plus 33,427 updates
  EXPECT_EQ(rejected, 0u);
  EXPECT_EQ(rebuilt.gaps(), 0u);
}

TEST(LevelReconstructorGapTest, SkippedSequenceClearsBookAndWaitsForSnapshot) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  rebuilt.consume(kSnapshot);  // sequence 2
  EXPECT_EQ(rebuilt.consume(kUpdate), lob::LevelReconstructor::Outcome::Applied);  // sequence 3

  // Sequence 4 is missing, so the update at sequence 5 reveals a gap.
  const char* later =
      R"({"channel": "l2_data", "sequence_num": 5, "events": [{"type": "update", "updates": [)"
      R"({"side": "bid", "price_level": "99.00", "new_quantity": "1.00000000"}]}]})";
  EXPECT_EQ(rebuilt.consume(later), lob::LevelReconstructor::Outcome::Gap);
  EXPECT_EQ(rebuilt.gaps(), 1u);
  EXPECT_FALSE(rebuilt.seeded());
  EXPECT_EQ(rebuilt.book().best_bid(), std::nullopt);
  EXPECT_EQ(rebuilt.book().best_ask(), std::nullopt);
}

TEST(LevelReconstructorGapTest, UpdatesAfterGapAreDiscardedUntilSnapshot) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  rebuilt.consume(kSnapshot);  // sequence 2
  rebuilt.consume(kUpdate);    // sequence 3

  const char* gapped =
      R"({"channel": "l2_data", "sequence_num": 5, "events": [{"type": "update", "updates": [)"
      R"({"side": "bid", "price_level": "99.00", "new_quantity": "1.00000000"}]}]})";
  EXPECT_EQ(rebuilt.consume(gapped), lob::LevelReconstructor::Outcome::Gap);

  // Sequence 6 follows 5 contiguously, but there is no book to apply it to.
  const char* after =
      R"({"channel": "l2_data", "sequence_num": 6, "events": [{"type": "update", "updates": [)"
      R"({"side": "bid", "price_level": "98.00", "new_quantity": "1.00000000"}]}]})";
  EXPECT_EQ(rebuilt.consume(after), lob::LevelReconstructor::Outcome::WaitingForSnapshot);
  EXPECT_FALSE(rebuilt.seeded());
  EXPECT_EQ(rebuilt.book().best_bid(), std::nullopt);
}

TEST(LevelReconstructorGapTest, GapInHeartbeatsIsDetected) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  rebuilt.consume(kSnapshot);                                       // sequence 2
  EXPECT_EQ(rebuilt.consume(R"({"channel": "heartbeats", "sequence_num": 5})"),
            lob::LevelReconstructor::Outcome::Gap);                 // 3 and 4 missing
  EXPECT_EQ(rebuilt.gaps(), 1u);
}

TEST(LevelReconstructorGapTest, NewSnapshotReseedsAfterGap) {
  lob::LevelReconstructor rebuilt(1, 100000000, kScale);
  rebuilt.consume(kSnapshot);
  rebuilt.consume(kUpdate);
  rebuilt.consume(R"({"channel": "l2_data", "sequence_num": 9, "events": [{"type": "update", "updates": [)"
                  R"({"side": "bid", "price_level": "99.00", "new_quantity": "1.00000000"}]}]})");  // gap
  EXPECT_FALSE(rebuilt.seeded());

  // A new connection starts again at sequence 0 with its own snapshot.
  const char* fresh =
      R"({"channel": "l2_data", "sequence_num": 0, "events": [{"type": "snapshot", "updates": [)"
      R"({"side": "bid", "price_level": "70.00", "new_quantity": "3.00000000"}]}]})";
  EXPECT_EQ(rebuilt.consume(fresh), lob::LevelReconstructor::Outcome::Applied);
  EXPECT_TRUE(rebuilt.seeded());
  EXPECT_EQ(rebuilt.book().best_bid(), 7000);
  EXPECT_EQ(rebuilt.book().size_at(lob::Side::Buy, 10050), 0u);
  EXPECT_EQ(rebuilt.consume(R"({"channel": "l2_data", "sequence_num": 1, "events": [{"type": "update", "updates": [)"
                            R"({"side": "bid", "price_level": "71.00", "new_quantity": "1.00000000"}]}]})"),
            lob::LevelReconstructor::Outcome::Applied);
  EXPECT_EQ(rebuilt.book().best_bid(), 7100);
}

}  // namespace
