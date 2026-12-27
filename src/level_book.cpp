#include "lob/level_book.hpp"

#include <algorithm>
#include <cassert>

namespace lob {

LevelBook::LevelBook(Price min_price, Price max_price) : min_price_(min_price), max_price_(max_price) {}

void LevelBook::apply_snapshot(const Level2Message& snapshot) {
  bids_.clear();
  asks_.clear();
  for (const LevelChange& change : snapshot.changes) {
    if (change.size == 0 || !in_range(change.price)) continue;
    if (change.side == Side::Buy) {
      bids_[change.price] = change.size;
    } else {
      asks_[change.price] = change.size;
    }
  }
  assert((check_invariants(), true));
}

bool LevelBook::apply_change(const LevelChange& change) {
  if (!in_range(change.price)) return false;

  if (change.side == Side::Buy) {
    if (change.size == 0) return bids_.erase(change.price) > 0;
    bids_[change.price] = change.size;
  } else {
    if (change.size == 0) return asks_.erase(change.price) > 0;
    asks_[change.price] = change.size;
  }

  assert((check_invariants(), true));
  return true;
}

std::optional<Price> LevelBook::best_bid() const {
  if (bids_.empty()) return std::nullopt;
  return bids_.begin()->first;
}

std::optional<Price> LevelBook::best_ask() const {
  if (asks_.empty()) return std::nullopt;
  return asks_.begin()->first;
}

Qty LevelBook::size_at(Side side, Price price) const {
  if (side == Side::Buy) {
    auto it = bids_.find(price);
    return it == bids_.end() ? 0 : it->second;
  }
  auto it = asks_.find(price);
  return it == asks_.end() ? 0 : it->second;
}

bool LevelBook::in_range(Price price) const {
  return price >= min_price_ && price <= max_price_;
}

void LevelBook::check_invariants() const {
  // Every stored level has a positive size and a price in range, so an emptied level never remains.
  assert(std::all_of(bids_.begin(), bids_.end(),
                     [this](const auto& level) { return level.second > 0 && in_range(level.first); }));
  assert(std::all_of(asks_.begin(), asks_.end(),
                     [this](const auto& level) { return level.second > 0 && in_range(level.first); }));
}

}  // namespace lob
