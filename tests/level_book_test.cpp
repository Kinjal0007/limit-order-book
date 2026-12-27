#include <gtest/gtest.h>

#include "lob/level_book.hpp"

#include <cstdint>
#include <vector>

namespace {

lob::LevelChange change(lob::Side side, lob::Price price, lob::Qty size) {
  return lob::LevelChange{.side = side, .price = price, .size = size};
}

lob::Level2Message snapshot(std::vector<lob::LevelChange> levels) {
  return lob::Level2Message{.sequence = 0, .snapshot = true, .timestamp = {}, .event_time = {}, .changes = std::move(levels)};
}

TEST(LevelBookTest, SnapshotSetsEveryLevel) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5), change(lob::Side::Buy, 48, 2),
                                change(lob::Side::Sell, 55, 4)}));
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.best_ask(), 55);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 48), 2u);
  EXPECT_EQ(book.size_at(lob::Side::Sell, 55), 4u);
}

TEST(LevelBookTest, SnapshotReplacesPreviousState) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5)}));
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 40, 1)}));
  EXPECT_EQ(book.best_bid(), 40);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 50), 0u);
}

TEST(LevelBookTest, UpdateAddsANewLevel) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5)}));
  EXPECT_TRUE(book.apply_change(change(lob::Side::Buy, 52, 3)));
  EXPECT_EQ(book.best_bid(), 52);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 52), 3u);
}

TEST(LevelBookTest, UpdateChangesAnExistingLevel) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Sell, 60, 5)}));
  EXPECT_TRUE(book.apply_change(change(lob::Side::Sell, 60, 2)));
  EXPECT_EQ(book.size_at(lob::Side::Sell, 60), 2u);
  EXPECT_EQ(book.best_ask(), 60);
}

TEST(LevelBookTest, UpdateToZeroRemovesBestLevelAndBestMoves) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5), change(lob::Side::Buy, 48, 2)}));
  EXPECT_TRUE(book.apply_change(change(lob::Side::Buy, 50, 0)));
  EXPECT_EQ(book.best_bid(), 48);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 50), 0u);
}

TEST(LevelBookTest, RemovingALevelThatIsNotThereChangesNothing) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5)}));
  EXPECT_FALSE(book.apply_change(change(lob::Side::Buy, 49, 0)));
  EXPECT_EQ(book.best_bid(), 50);
}

TEST(LevelBookTest, OutOfRangePriceIsRejected) {
  lob::LevelBook book(10, 100);
  EXPECT_FALSE(book.apply_change(change(lob::Side::Buy, 200, 1)));
  EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST(LevelBookTest, EmptyBookHasNoBest) {
  lob::LevelBook book(10, 100);
  EXPECT_EQ(book.best_bid(), std::nullopt);
  EXPECT_EQ(book.best_ask(), std::nullopt);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 50), 0u);
}

}  // namespace

namespace {

lob::Level2Message message(std::uint64_t sequence, std::vector<lob::LevelChange> changes) {
  return lob::Level2Message{.sequence = sequence, .snapshot = false, .timestamp = {}, .event_time = {}, .changes = std::move(changes)};
}

TEST(LevelBookMessageTest, MessageWithSeveralChangesAppliesInOrder) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5), change(lob::Side::Sell, 60, 5)}));

  auto result = book.apply_message(message(1, {change(lob::Side::Buy, 55, 2), change(lob::Side::Sell, 60, 0),
                                              change(lob::Side::Sell, 62, 3)}));
  EXPECT_EQ(result, lob::MessageResult::Applied);
  EXPECT_EQ(book.best_bid(), 55);
  EXPECT_EQ(book.best_ask(), 62);
  EXPECT_EQ(book.size_at(lob::Side::Sell, 60), 0u);
}

TEST(LevelBookMessageTest, MessageMayCrossBetweenItsOwnChangesIfEndsUncrossed) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5), change(lob::Side::Sell, 60, 5)}));

  // Bid 61 crosses ask 60 for a moment, then the ask is removed in the same message.
  auto result = book.apply_message(message(1, {change(lob::Side::Buy, 61, 1), change(lob::Side::Sell, 60, 0)}));
  EXPECT_EQ(result, lob::MessageResult::Applied);
  EXPECT_EQ(book.best_bid(), 61);
  EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST(LevelBookMessageTest, MessageThatLeavesBookCrossedIsRejectedAndChangesNothing) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5), change(lob::Side::Sell, 60, 5)}));

  auto result = book.apply_message(message(1, {change(lob::Side::Buy, 61, 1)}));
  EXPECT_EQ(result, lob::MessageResult::Crossed);
  EXPECT_EQ(book.best_bid(), 50);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 61), 0u);
}

TEST(LevelBookMessageTest, OutOfSequenceMessageIsRejectedAndChangesNothing) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5)}));
  ASSERT_EQ(book.apply_message(message(5, {change(lob::Side::Buy, 51, 1)})), lob::MessageResult::Applied);

  EXPECT_EQ(book.apply_message(message(5, {change(lob::Side::Buy, 52, 1)})), lob::MessageResult::OutOfSequence);
  EXPECT_EQ(book.apply_message(message(4, {change(lob::Side::Buy, 52, 1)})), lob::MessageResult::OutOfSequence);
  EXPECT_EQ(book.best_bid(), 51);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 52), 0u);
}

TEST(LevelBookMessageTest, OutOfRangeChangeRejectsWholeMessage) {
  lob::LevelBook book(10, 100);
  book.apply_snapshot(snapshot({change(lob::Side::Buy, 50, 5)}));

  auto result = book.apply_message(message(1, {change(lob::Side::Buy, 51, 1), change(lob::Side::Buy, 200, 1)}));
  EXPECT_EQ(result, lob::MessageResult::OutOfRange);
  EXPECT_EQ(book.size_at(lob::Side::Buy, 51), 0u);
}

}  // namespace
