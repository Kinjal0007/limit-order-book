#include "lob/level_reconstructor.hpp"

#include "lob/level2_reader.hpp"

namespace lob {

LevelReconstructor::LevelReconstructor(Price min_price, Price max_price, Level2Scale scale)
    : book_(min_price, max_price), scale_(scale) {}

LevelReconstructor::Outcome LevelReconstructor::consume(std::string_view line) {
  const auto sequence = stream_sequence(line);
  auto message = parse_level2_line(line, scale_);

  if (message && message->snapshot) {
    // A snapshot begins a new sequence, so it is never a gap.
    if (sequence) tracker_.restart(*sequence);
  } else if (sequence && !tracker_.accept(*sequence)) {
    // A skipped or repeated number means updates were lost. The book can no longer be
    // trusted, so clear it and wait for the next snapshot to reseed it.
    ++gaps_;
    book_.clear();
    seeded_ = false;
    return Outcome::Gap;
  }

  if (!message) return Outcome::NotLevel2;
  if (!seeded_ && !message->snapshot) return Outcome::WaitingForSnapshot;

  switch (book_.apply_message(*message)) {
    case MessageResult::Applied:
      seeded_ = seeded_ || message->snapshot;
      if (message->snapshot) {
        ++snapshots_;
        last_snapshot_sequence_ = message->sequence;
      }
      return Outcome::Applied;
    case MessageResult::OutOfSequence:
      return Outcome::OutOfSequence;
    case MessageResult::OutOfRange:
      return Outcome::OutOfRange;
    case MessageResult::Crossed:
      return Outcome::Crossed;
  }
  return Outcome::Crossed;  // unreachable; keeps the compiler satisfied
}

}  // namespace lob
