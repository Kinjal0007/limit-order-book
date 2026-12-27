#include "lob/level_reconstructor.hpp"

#include "lob/level2_reader.hpp"

namespace lob {

LevelReconstructor::LevelReconstructor(Price min_price, Price max_price, Level2Scale scale)
    : book_(min_price, max_price), scale_(scale) {}

LevelReconstructor::Outcome LevelReconstructor::consume(std::string_view line) {
  auto message = parse_level2_line(line, scale_);
  if (!message) return Outcome::NotLevel2;

  if (!seeded_ && !message->snapshot) return Outcome::WaitingForSnapshot;

  switch (book_.apply_message(*message)) {
    case MessageResult::Applied:
      seeded_ = seeded_ || message->snapshot;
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
