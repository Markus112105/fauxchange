#pragma once

// Turns the exchange's JSON text into the structs in types.hpp. This is the only place in
// the feed that knows the wire format; decimal strings become fixed-point values here and
// nothing downstream sees JSON.

#include "feed/types.hpp"

#include <string>
#include <string_view>
#include <variant>

namespace fauxchange::feed {

/// The text could not be turned into a message. `message` says which field was wrong.
struct ParseError {
  std::string message;
};

/// Valid JSON that is not a depth diff or a trade: a subscription response, or an event type
/// this feed does not handle. `event_type` is the "e" field, or empty if there was none.
struct UnknownMessage {
  std::string event_type;
};

using StreamMessage = std::variant<DepthDiff, PublicTrade, UnknownMessage, ParseError>;

/// Parses one WebSocket text frame. Accepts both raw stream payloads and combined-stream
/// payloads (`{"stream": "...", "data": {...}}`).
[[nodiscard]] StreamMessage parse_stream_message(std::string_view text);

using SnapshotParse = std::variant<DepthSnapshot, ParseError>;

/// Parses the body of a `GET /api/v3/depth` response. An error body
/// (`{"code": ..., "msg": "..."}`) becomes a ParseError carrying the exchange's message.
[[nodiscard]] SnapshotParse parse_depth_snapshot(std::string_view text);

}  // namespace fauxchange::feed
