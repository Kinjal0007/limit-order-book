#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "lob/order_book.hpp"
#include "reference_book.hpp"

// Runs the same random operation stream through the engine and through the
// simple reference book. After every operation it compares the status, the
// trades, the cancel result, and the full book snapshot. On a mismatch the
// stream is shrunk to a minimal failing sequence, which is printed.
//
// Set LOB_NIGHTLY=1 to also run a longer range of seeds.

namespace {

constexpr lob::Price kMinPrice = 10;
constexpr lob::Price kMaxPrice = 100;

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = kMinPrice, .max_price = kMaxPrice};
}

struct Op {
  enum class Kind { Add, Cancel, Modify };
  Kind kind;
  lob::OrderId id = 0;
  lob::Side side = lob::Side::Buy;
  lob::OrderType type = lob::OrderType::Limit;
  std::optional<lob::Price> price;  // add price, or new price for modify
  lob::Qty qty = 0;                 // add quantity, or new quantity for modify
};

std::string describe(const Op& op) {
  std::ostringstream out;
  auto side = [](lob::Side s) { return s == lob::Side::Buy ? "Buy" : "Sell"; };
  switch (op.kind) {
    case Op::Kind::Add:
      out << "add(id=" << op.id << ", " << side(op.side)
          << (op.type == lob::OrderType::Market ? ", Market" : ", Limit");
      out << ", price=" << (op.price ? std::to_string(*op.price) : std::string("none"));
      out << ", qty=" << op.qty << ")";
      break;
    case Op::Kind::Cancel:
      out << "cancel(id=" << op.id << ")";
      break;
    case Op::Kind::Modify:
      out << "modify(id=" << op.id << ", price=" << *op.price << ", qty=" << op.qty << ")";
      break;
  }
  return out.str();
}

// What one operation returned, in a form both books can produce.
struct Outcome {
  lob::Status status = lob::Status::Accepted;
  std::vector<lob::Trade> trades;
  bool removed = false;  // cancel only
};

std::vector<lobtest::SnapshotEntry> engine_snapshot(const lob::OrderBook& book) {
  std::vector<lobtest::SnapshotEntry> out;
  for (lob::Price p = kMaxPrice; p >= kMinPrice; --p) {
    const lob::PriceLevel* level = book.level_at(lob::Side::Buy, p);
    if (level == nullptr) continue;
    for (const lob::Order* o = level->head; o != nullptr; o = o->next) {
      out.push_back({lob::Side::Buy, p, o->id, o->remaining});
    }
  }
  for (lob::Price p = kMinPrice; p <= kMaxPrice; ++p) {
    const lob::PriceLevel* level = book.level_at(lob::Side::Sell, p);
    if (level == nullptr) continue;
    for (const lob::Order* o = level->head; o != nullptr; o = o->next) {
      out.push_back({lob::Side::Sell, p, o->id, o->remaining});
    }
  }
  return out;
}

Outcome apply_engine(lob::OrderBook& book, const Op& op) {
  Outcome out;
  switch (op.kind) {
    case Op::Kind::Add: {
      auto r = book.add(op.id, op.side, op.type, op.price, op.qty);
      out.status = r.status;
      out.trades = r.trades;
      break;
    }
    case Op::Kind::Cancel:
      out.removed = book.cancel(op.id);
      break;
    case Op::Kind::Modify: {
      auto r = book.modify(op.id, *op.price, op.qty);
      out.status = r.status;
      out.trades = r.trades;
      break;
    }
  }
  return out;
}

Outcome apply_reference(lobtest::ReferenceBook& book, const Op& op) {
  Outcome out;
  switch (op.kind) {
    case Op::Kind::Add: {
      auto r = book.add(op.id, op.side, op.type, op.price, op.qty);
      out.status = r.status;
      out.trades = r.trades;
      break;
    }
    case Op::Kind::Cancel:
      out.removed = book.cancel(op.id);
      break;
    case Op::Kind::Modify: {
      auto r = book.modify(op.id, *op.price, op.qty);
      out.status = r.status;
      out.trades = r.trades;
      break;
    }
  }
  return out;
}

