#include "lob/replay.hpp"

#include <string>

namespace lob {

ReplayReport replay_stream(std::istream& in, LevelReconstructor& rebuilt) {
  ReplayReport report;
  std::size_t seeds_seen = rebuilt.snapshots();
  std::string line;

  while (std::getline(in, line)) {
    ++report.lines;
    using Outcome = LevelReconstructor::Outcome;
    switch (rebuilt.consume(line)) {
      case Outcome::Applied:
        ++report.applied;
        break;
      case Outcome::NotLevel2:
        ++report.not_level2;
        break;
      case Outcome::WaitingForSnapshot:
        ++report.waiting_for_snapshot;
        break;
      case Outcome::Gap:
        ++report.gaps;
        break;
      case Outcome::OutOfSequence:
      case Outcome::OutOfRange:
      case Outcome::Crossed:
        ++report.rejected;
        break;
    }

    // Record the book at each snapshot that seeded it.
    if (rebuilt.snapshots() != seeds_seen) {
      seeds_seen = rebuilt.snapshots();
      report.seeds.push_back(SeedPoint{.sequence = rebuilt.last_snapshot_sequence().value_or(0),
                                       .best_bid = rebuilt.book().best_bid(),
                                       .best_ask = rebuilt.book().best_ask()});
    }
  }

  report.ended_seeded = rebuilt.seeded();
  report.final_best_bid = rebuilt.book().best_bid();
  report.final_best_ask = rebuilt.book().best_ask();
  return report;
}

}  // namespace lob
