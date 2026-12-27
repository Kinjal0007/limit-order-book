// lob_replay: replays a recorded Coinbase Advanced Trade level2 session through the
// reconstructor and reports what happened. Optionally checks the rebuilt book against
// REST book snapshots at their exchange times.
//
// Usage:
//   lob_replay <level2.jsonl> [--rest <rest_snapshot.json>]...
//              [--price-decimals N] [--size-decimals N] [--max-price-units N]
//
// The recording must be uncompressed (gunzip -k data/.../level2.jsonl.gz).
// Exit status: 0 when every message was applied or waited for a snapshot with no
// gaps or rejections; 1 when the replay had gaps or rejected messages; 2 on bad usage
// or unreadable input.

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "lob/level2.hpp"
#include "lob/replay.hpp"
#include "lob/rest_validation.hpp"

namespace {

void usage(std::ostream& out) {
  out << "usage: lob_replay <level2.jsonl> [--rest <rest_snapshot.json>]...\n"
      << "                  [--price-decimals N] [--size-decimals N] [--max-price-units N]\n";
}

std::string read_file(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open " + path);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::string side_name(lob::Side side) { return side == lob::Side::Buy ? "bid" : "ask"; }

std::string optional_price(const std::optional<lob::Price>& price) {
  return price ? std::to_string(*price) : std::string("none");
}

}  // namespace

int main(int argc, char** argv) {
  std::string recording;
  std::vector<std::string> rest_files;
  lob::Level2Scale scale{.price_decimals = 2, .size_decimals = 8};
  lob::Price max_price = 10000000000;  // 100,000,000.00 in cents

  try {
    for (int i = 1; i < argc; ++i) {
      const std::string arg = argv[i];
      auto next = [&]() -> std::string {
        if (i + 1 >= argc) throw std::runtime_error(arg + " needs a value");
        return argv[++i];
      };
      if (arg == "--rest") {
        rest_files.push_back(next());
      } else if (arg == "--price-decimals") {
        scale.price_decimals = std::stoi(next());
      } else if (arg == "--size-decimals") {
        scale.size_decimals = std::stoi(next());
      } else if (arg == "--max-price-units") {
        max_price = std::stoll(next());
      } else if (arg == "--help" || arg == "-h") {
        usage(std::cout);
        return 0;
      } else if (!arg.empty() && arg[0] == '-') {
        throw std::runtime_error("unknown option " + arg);
      } else if (recording.empty()) {
        recording = arg;
      } else {
        throw std::runtime_error("unexpected argument " + arg);
      }
    }
    if (recording.empty()) {
      usage(std::cerr);
      return 2;
    }

    std::ifstream in(recording);
    if (!in) {
      std::cerr << "lob_replay: cannot open " << recording << "\n";
      return 2;
    }

    lob::LevelReconstructor rebuilt(1, max_price, scale);
    const lob::ReplayReport report = lob::replay_stream(in, rebuilt);

    std::cout << "recording: " << recording << "\n"
              << "lines: " << report.lines << "\n"
              << "applied: " << report.applied << "\n"
              << "not level2 (heartbeats, subscriptions): " << report.not_level2 << "\n"
              << "waiting for snapshot: " << report.waiting_for_snapshot << "\n"
              << "gaps: " << report.gaps << "\n"
              << "rejected: " << report.rejected << "\n"
              << "seeded at end: " << (report.ended_seeded ? "yes" : "no") << "\n"
              << "final best bid: " << optional_price(report.final_best_bid) << "\n"
              << "final best ask: " << optional_price(report.final_best_ask) << "\n";

    for (const lob::SeedPoint& seed : report.seeds) {
      std::cout << "seed at sequence " << seed.sequence << ": best bid " << optional_price(seed.best_bid)
                << ", best ask " << optional_price(seed.best_ask) << "\n";
    }

    if (!rest_files.empty()) {
      std::vector<lob::RestBook> snapshots;
      for (const std::string& path : rest_files) {
        snapshots.push_back(lob::parse_rest_book(read_file(path), scale));
      }
      std::ifstream again(recording);
      lob::LevelReconstructor checked(1, max_price, scale);
      const auto checks = lob::validate_stream(again, checked, snapshots);
      for (const lob::SnapshotCheck& check : checks) {
        std::cout << "rest " << check.exchange_time << ": " << check.differences.size()
                  << " differences in " << check.levels_compared << " levels per side\n";
        for (const lob::LevelDifference& d : check.differences) {
          std::cout << "  " << side_name(d.side) << " price " << d.price << " book "
                    << (d.book ? std::to_string(*d.book) : std::string("absent")) << " rest "
                    << (d.rest ? std::to_string(*d.rest) : std::string("absent")) << "\n";
        }
      }
    }

    return (report.gaps == 0 && report.rejected == 0) ? 0 : 1;
  } catch (const std::exception& e) {
    std::cerr << "lob_replay: " << e.what() << "\n";
    return 2;
  }
}
