#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "lob/sequence_tracker.hpp"

#include "lob/level2.hpp"
#include "lob/level_book.hpp"

namespace lob {

// Rebuilds a price-level book from a recorded level2 stream. The stream's first
// snapshot seeds the book. Updates before a snapshot are discarded, because they
// cannot be applied to an unknown book.
class LevelReconstructor {
 public:
  enum class Outcome {
    WaitingForSnapshot,  // an update arrived before any snapshot; discarded
    Applied,
    NotLevel2,           // a heartbeat or subscription message; nothing to apply
    OutOfSequence,
    OutOfRange,
    Crossed,
    Gap,                 // a sequence number was skipped or repeated; the book is cleared
  };

  LevelReconstructor(Price min_price, Price max_price, Level2Scale scale);

  Outcome consume(std::string_view line);

  bool seeded() const { return seeded_; }
  const LevelBook& book() const { return book_; }
  std::size_t gaps() const { return gaps_; }
  Level2Scale scale() const { return scale_; }
  std::size_t snapshots() const { return snapshots_; }
  std::optional<std::uint64_t> last_snapshot_sequence() const { return last_snapshot_sequence_; }

 private:
  LevelBook book_;
  Level2Scale scale_;
  SequenceTracker tracker_;
  bool seeded_ = false;
  std::size_t gaps_ = 0;
  std::size_t snapshots_ = 0;
  std::optional<std::uint64_t> last_snapshot_sequence_;
};

}  // namespace lob
