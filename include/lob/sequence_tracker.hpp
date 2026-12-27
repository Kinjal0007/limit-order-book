#pragma once

#include <cstdint>
#include <optional>

namespace lob {

// Checks that a venue's sequence numbers arrive contiguously. The venue numbers
// every message on a connection, including heartbeats and subscription
// confirmations, so the check must see the whole stream, not only level2.
class SequenceTracker {
 public:
  // Returns true if `sequence` is the first one seen or the next after the last.
  // Returns false for a gap or a repeat. The last sequence is updated either way,
  // so one bad message does not make every later message look wrong.
  bool accept(std::uint64_t sequence) {
    const bool contiguous = !last_ || sequence == *last_ + 1;
    last_ = sequence;
    return contiguous;
  }

  // Starts a new sequence at `sequence`, without a gap check. Used for a snapshot,
  // which begins a new connection's stream.
  void restart(std::uint64_t sequence) { last_ = sequence; }

  std::optional<std::uint64_t> last() const { return last_; }

 private:
  std::optional<std::uint64_t> last_;
};

}  // namespace lob
