#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <string>

#include "lob/level2_reader.hpp"
#include "lob/sequence_tracker.hpp"

namespace {

constexpr lob::Level2Scale kBtcUsd{.price_decimals = 2, .size_decimals = 8};

// A real update message from the recorded BTC-USD session (sequence 1).
constexpr const char* kRealUpdate =
    R"({"channel": "l2_data", "timestamp": "2026-12-27T11:28:25.246955606Z", "sequence_num": 1, )"
    R"("events": [{"type": "update", "product_id": "BTC-USD", "updates": [{"side": "bid", )"
    R"("event_time": "2026-12-27T11:28:25.177221Z", "price_level": "43492.25", "new_quantity": "0.0180704"}]}]})";

TEST(DecimalToUnitsTest, ConvertsExactly) {
  EXPECT_EQ(lob::decimal_to_units("43492.25", 2), 4349225);
  EXPECT_EQ(lob::decimal_to_units("0.0180704", 8), 1807040);
  EXPECT_EQ(lob::decimal_to_units("5", 2), 500);
  EXPECT_EQ(lob::decimal_to_units("0.5", 8), 50000000);
  EXPECT_EQ(lob::decimal_to_units(".5", 2), 50);
  EXPECT_EQ(lob::decimal_to_units("0", 2), 0);
}

TEST(DecimalToUnitsTest, RejectsMoreDecimalPlacesThanScale) {
  EXPECT_THROW(lob::decimal_to_units("49716.745", 2), std::runtime_error);
}

TEST(DecimalToUnitsTest, RejectsNonDecimalText) {
  EXPECT_THROW(lob::decimal_to_units("-1.00", 2), std::runtime_error);
  EXPECT_THROW(lob::decimal_to_units("1e3", 2), std::runtime_error);
  EXPECT_THROW(lob::decimal_to_units("", 2), std::runtime_error);
  EXPECT_THROW(lob::decimal_to_units(".", 2), std::runtime_error);
}

TEST(Level2ReaderTest, ParsesRealUpdateLine) {
  auto message = lob::parse_level2_line(kRealUpdate, kBtcUsd);
  ASSERT_TRUE(message.has_value());
  EXPECT_EQ(message->sequence, 1u);
  EXPECT_FALSE(message->snapshot);
  EXPECT_EQ(message->timestamp, "2026-12-27T11:28:25.246955606Z");
  ASSERT_EQ(message->changes.size(), 1u);
  EXPECT_EQ(message->changes[0], (lob::LevelChange{.side = lob::Side::Buy, .price = 4349225, .size = 1807040}));
}

TEST(Level2ReaderTest, AcceptsRecordedLineWithReceiveTimeWrapper) {
  const std::string wrapped = std::string(R"({"received_at": "2026-12-27T11:28:25.3Z", "message": )") + kRealUpdate + "}";
  auto message = lob::parse_level2_line(wrapped, kBtcUsd);
  ASSERT_TRUE(message.has_value());
  EXPECT_EQ(message->sequence, 1u);
  EXPECT_EQ(message->changes.size(), 1u);
}

TEST(Level2ReaderTest, OfferSideMapsToSell) {
  const char* line =
      R"({"channel": "l2_data", "sequence_num": 7, "events": [{"type": "update", "updates": )"
      R"([{"side": "offer", "price_level": "43500.00", "new_quantity": "0.10000000"}]}]})";
  auto message = lob::parse_level2_line(line, kBtcUsd);
  ASSERT_TRUE(message.has_value());
  EXPECT_EQ(message->changes[0].side, lob::Side::Sell);
  EXPECT_EQ(message->changes[0].price, 4350000);
  EXPECT_EQ(message->changes[0].size, 10000000u);
}

TEST(Level2ReaderTest, ZeroSizeIsKeptAsRemoval) {
  const char* line =
      R"({"channel": "l2_data", "sequence_num": 8, "events": [{"type": "update", "updates": )"
      R"([{"side": "bid", "price_level": "43492.25", "new_quantity": "0.00000000"}]}]})";
  auto message = lob::parse_level2_line(line, kBtcUsd);
  ASSERT_TRUE(message.has_value());
  EXPECT_EQ(message->changes[0].size, 0u);
}

TEST(Level2ReaderTest, SnapshotIsFlaggedAndCarriesAllLevels) {
  const char* line =
      R"({"channel": "l2_data", "sequence_num": 0, "events": [{"type": "snapshot", "updates": [)"
      R"({"side": "bid", "price_level": "100.00", "new_quantity": "1.0"},)"
      R"({"side": "offer", "price_level": "101.00", "new_quantity": "2.0"}]}]})";
  auto message = lob::parse_level2_line(line, kBtcUsd);
  ASSERT_TRUE(message.has_value());
  EXPECT_TRUE(message->snapshot);
  EXPECT_EQ(message->sequence, 0u);
  EXPECT_EQ(message->changes.size(), 2u);
}

TEST(Level2ReaderTest, NonLevel2ChannelsAreSkipped) {
  EXPECT_EQ(lob::parse_level2_line(R"({"channel": "heartbeats", "sequence_num": 3})", kBtcUsd), std::nullopt);
  EXPECT_EQ(lob::parse_level2_line(R"({"type": "subscriptions", "channel": "subscriptions"})", kBtcUsd),
            std::nullopt);
}

TEST(Level2ReaderTest, MalformedLevel2IsRejected) {
  EXPECT_THROW(lob::parse_level2_line("not json", kBtcUsd), std::runtime_error);
  EXPECT_THROW(lob::parse_level2_line(R"({"channel": "l2_data", "events": []})", kBtcUsd), std::runtime_error);
  EXPECT_THROW(
      lob::parse_level2_line(
          R"({"channel": "l2_data", "sequence_num": 1, "events": [{"type": "update", "updates": [{"side": "mid", "price_level": "1.00", "new_quantity": "1"}]}]})",
          kBtcUsd),
      std::runtime_error);
  EXPECT_THROW(lob::parse_level2_line(R"({"channel": "error", "message": "boom"})", kBtcUsd), std::runtime_error);
}

// Set LOB_RECORDING to the uncompressed level2.jsonl to decode the whole session.
// The gzipped copy in data/ is decompressed with `gunzip -k` first.
TEST(Level2ReaderTest, DecodesWholeRecordingWhenProvided) {
  const char* path = std::getenv("LOB_RECORDING");
  if (path == nullptr) GTEST_SKIP() << "set LOB_RECORDING to the uncompressed level2.jsonl";

  std::ifstream in(path);
  ASSERT_TRUE(in.is_open()) << path;

  std::string line;
  std::size_t level2_messages = 0;
  std::size_t snapshots = 0;
  std::size_t changes = 0;
  std::uint64_t previous = 0;
  bool first = true;
  while (std::getline(in, line)) {
    auto message = lob::parse_level2_line(line, kBtcUsd);
    if (!message) continue;
    ++level2_messages;
    if (message->snapshot) ++snapshots;
    changes += message->changes.size();
    if (!first) {
      ASSERT_GT(message->sequence, previous);
    }
    previous = message->sequence;
    first = false;
  }
  // Counts from data/coinbase-btc-usd/manifest.json.
  EXPECT_EQ(level2_messages, 33428u);
  EXPECT_EQ(snapshots, 1u);
  EXPECT_GT(changes, 0u);
}

}  // namespace

