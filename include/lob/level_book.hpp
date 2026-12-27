#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "lob/level2.hpp"
#include "lob/types.hpp"

namespace lob {

// A price-level book, built from venue level2 data. Each price holds one total
// size per side; the venue does not send order ids at this level, so individual
// orders are not tracked here. Prices are in ticks and sizes in size units.
// Result of applying one message. A rejected message leaves the book unchanged.
enum class MessageResult {
  Applied,
  OutOfSequence,  // not newer than the last message applied
  OutOfRange,     // a price outside the configured range
  Crossed,        // the book would be crossed or locked after the message
};

class LevelBook {
 public:
  LevelBook(Price min_price, Price max_price);

  // Empties the book and forgets its sequence, so a fresh snapshot can seed it.
  void clear();

  // Applies every change in one message, in order, as a unit. The result is
  // checked for a crossed book only at the end, so a message may briefly cross
  // between its own changes. Messages must arrive in increasing sequence order.
  MessageResult apply_message(const Level2Message& message);

  // Clears the book, then sets every level in the snapshot.
  void apply_snapshot(const Level2Message& snapshot);

  // Sets the total size at one price on one side. A size of zero removes the level.
  // Returns false, and changes nothing, for a price outside the configured range.
  bool apply_change(const LevelChange& change);

  std::optional<Price> best_bid() const;
  std::optional<Price> best_ask() const;
  Qty size_at(Side side, Price price) const;

  // Every level on both sides, bids best first, then asks best first.
  std::vector<LevelChange> levels() const;

 private:
  using BidMap = std::map<Price, Qty, std::greater<Price>>;
  using AskMap = std::map<Price, Qty>;

  bool in_range(Price price) const;
  void check_invariants() const;  // called in debug builds only

  Price min_price_;
  Price max_price_;
  BidMap bids_;
  AskMap asks_;
  std::optional<std::uint64_t> last_sequence_;
};

}  // namespace lob
