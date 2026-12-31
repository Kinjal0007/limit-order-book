#pragma once

#include <cstddef>
#include <iterator>
#include <vector>


#include "lob/types.hpp"

namespace lob {

// The trades produced by one operation. The first kInlineTrades are stored inline, so
// a typical match makes no heap allocation. Longer lists spill to a vector.
class TradeList {
 public:
  static constexpr std::size_t kInlineTrades = 4;

  class const_iterator {
   public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = Trade;
    using difference_type = std::ptrdiff_t;
    using pointer = const Trade*;
    using reference = const Trade&;

    const_iterator() = default;
    const_iterator(const TradeList* list, std::size_t index) : list_(list), index_(index) {}

    reference operator*() const { return (*list_)[index_]; }
    pointer operator->() const { return &(*list_)[index_]; }
    const_iterator& operator++() { ++index_; return *this; }
    const_iterator operator++(int) { auto copy = *this; ++index_; return copy; }
    bool operator==(const const_iterator& other) const { return index_ == other.index_ && list_ == other.list_; }
    bool operator!=(const const_iterator& other) const { return !(*this == other); }

   private:
    const TradeList* list_ = nullptr;
    std::size_t index_ = 0;
  };

  void push_back(const Trade& trade) {
    if (size_ < kInlineTrades) {
      inline_[size_] = trade;
    } else {
      overflow_.push_back(trade);
    }
    ++size_;
  }

  std::size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }

  const Trade& operator[](std::size_t i) const {
    return i < kInlineTrades ? inline_[i] : overflow_[i - kInlineTrades];
  }
  const Trade& back() const { return (*this)[size_ - 1]; }

  const_iterator begin() const { return const_iterator(this, 0); }
  const_iterator end() const { return const_iterator(this, size_); }

  bool operator==(const TradeList& other) const {
    if (size_ != other.size_) return false;
    for (std::size_t i = 0; i < size_; ++i) {
      if (!((*this)[i] == other[i])) return false;
    }
    return true;
  }

  bool operator==(const std::vector<Trade>& other) const {
    if (size_ != other.size()) return false;
    for (std::size_t i = 0; i < size_; ++i) {
      if (!((*this)[i] == other[i])) return false;
    }
    return true;
  }

 private:
  Trade inline_[kInlineTrades]{};
  std::vector<Trade> overflow_;  // holds trades beyond kInlineTrades
  std::size_t size_ = 0;
};

}  // namespace lob
