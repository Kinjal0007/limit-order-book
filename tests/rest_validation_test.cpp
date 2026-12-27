#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "lob/rest_validation.hpp"

namespace {

constexpr lob::Level2Scale kScale{.price_decimals = 2, .size_decimals = 8};

lob::LevelChange level(lob::Side side, lob::Price price, lob::Qty size) {
  return lob::LevelChange{.side = side, .price = price, .size = size};
}

lob::RestBook rest(std::vector<lob::LevelChange> levels) {
  return lob::RestBook{.exchange_time = "2026-12-27T11:28:26.903013Z", .levels = std::move(levels)};
}

TEST(CompareWithinRestRangeTest, IdenticalBookHasNoDifferences) {
  auto book = std::vector{level(lob::Side::Buy, 100, 5), level(lob::Side::Sell, 110, 3)};
  EXPECT_TRUE(lob::compare_within_rest_range(book, rest(book)).empty());
}

TEST(CompareWithinRestRangeTest, ReportsSizeMismatchAndMissingLevel) {
  auto snapshot = rest({level(lob::Side::Buy, 100, 5), level(lob::Side::Buy, 99, 2)});
  auto book = std::vector{level(lob::Side::Buy, 100, 4)};  // size differs at 100, 99 is missing

  auto differences = lob::compare_within_rest_range(book, snapshot);
  ASSERT_EQ(differences.size(), 2u);
  EXPECT_EQ(differences[0], (lob::LevelDifference{.side = lob::Side::Buy, .price = 99, .book = std::nullopt, .rest = 2u}));
  EXPECT_EQ(differences[1], (lob::LevelDifference{.side = lob::Side::Buy, .price = 100, .book = 4u, .rest = 5u}));
}

TEST(CompareWithinRestRangeTest, BookLevelsOutsideTheSnapshotRangeAreNotDifferences) {
  // The snapshot lists 100 to 101 on the ask side, so a book ask at 150 is outside its reach.
  auto snapshot = rest({level(lob::Side::Sell, 100, 1), level(lob::Side::Sell, 101, 2)});
  auto book = std::vector{level(lob::Side::Sell, 100, 1), level(lob::Side::Sell, 101, 2), level(lob::Side::Sell, 150, 9)};
  EXPECT_TRUE(lob::compare_within_rest_range(book, snapshot).empty());
}

TEST(ParseRestBookTest, ReadsBothSidesAndTheExchangeTime) {
  const char* json =
      R"({"pricebook": {"product_id": "BTC-USD", "time": "2026-12-27T11:28:26.903013Z",)"
      R"( "bids": [{"price": "100.00", "size": "1.50000000"}],)"
      R"( "asks": [{"price": "101.00", "size": "2.00000000"}]}, "last": "100.5"})";
  auto book = lob::parse_rest_book(json, kScale);
  EXPECT_EQ(book.exchange_time, "2026-12-27T11:28:26.903013Z");
  ASSERT_EQ(book.levels.size(), 2u);
  EXPECT_EQ(book.levels[0], level(lob::Side::Buy, 10000, 150000000));
  EXPECT_EQ(book.levels[1], level(lob::Side::Sell, 10100, 200000000));
}

TEST(ValidateStreamTest, SnapshotIsCheckedAtItsExchangeTime) {
  // The book is seeded at 10:00:00.1. A REST snapshot at 10:00:00.5 must reflect the update at 10:00:00.3,
  // and not the one at 10:00:00.7.
  const std::string stream =
      R"({"channel": "l2_data", "sequence_num": 0, "events": [{"type": "snapshot", "updates": [)"
      R"({"side": "bid", "event_time": "2026-12-27T10:00:00.100000Z", "price_level": "100.00", "new_quantity": "1.00000000"}]}]})"
      "\n"
      R"({"channel": "l2_data", "sequence_num": 1, "events": [{"type": "update", "updates": [)"
      R"({"side": "bid", "event_time": "2026-12-27T10:00:00.300000Z", "price_level": "100.00", "new_quantity": "2.00000000"}]}]})"
      "\n"
      R"({"channel": "l2_data", "sequence_num": 2, "events": [{"type": "update", "updates": [)"
      R"({"side": "bid", "event_time": "2026-12-27T10:00:00.700000Z", "price_level": "100.00", "new_quantity": "3.00000000"}]}]})"
      "\n";

  auto snapshot = lob::RestBook{.exchange_time = "2026-12-27T10:00:00.5Z",
                                .levels = {level(lob::Side::Buy, 10000, 200000000)}};
  std::istringstream in(stream);
  lob::LevelReconstructor rebuilt(1, 10000000000, kScale);
  auto checks = lob::validate_stream(in, rebuilt, {snapshot});

  ASSERT_EQ(checks.size(), 1u);
  EXPECT_TRUE(checks[0].differences.empty());
}

// Set LOB_DATA_DIR to a directory holding the uncompressed level2.jsonl and the rest_*.json
// snapshots (data/coinbase-btc-usd, after gunzip -k). The start snapshot must match exactly.
// The mid and end snapshots may differ in a few levels; each difference is printed.
TEST(ValidateStreamTest, WholeRecordingAgainstRestSnapshots) {
  const char* dir = std::getenv("LOB_DATA_DIR");
  if (dir == nullptr) GTEST_SKIP() << "set LOB_DATA_DIR to the recording directory";

  std::vector<lob::RestBook> snapshots;
  for (const char* name : {"rest_start.json", "rest_mid.json", "rest_end.json"}) {
    std::ifstream in(std::string(dir) + "/" + name);
    ASSERT_TRUE(in.is_open()) << name;
    std::stringstream buffer;
    buffer << in.rdbuf();
    snapshots.push_back(lob::parse_rest_book(buffer.str(), kScale));
  }

  std::ifstream stream(std::string(dir) + "/level2.jsonl");
  ASSERT_TRUE(stream.is_open());
  lob::LevelReconstructor rebuilt(1, 10000000000, kScale);
  auto checks = lob::validate_stream(stream, rebuilt, snapshots);

  ASSERT_EQ(checks.size(), 3u);
  for (const auto& check : checks) {
    std::cout << "[rest] " << check.exchange_time << " levels " << check.levels_compared
              << " differences " << check.differences.size() << "\n";
    for (const auto& d : check.differences) {
      std::cout << "[rest]   " << (d.side == lob::Side::Buy ? "bid" : "ask") << " price " << d.price
                << " book " << (d.book ? std::to_string(*d.book) : std::string("absent"))
                << " rest " << (d.rest ? std::to_string(*d.rest) : std::string("absent")) << "\n";
    }
  }
  EXPECT_TRUE(checks[0].differences.empty()) << "start snapshot must match exactly";
  for (std::size_t i = 1; i < checks.size(); ++i) {
    EXPECT_LE(checks[i].differences.size(), 40u) << checks[i].exchange_time;
  }
}

}  // namespace