// Replays the stream on fresh books. Returns a description of the first mismatch, if any.
std::optional<std::string> replay(const std::vector<Op>& ops) {
  lob::OrderBook engine(config());
  lobtest::ReferenceBook reference(config());

  for (std::size_t i = 0; i < ops.size(); ++i) {
    const Outcome e = apply_engine(engine, ops[i]);
    const Outcome r = apply_reference(reference, ops[i]);

    std::ostringstream problem;
    if (e.status != r.status) problem << "status differs; ";
    if (e.trades != r.trades) problem << "trade log differs; ";
    if (e.removed != r.removed) problem << "cancel result differs; ";
    if (engine_snapshot(engine) != reference.snapshot()) problem << "final book differs; ";
    if (!problem.str().empty()) {
      return "operation " + std::to_string(i) + " (" + describe(ops[i]) + "): " + problem.str();
    }
  }
  return std::nullopt;
}

// Greedily drops operations that are not needed to keep the mismatch.
std::vector<Op> minimize(std::vector<Op> ops) {
  bool changed = true;
  while (changed) {
    changed = false;
    for (std::size_t i = ops.size(); i-- > 0;) {
      std::vector<Op> candidate = ops;
      candidate.erase(candidate.begin() + static_cast<std::ptrdiff_t>(i));
      if (replay(candidate)) {
        ops = std::move(candidate);
        changed = true;
      }
    }
  }
  return ops;
}

// Operations are generated from the seed alone, so the same seed always gives the same stream.
std::vector<Op> generate(std::uint64_t seed, int count) {
  std::mt19937_64 rng(seed);
  auto pick = [&](std::int64_t lo, std::int64_t hi) {
    return std::uniform_int_distribution<std::int64_t>(lo, hi)(rng);
  };

  // A small id pool gives frequent duplicates, cancels of filled ids, and id reuse.
  constexpr std::int64_t kIdPool = 60;
  std::vector<Op> ops;
  ops.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    const int action = static_cast<int>(pick(0, 99));
    Op op;
    if (action < 50) {
      op.kind = Op::Kind::Add;
      op.id = static_cast<lob::OrderId>(pick(1, kIdPool));
      op.side = pick(0, 1) == 0 ? lob::Side::Buy : lob::Side::Sell;
      op.type = pick(0, 4) == 0 ? lob::OrderType::Market : lob::OrderType::Limit;
      op.price = (op.type == lob::OrderType::Market)
                     ? std::nullopt
                     : std::optional<lob::Price>(pick(0, 19) == 0 ? pick(5, 110) : pick(kMinPrice, kMaxPrice));
      op.qty = static_cast<lob::Qty>(pick(0, 15));  // zero is an invalid quantity on purpose
    } else if (action < 70) {
      op.kind = Op::Kind::Cancel;
      op.id = static_cast<lob::OrderId>(pick(1, kIdPool));
    } else {
      op.kind = Op::Kind::Modify;
      op.id = static_cast<lob::OrderId>(pick(1, kIdPool));
      op.price = pick(kMinPrice, kMaxPrice);
      op.qty = static_cast<lob::Qty>(pick(0, 15));
    }
    ops.push_back(op);
  }
  return ops;
}

void expect_seed_matches(std::uint64_t seed, int count) {
  std::cout << "[differential] seed=" << seed << " operations=" << count << "\n";
  const std::vector<Op> ops = generate(seed, count);
  if (!replay(ops)) return;

  const std::vector<Op> minimal = minimize(ops);
  std::ostringstream report;
  report << "Engine and reference book disagree.\n"
         << "  seed=" << seed << " (set up the same stream by generating from this seed)\n"
         << "  minimal sequence (" << minimal.size() << " operations):\n";
  for (const Op& op : minimal) report << "    " << describe(op) << "\n";
  report << "  first mismatch: " << replay(minimal).value_or("none");
  ADD_FAILURE() << report.str();
}

TEST(DifferentialTest, FixedSeedsMatchReferenceBook) {
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    expect_seed_matches(seed, 5000);
  }
}

TEST(DifferentialTest, LongSeedRangeNightly) {
  const char* nightly = std::getenv("LOB_NIGHTLY");
  if (nightly == nullptr || std::string(nightly) != "1") {
    GTEST_SKIP() << "set LOB_NIGHTLY=1 to run the longer seed range";
  }
  for (std::uint64_t seed = 100; seed < 300; ++seed) {
    expect_seed_matches(seed, 20000);
  }
}

}  // namespace
