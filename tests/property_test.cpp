#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <random>
#include <vector>

#include "lob/order_book.hpp"

// Randomized operations checked against share conservation and the book's own
// invariants (which run after every call in Debug builds).
//
// Reproduce a failure: the seed is printed for each run. Set LOB_SEED to the
// printed value to replay the same operation stream.

namespace {

constexpr lob::Price kMinPrice = 10;
constexpr lob::Price kMaxPrice = 100;

lob::BookConfig config() {
  return lob::BookConfig{.tick_size = 1, .min_price = kMinPrice, .max_price = kMaxPrice};
}

std::uint64_t base_seed() {
  const char* env = std::getenv("LOB_SEED");
  return env != nullptr ? std::strtoull(env, nullptr, 10) : 20261226ULL;
}

// Total resting quantity on both sides, read through the public interface.
lob::Qty resting_total(const lob::OrderBook& book) {
  lob::Qty total = 0;
  for (lob::Price p = kMinPrice; p <= kMaxPrice; ++p) {
    total += book.qty_at(lob::Side::Buy, p);
    total += book.qty_at(lob::Side::Sell, p);
  }
  return total;
}

lob::Qty traded_qty(const lob::AddResult& result) {
  lob::Qty total = 0;
  for (const auto& t : result.trades) total += t.quantity;
  return total;
}

// Runs `operations` random operations from one seed. Returns early on the first failure.
void run_seed(std::uint64_t seed, int operations) {
  std::cout << "[property] seed=" << seed << " operations=" << operations << "\n";
  SCOPED_TRACE(::testing::Message() << "seed=" << seed);

  std::mt19937_64 rng(seed);
  auto pick = [&](std::int64_t lo, std::int64_t hi) {
    return std::uniform_int_distribution<std::int64_t>(lo, hi)(rng);
  };

  lob::OrderBook book(config());
  std::vector<lob::OrderId> ids;
  lob::OrderId next_id = 1;

  for (int i = 0; i < operations; ++i) {
    SCOPED_TRACE(::testing::Message() << "operation=" << i);
    if (::testing::Test::HasFailure()) return;

    const lob::Qty before = resting_total(book);
    std::int64_t expected_delta = 0;
    const int action = static_cast<int>(pick(0, 99));

    if (action < 55) {
      // Add. Occasionally reuse an id, which should be a duplicate while resting.
      const bool reuse = !ids.empty() && pick(0, 9) == 0;
      const lob::OrderId id = reuse ? ids[static_cast<std::size_t>(pick(0, static_cast<std::int64_t>(ids.size()) - 1))]
                                    : next_id++;
      const bool existed = book.find(id) != nullptr;
      const auto side = pick(0, 1) == 0 ? lob::Side::Buy : lob::Side::Sell;
      const bool market = pick(0, 4) == 0;
      const std::optional<lob::Price> price =
          market ? std::nullopt : std::optional<lob::Price>(pick(kMinPrice, kMaxPrice));
      const lob::Qty qty = static_cast<lob::Qty>(pick(1, 20));

      auto result = book.add(id, side, market ? lob::OrderType::Market : lob::OrderType::Limit, price, qty);
      const auto traded = static_cast<std::int64_t>(traded_qty(result));

      if (existed) {
        EXPECT_EQ(result.status, lob::Status::DuplicateId);
        EXPECT_TRUE(result.trades.empty());
        expected_delta = 0;
      } else {
        EXPECT_EQ(result.status, lob::Status::Accepted);
        // A limit order rests its unfilled part; a market order drops it.
        // Each trade removes its quantity from both the aggressor and the resting order.
        expected_delta = market ? -traded
                                : static_cast<std::int64_t>(qty) - 2 * traded;
        ids.push_back(id);
      }
    } else if (action < 75) {
      // Cancel, usually a known id and sometimes an unknown one.
      const lob::OrderId id = (ids.empty() || pick(0, 9) == 0)
                                  ? next_id++
                                  : ids[static_cast<std::size_t>(pick(0, static_cast<std::int64_t>(ids.size()) - 1))];
      const lob::Order* order = book.find(id);
      const auto removed_qty = order != nullptr ? static_cast<std::int64_t>(order->remaining) : 0;

      const bool removed = book.cancel(id);
      EXPECT_EQ(removed, order != nullptr);
      expected_delta = removed ? -removed_qty : 0;
    } else {
      // Modify, with occasional zero quantity and unknown ids.
      const lob::OrderId id = (ids.empty() || pick(0, 9) == 0)
                                  ? next_id++
                                  : ids[static_cast<std::size_t>(pick(0, static_cast<std::int64_t>(ids.size()) - 1))];
      const lob::Order* order = book.find(id);
      const auto old_qty = order != nullptr ? static_cast<std::int64_t>(order->remaining) : 0;
      const lob::Price new_price = pick(kMinPrice, kMaxPrice);
      const lob::Qty new_qty = static_cast<lob::Qty>(pick(0, 20));

      auto result = book.modify(id, new_price, new_qty);
      const auto traded = static_cast<std::int64_t>(traded_qty(result));

      if (order == nullptr) {
        EXPECT_EQ(result.status, lob::Status::NotFound);
        expected_delta = 0;
      } else if (new_qty == 0) {
        EXPECT_EQ(result.status, lob::Status::InvalidQuantity);
        expected_delta = 0;
      } else {
        EXPECT_EQ(result.status, lob::Status::Accepted);
        // Old quantity leaves the book, new quantity enters, and trades remove twice their size.
        expected_delta = static_cast<std::int64_t>(new_qty) - old_qty - 2 * traded;
      }
    }

    // Share conservation: the book's resting quantity moved by exactly what the operation implies.
    const lob::Qty after = resting_total(book);
    EXPECT_EQ(static_cast<std::int64_t>(after) - static_cast<std::int64_t>(before), expected_delta);
    if (book.best_bid() && book.best_ask()) {
      EXPECT_LT(*book.best_bid(), *book.best_ask());
    }
  }
}

TEST(PropertyTest, RandomOperationsPreserveInvariantsAndShareConservation) {
  const std::uint64_t first = base_seed();
  for (std::uint64_t seed = first; seed < first + 5; ++seed) {
    run_seed(seed, 20000);
  }
}

}  // namespace
