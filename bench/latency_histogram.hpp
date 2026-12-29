#pragma once

#include <array>
#include <cstdint>

// A log-linear histogram of nanosecond latencies, in the style of HdrHistogram.
// Each power-of-two range is split into 128 sub-buckets, so a reported percentile is
// within about 0.8% of the true value. Recording is O(1) and allocation-free.
class LatencyHistogram {
 public:
  static constexpr int kSubBits = 7;
  static constexpr std::uint64_t kSubCount = 1ULL << kSubBits;
  static constexpr std::size_t kBuckets = 8192;

  void record(std::uint64_t nanos) {
    ++counts_[index_of(nanos)];
    ++total_;
    if (nanos > max_) max_ = nanos;
  }

  std::uint64_t count() const { return total_; }
  std::uint64_t max() const { return max_; }

  // The value at quantile q, where q is in (0, 1]. Returns 0 for an empty histogram.
  std::uint64_t value_at(double q) const {
    if (total_ == 0) return 0;
    const auto target = static_cast<std::uint64_t>(q * static_cast<double>(total_) + 0.999999);
    std::uint64_t seen = 0;
    for (std::size_t i = 0; i < kBuckets; ++i) {
      seen += counts_[i];
      if (seen >= (target == 0 ? 1 : target)) return value_of(i);
    }
    return max_;
  }

 private:
  static std::size_t index_of(std::uint64_t value) {
    if (value < kSubCount) return static_cast<std::size_t>(value);
    const int msb = 63 - __builtin_clzll(value);
    const int shift = msb - kSubBits;
    return static_cast<std::size_t>((static_cast<std::uint64_t>(shift + 1) << kSubBits) +
                                    ((value >> shift) & (kSubCount - 1)));
  }

  static std::uint64_t value_of(std::size_t index) {
    if (index < kSubCount) return index;
    const int shift = static_cast<int>(index >> kSubBits) - 1;
    return (kSubCount + (index & (kSubCount - 1))) << shift;
  }

  std::array<std::uint64_t, kBuckets> counts_{};
  std::uint64_t total_ = 0;
  std::uint64_t max_ = 0;
};
