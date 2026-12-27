#pragma once

#include <string_view>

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
  };

  LevelReconstructor(Price min_price, Price max_price, Level2Scale scale);

  Outcome consume(std::string_view line);

  bool seeded() const { return seeded_; }
  const LevelBook& book() const { return book_; }

 private:
  LevelBook book_;
  Level2Scale scale_;
  bool seeded_ = false;
};

}  // namespace lob
