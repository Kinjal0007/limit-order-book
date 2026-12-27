#pragma once

#include <cstdint>
#include <istream>
#include <optional>
#include <vector>

#include "lob/level_reconstructor.hpp"
#include "lob/types.hpp"

namespace lob {

// The book's best prices at the moment a snapshot seeded it.
struct SeedPoint {
  std::uint64_t sequence = 0;
  std::optional<Price> best_bid;
  std::optional<Price> best_ask;

  bool operator==(const SeedPoint&) const = default;
};

// What a replay did, line by line. The counts add up to the lines read.
struct ReplayReport {
  std::size_t lines = 0;
  std::size_t applied = 0;
  std::size_t not_level2 = 0;           // heartbeats and subscription confirmations
  std::size_t waiting_for_snapshot = 0; // updates discarded before a snapshot
  std::size_t gaps = 0;                 // sequence gaps, each followed by a reseed
  std::size_t rejected = 0;             // out-of-sequence, out-of-range, or crossed
  std::vector<SeedPoint> seeds;         // the book's state at each snapshot
  bool ended_seeded = false;
  std::optional<Price> final_best_bid;
  std::optional<Price> final_best_ask;
};

// Streams a recorded session through the reconstructor, one line at a time, and
// reports what happened. The reconstructor checks its own invariants in Debug builds.
ReplayReport replay_stream(std::istream& in, LevelReconstructor& rebuilt);

}  // namespace lob
