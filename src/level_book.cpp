#include "lob/level_book.hpp"

#include <algorithm>
#include <cassert>
#include <vector>

namespace lob {

LevelBook::LevelBook(Price min_price, Price max_price) : min_price_(min_price), max_price_(max_price) {}

namespace {

// Sets one side's level to `size`, removing it when `size` is zero.
template <typename Levels>
void set_level(Levels& levels, Price price, Qty size) {
  if (size == 0) {
    levels.erase(price);
  } else {
    levels[price] = size;
  }
}

}  // namespace

MessageResult LevelBook::apply_message(const Level2Message& message) {
  if (last_sequence_ && message.sequence <= *last_sequence_) return MessageResult::OutOfSequence;

  for (const LevelChange& change : message.changes) {
    if (!in_range(change.price)) return MessageResult::OutOfRange;
  }

  if (message.snapshot) {
    // A snapshot replaces the book. Copy first, so a rejected snapshot changes nothing.
    BidMap bids;
    AskMap asks;
    for (const LevelChange& change : message.changes) {
      if (change.size == 0) continue;
      if (change.side == Side::Buy) {
        bids[change.price] = change.size;
      } else {
        asks[change.price] = change.size;
      }
    }
    if (!bids.empty() && !asks.empty() && bids.begin()->first >= asks.begin()->first) {
      return MessageResult::Crossed;
    }
    bids_ = std::move(bids);
    asks_ = std::move(asks);
  } else {
    // Apply in place and record the old size of each level, so a rejected
    // message can be undone. This costs time proportional to the changes, not the book.
    struct Undo {
      Side side;
      Price price;
      std::optional<Qty> old_size;
    };
    std::vector<Undo> undo;
    undo.reserve(message.changes.size());

    auto apply_side = [&](auto& levels, const LevelChange& change) {
      auto it = levels.find(change.price);
      undo.push_back(Undo{change.side, change.price,
                          it == levels.end() ? std::nullopt : std::optional<Qty>(it->second)});
      set_level(levels, change.price, change.size);
    };

    for (const LevelChange& change : message.changes) {
      if (change.side == Side::Buy) {
        apply_side(bids_, change);
      } else {
        apply_side(asks_, change);
      }
    }

    if (!bids_.empty() && !asks_.empty() && bids_.begin()->first >= asks_.begin()->first) {
      for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
        if (it->side == Side::Buy) {
          set_level(bids_, it->price, it->old_size.value_or(0));
        } else {
          set_level(asks_, it->price, it->old_size.value_or(0));
        }
      }
      return MessageResult::Crossed;
    }
  }

  last_sequence_ = message.sequence;
  assert((check_invariants(), true));
  return MessageResult::Applied;
}

void LevelBook::clear() {
  bids_.clear();
  asks_.clear();
  last_sequence_.reset();
}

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

std::vector<LevelChange> LevelBook::levels() const {
  std::vector<LevelChange> out;
  out.reserve(bids_.size() + asks_.size());
  for (const auto& [price, size] : bids_) out.push_back(LevelChange{.side = Side::Buy, .price = price, .size = size});
  for (const auto& [price, size] : asks_) out.push_back(LevelChange{.side = Side::Sell, .price = price, .size = size});
  return out;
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