namespace {

TEST(StreamSequenceTest, ReadsSequenceFromAnyChannel) {
  EXPECT_EQ(lob::stream_sequence(R"({"channel": "heartbeats", "sequence_num": 9})"), 9u);
  EXPECT_EQ(lob::stream_sequence(kRealUpdate), 1u);
  EXPECT_EQ(lob::stream_sequence(R"({"received_at": "x", "message": {"channel": "heartbeats", "sequence_num": 4}})"), 4u);
  EXPECT_EQ(lob::stream_sequence(R"({"type": "subscriptions", "channel": "subscriptions"})"), std::nullopt);
}

TEST(SequenceTrackerTest, AcceptsContiguousAndRejectsGapsAndRepeats) {
  lob::SequenceTracker tracker;
  EXPECT_TRUE(tracker.accept(0));
  EXPECT_TRUE(tracker.accept(1));
  EXPECT_FALSE(tracker.accept(3));  // gap: 2 is missing
  EXPECT_TRUE(tracker.accept(4));   // recovers from the last seen number
  EXPECT_FALSE(tracker.accept(4));  // repeat
}

// Same environment variable as the whole-recording test.
TEST(SequenceTrackerTest, WholeStreamIsContiguousWhenRecordingProvided) {
  const char* path = std::getenv("LOB_RECORDING");
  if (path == nullptr) GTEST_SKIP() << "set LOB_RECORDING to the uncompressed level2.jsonl";

  std::ifstream in(path);
  ASSERT_TRUE(in.is_open()) << path;
  lob::SequenceTracker tracker;
  std::string line;
  std::size_t count = 0;
  while (std::getline(in, line)) {
    auto sequence = lob::stream_sequence(line);
    ASSERT_TRUE(sequence.has_value());
    ASSERT_TRUE(tracker.accept(*sequence)) << "gap or repeat at sequence " << *sequence;
    ++count;
  }
  EXPECT_EQ(count, 35230u);
}

}  // namespace
