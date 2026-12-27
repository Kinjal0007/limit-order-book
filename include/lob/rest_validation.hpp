#pragma once

#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "lob/level2.hpp"
#include "lob/level_book.hpp"
#include "lob/level_reconstructor.hpp"

namespace lob {

// A REST book snapshot. The REST book carries no sequence number, so it is aligned
// to the stream by its exchange time. It lists a limited number of levels per side.
struct RestBook {
  std::string exchange_time;
  std::vector<LevelChange> levels;  // both sides
};

// A price where the rebuilt book and the REST snapshot disagree. An absent size means
// the level is not present on that side.
struct LevelDifference {
  Side side = Side::Buy;
  Price price = 0;
  std::optional<Qty> book;
  std::optional<Qty> rest;

  bool operator==(const LevelDifference&) const = default;
};

// The result of comparing the book with one REST snapshot.
struct SnapshotCheck {
  std::string exchange_time;
  std::size_t levels_compared = 0;
  std::vector<LevelDifference> differences;
};

// Parses a REST `product_book` response.
RestBook parse_rest_book(std::string_view json, Level2Scale scale);

// Compares the book with a REST snapshot only where the snapshot can speak for the book.
// The snapshot lists levels from its best price out to its last listed level, so a
// level the book has outside that range is not a difference.
std::vector<LevelDifference> compare_within_rest_range(const std::vector<LevelChange>& book_levels,
                                                       const RestBook& rest);

// Replays a recorded stream through the reconstructor and checks the book against each
// REST snapshot at its exchange time. Snapshots may be given in any order.
std::vector<SnapshotCheck> validate_stream(std::istream& in, LevelReconstructor& rebuilt,
                                           std::vector<RestBook> snapshots);

}  // namespace lob
