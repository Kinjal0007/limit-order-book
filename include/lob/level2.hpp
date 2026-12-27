#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "lob/types.hpp"

namespace lob {

// One price level's new total size. A size of zero removes the level.
struct LevelChange {
  Side side = Side::Buy;
  Price price = 0;  // in ticks
  Qty size = 0;     // in size units

  bool operator==(const LevelChange&) const = default;
};

// One decoded venue message: a full snapshot, or a batch of level changes, at a sequence number.
struct Level2Message {
  std::uint64_t sequence = 0;
  bool snapshot = false;
  std::string timestamp;   // envelope time, as the venue sent it
  std::string event_time;  // exchange time of the first change, used to align with REST snapshots
  std::vector<LevelChange> changes;

  bool operator==(const Level2Message&) const = default;
};

// The decimal precision the venue uses. A price is an integer number of 10^-price_decimals
// units, which is the tick. A size is an integer number of 10^-size_decimals units.
struct Level2Scale {
  int price_decimals = 2;
  int size_decimals = 8;
};

}  // namespace lob
