#include <gtest/gtest.h>

#include "latency_histogram.hpp"

namespace {

TEST(LatencyHistogramTest, PercentilesOfUniformValuesAreWithinResolution) {
  LatencyHistogram h;
  for (std::uint64_t v = 1; v <= 100000; ++v) h.record(v);
  EXPECT_EQ(h.count(), 100000u);
  EXPECT_NEAR(static_cast<double>(h.value_at(0.5)), 50000.0, 50000.0 * 0.01);
  EXPECT_NEAR(static_cast<double>(h.value_at(0.99)), 99000.0, 99000.0 * 0.01);
  EXPECT_NEAR(static_cast<double>(h.value_at(0.999)), 99900.0, 99900.0 * 0.01);
  EXPECT_EQ(h.max(), 100000u);
}

TEST(LatencyHistogramTest, SmallValuesAreExact) {
  LatencyHistogram h;
  for (std::uint64_t v = 0; v < 100; ++v) h.record(v);
  EXPECT_EQ(h.value_at(0.5), 49u);
  EXPECT_EQ(h.value_at(1.0), 99u);
}

TEST(LatencyHistogramTest, TailOutlierIsVisibleAtHighPercentiles) {
  LatencyHistogram h;
  for (int i = 0; i < 9990; ++i) h.record(1000);
  for (int i = 0; i < 10; ++i) h.record(1000000);
  EXPECT_NEAR(static_cast<double>(h.value_at(0.5)), 1000.0, 10.0);
  EXPECT_GT(h.value_at(0.9999), 900000u);
}

TEST(LatencyHistogramTest, EmptyHistogramReturnsZero) {
  LatencyHistogram h;
  EXPECT_EQ(h.value_at(0.99), 0u);
  EXPECT_EQ(h.count(), 0u);
}

}  // namespace
