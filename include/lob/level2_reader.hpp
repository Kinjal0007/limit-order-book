#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "lob/level2.hpp"

namespace lob {

// Decodes one line of a recorded Advanced Trade level2 stream. Returns nullopt for
// messages on other channels (subscriptions, heartbeats). Throws std::runtime_error
// for malformed level2 data, so a bad line is never applied silently.
std::optional<Level2Message> parse_level2_line(std::string_view line, Level2Scale scale);

// Returns the sequence number of any sequenced message in a recorded line, including
// heartbeats and subscription confirmations, which parse_level2_line skips. Returns
// nullopt when the line has no sequence number.
std::optional<std::uint64_t> stream_sequence(std::string_view line);

// Converts a non-negative decimal string such as "43492.25" to integer units with
// `decimals` places, exactly, without floating point. Throws std::runtime_error if
// the text is not a plain decimal or has more places than `decimals`.
std::int64_t decimal_to_units(std::string_view text, int decimals);

}  // namespace lob
