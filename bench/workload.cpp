#include "workload.hpp"

SyntheticWorkload::SyntheticWorkload(WorkloadConfig config) : config_(config), rng_(config.seed) {}

std::int64_t SyntheticWorkload::pick(std::int64_t lo, std::int64_t hi) {
  return std::uniform_int_distribution<std::int64_t>(lo, hi)(rng_);
}

OperationResult SyntheticWorkload::apply(lob::OrderBook& book, lob::OrderId id) {
  const int roll = static_cast<int>(pick(0, 99));
  const int add_end = config_.add_percent;
  const int cancel_end = add_end + config_.cancel_percent;

  // With nothing live to cancel, a cancel roll becomes an add.
  if (roll < add_end || (live_.empty() && roll < cancel_end)) {
    const bool buy = pick(0, 1) == 0;
    const bool crosses = pick(0, 99) < config_.cross_percent;
    lob::Price price;
    if (crosses) {
      // Priced past the mid on the opposite side, so the order matches resting liquidity.
      price = buy ? config_.mid + pick(1, 25) : config_.mid - pick(0, 24);
    } else {
      price = buy ? config_.mid - pick(0, 40) : config_.mid + pick(1, 41);
    }
    if (price < config_.min_price) price = config_.min_price;
    if (price > config_.max_price) price = config_.max_price;

    auto result = book.add(id, buy ? lob::Side::Buy : lob::Side::Sell, lob::OrderType::Limit, price,
                           static_cast<lob::Qty>(pick(1, static_cast<std::int64_t>(config_.max_qty))));
    if (book.find(id) != nullptr) live_.push_back(id);
    const std::size_t trades = result.trades.size();
    return {trades > 0 ? OperationKind::Match : OperationKind::Add, trades};
  }

  if (roll < cancel_end) {
    // Cancel a live order. Orders that have since filled are dropped from the list first.
    while (!live_.empty()) {
      const std::size_t i = static_cast<std::size_t>(pick(0, static_cast<std::int64_t>(live_.size()) - 1));
      const lob::OrderId target = live_[i];
      live_[i] = live_.back();
      live_.pop_back();
      if (book.cancel(target)) break;
    }
    return {OperationKind::Cancel, 0};
  }

  auto result = book.add(id, pick(0, 1) == 0 ? lob::Side::Buy : lob::Side::Sell, lob::OrderType::Market,
                         std::nullopt, static_cast<lob::Qty>(pick(1, 10)));
  const std::size_t trades = result.trades.size();
  return {trades > 0 ? OperationKind::Match : OperationKind::Add, trades};
}
