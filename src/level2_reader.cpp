#include "lob/level2_reader.hpp"

#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

namespace lob {

std::optional<std::uint64_t> stream_sequence(std::string_view line) {
  try {
    nlohmann::json parsed = nlohmann::json::parse(line);
    if (parsed.contains("received_at") && parsed.contains("message")) {
      parsed = parsed.at("message");
    }
    if (!parsed.contains("sequence_num")) return std::nullopt;
    return parsed.at("sequence_num").get<std::uint64_t>();
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("malformed stream line: ") + e.what());
  }
}

std::int64_t decimal_to_units(std::string_view text, int decimals) {
  if (text.empty()) throw std::runtime_error("empty decimal");

  const std::size_t dot = text.find('.');
  const std::string_view whole = text.substr(0, dot);
  const std::string_view fraction = (dot == std::string_view::npos) ? std::string_view{} : text.substr(dot + 1);

  if (whole.empty() && fraction.empty()) throw std::runtime_error("not a decimal: " + std::string(text));
  if (fraction.size() > static_cast<std::size_t>(decimals)) {
    throw std::runtime_error("more decimal places than the venue scale: " + std::string(text));
  }
  for (char c : whole) {
    if (c < '0' || c > '9') throw std::runtime_error("not a decimal: " + std::string(text));
  }
  for (char c : fraction) {
    if (c < '0' || c > '9') throw std::runtime_error("not a decimal: " + std::string(text));
  }

  // Pad the fraction to the full scale, then read the digits as one integer.
  std::string digits(whole.empty() ? "0" : std::string(whole));
  digits += std::string(fraction);
  digits.append(static_cast<std::size_t>(decimals) - fraction.size(), '0');

  try {
    return std::stoll(digits);
  } catch (const std::out_of_range&) {
    throw std::runtime_error("value out of range: " + std::string(text));
  }
}

namespace {

std::optional<Level2Message> decode(const nlohmann::json& message, Level2Scale scale) {
  const std::string channel = message.value("channel", "");
  if (channel != "l2_data") {
    if (channel == "error") throw std::runtime_error("venue error message in recording");
    return std::nullopt;  // subscriptions, heartbeats, and other channels are not level2 data
  }

  Level2Message out;
  out.sequence = message.at("sequence_num").get<std::uint64_t>();
  out.timestamp = message.value("timestamp", "");

  for (const auto& event : message.at("events")) {
    const std::string type = event.at("type").get<std::string>();
    if (type == "snapshot") {
      out.snapshot = true;
    } else if (type != "update") {
      throw std::runtime_error("unknown level2 event type: " + type);
    }

    for (const auto& update : event.at("updates")) {
      const std::string side_text = update.at("side").get<std::string>();
      Side side;
      if (side_text == "bid") {
        side = Side::Buy;
      } else if (side_text == "offer") {
        side = Side::Sell;
      } else {
        throw std::runtime_error("unknown side: " + side_text);
      }

      if (out.event_time.empty() && update.contains("event_time")) {
        out.event_time = update.at("event_time").get<std::string>();
      }
      const std::int64_t price = decimal_to_units(update.at("price_level").get<std::string>(), scale.price_decimals);
      const std::int64_t size = decimal_to_units(update.at("new_quantity").get<std::string>(), scale.size_decimals);
      out.changes.push_back(LevelChange{.side = side, .price = price, .size = static_cast<Qty>(size)});
    }
  }
  return out;
}

}  // namespace

std::optional<Level2Message> parse_level2_line(std::string_view line, Level2Scale scale) {
  // Every failure surfaces as std::runtime_error, so callers handle one error type.
  try {
    nlohmann::json parsed = nlohmann::json::parse(line);
    // A recorded line wraps the venue message with the local receive time.
    if (parsed.contains("received_at") && parsed.contains("message")) {
      parsed = parsed.at("message");
    }
    return decode(parsed, scale);
  } catch (const std::runtime_error&) {
    throw;
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("malformed level2 line: ") + e.what());
  }
}

}  // namespace lob
