#include "lob/rest_validation.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "lob/level2_reader.hpp"

namespace lob {

namespace {

// Exchange times have fractions of different lengths. Padding them to nanoseconds makes
// a plain string comparison correct for times on the same day.
std::string canonical_time(const std::string& time) {
  if (time.empty() || time.back() != 'Z') throw std::runtime_error("unsupported time format: " + time);
  const std::size_t dot = time.find('.');
  if (dot == std::string::npos) return time.substr(0, time.size() - 1) + ".000000000";
  std::string fraction = time.substr(dot + 1, time.size() - dot - 2);
  return time.substr(0, dot + 1) + fraction.append(9 - std::min<std::size_t>(9, fraction.size()), '0');
}

}  // namespace

RestBook parse_rest_book(std::string_view json, Level2Scale scale) {
  nlohmann::json body;
  try {
    body = nlohmann::json::parse(json);
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("invalid REST book JSON: ") + e.what());
  }

  RestBook book;
  const auto& pricebook = body.at("pricebook");
  book.exchange_time = pricebook.at("time").get<std::string>();

  for (const auto& [key, side] : {std::pair{"bids", Side::Buy}, std::pair{"asks", Side::Sell}}) {
    for (const auto& level : pricebook.at(key)) {
      book.levels.push_back(LevelChange{
          .side = side,
          .price = decimal_to_units(level.at("price").get<std::string>(), scale.price_decimals),
          .size = static_cast<Qty>(decimal_to_units(level.at("size").get<std::string>(), scale.size_decimals)),
      });
    }
  }
  return book;
}

std::vector<LevelDifference> compare_within_rest_range(const std::vector<LevelChange>& book_levels,
                                                       const RestBook& rest) {
  std::vector<LevelDifference> differences;

  for (Side side : {Side::Buy, Side::Sell}) {
    std::map<Price, Qty> from_rest;
    for (const LevelChange& level : rest.levels) {
      if (level.side == side) from_rest[level.price] = level.size;
    }
    if (from_rest.empty()) continue;

    // The snapshot speaks only for prices between its best and its last listed level.
    const Price low = from_rest.begin()->first;
    const Price high = from_rest.rbegin()->first;

    std::map<Price, Qty> from_book;
    for (const LevelChange& level : book_levels) {
      if (level.side == side && level.price >= low && level.price <= high) from_book[level.price] = level.size;
    }

    std::map<Price, std::pair<std::optional<Qty>, std::optional<Qty>>> merged;
    for (const auto& [price, size] : from_book) merged[price].first = size;
    for (const auto& [price, size] : from_rest) merged[price].second = size;

    for (const auto& [price, sizes] : merged) {
      if (sizes.first != sizes.second) {
        differences.push_back(LevelDifference{.side = side, .price = price, .book = sizes.first, .rest = sizes.second});
      }
    }
  }
  return differences;
}

std::vector<SnapshotCheck> validate_stream(std::istream& in, LevelReconstructor& rebuilt,
                                           std::vector<RestBook> snapshots) {
  std::sort(snapshots.begin(), snapshots.end(), [](const RestBook& a, const RestBook& b) {
    return canonical_time(a.exchange_time) < canonical_time(b.exchange_time);
  });

  std::vector<SnapshotCheck> checks;
  std::size_t next = 0;

  // Checks every snapshot strictly before `until`, or every remaining snapshot when
  // `until` is empty. A snapshot at time T reflects the messages up to T.
  auto check_due = [&](const std::optional<std::string>& until) {
    while (next < snapshots.size() &&
           (!until || canonical_time(snapshots[next].exchange_time) < *until)) {
      const RestBook& rest = snapshots[next];
      SnapshotCheck check;
      check.exchange_time = rest.exchange_time;
      check.levels_compared = rest.levels.size();
      check.differences = compare_within_rest_range(rebuilt.book().levels(), rest);
      checks.push_back(std::move(check));
      ++next;
    }
  };

  std::string line;
  while (std::getline(in, line)) {
    // Check the snapshots due before this message, then apply the message.
    if (auto message = parse_level2_line(line, rebuilt.scale())) {
      if (!message->event_time.empty()) check_due(canonical_time(message->event_time));
    }
    rebuilt.consume(line);
  }
  check_due(std::nullopt);
  return checks;
}

}  // namespace lob
