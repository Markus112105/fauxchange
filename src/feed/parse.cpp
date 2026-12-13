#include "feed/parse.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Wire format sources, checked 2026-12-13 against https://docs.binance.us (latest changelog
// entry 2026-12-08) and against live messages from stream.binance.us and api.binance.us:
//
//   "Order Book Depth Diff Stream":  e, E, s, U, u, b, a
//   "Trade Data Stream":             e, E, s, t, p, q, T, m, M
//   "Get Order Book Depth":          lastUpdateId, bids, asks
//   "WebSocket Information":         combined streams are wrapped as {"stream", "data"}
//
// Prices and quantities arrive as decimal strings and are parsed exactly; a value that does
// not fit the fixed-point type is a parse error, never a rounded number.

namespace fauxchange::feed {

namespace {

using Json = nlohmann::json;

std::optional<std::uint64_t> unsigned_field(const Json& object, const char* key) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_number_unsigned()) return std::nullopt;
  return it->get<std::uint64_t>();
}

std::optional<std::string> string_field(const Json& object, const char* key) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_string()) return std::nullopt;
  return it->get<std::string>();
}

std::optional<Timestamp> millis_field(const Json& object, const char* key) {
  const auto value = unsigned_field(object, key);
  if (!value || *value > static_cast<std::uint64_t>(INT64_MAX / 1000)) return std::nullopt;
  return Timestamp::from_millis(static_cast<std::int64_t>(*value));
}

template <class Decimal>
std::optional<Decimal> decimal_field(const Json& object, const char* key) {
  const auto text = string_field(object, key);
  if (!text) return std::nullopt;
  return Decimal::parse(*text);
}

// Reads an array of [price, quantity] string pairs. Returns an error message, or an empty
// string on success.
std::string read_levels(const Json& object, const char* key, std::vector<BookLevel>& out) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_array()) {
    return std::string("\"") + key + "\" is missing or not an array";
  }
  out.reserve(it->size());
  for (const Json& entry : *it) {
    if (!entry.is_array() || entry.size() < 2 || !entry[0].is_string() || !entry[1].is_string()) {
      return std::string("\"") + key + "\" holds an entry that is not [price, quantity] strings";
    }
    const auto price = Price::parse(entry[0].get_ref<const std::string&>());
    const auto quantity = Quantity::parse(entry[1].get_ref<const std::string&>());
    if (!price || !quantity) {
      return std::string("\"") + key + "\" holds a price or quantity that is not a valid decimal";
    }
    out.push_back(BookLevel{*price, *quantity});
  }
  return {};
}

StreamMessage parse_depth_diff(const Json& object) {
  DepthDiff diff;
  const auto symbol = string_field(object, "s");
  const auto event_time = millis_field(object, "E");
  const auto first = unsigned_field(object, "U");
  const auto final = unsigned_field(object, "u");
  if (!symbol) return ParseError{"depthUpdate: \"s\" is missing or not a string"};
  if (!event_time) return ParseError{"depthUpdate: \"E\" is missing or not a timestamp"};
  if (!first) return ParseError{"depthUpdate: \"U\" is missing or not an unsigned integer"};
  if (!final) return ParseError{"depthUpdate: \"u\" is missing or not an unsigned integer"};
  if (*first > *final) return ParseError{"depthUpdate: \"U\" is greater than \"u\""};
  diff.symbol = *symbol;
  diff.event_time = *event_time;
  diff.first_update_id = *first;
  diff.final_update_id = *final;
  if (auto error = read_levels(object, "b", diff.bids); !error.empty()) {
    return ParseError{"depthUpdate: " + error};
  }
  if (auto error = read_levels(object, "a", diff.asks); !error.empty()) {
    return ParseError{"depthUpdate: " + error};
  }
  return diff;
}

StreamMessage parse_trade(const Json& object) {
  PublicTrade trade;
  const auto symbol = string_field(object, "s");
  const auto event_time = millis_field(object, "E");
  const auto trade_time = millis_field(object, "T");
  const auto id = unsigned_field(object, "t");
  const auto price = decimal_field<Price>(object, "p");
  const auto quantity = decimal_field<Quantity>(object, "q");
  const auto maker = object.find("m");
  if (!symbol) return ParseError{"trade: \"s\" is missing or not a string"};
  if (!event_time) return ParseError{"trade: \"E\" is missing or not a timestamp"};
  if (!trade_time) return ParseError{"trade: \"T\" is missing or not a timestamp"};
  if (!id) return ParseError{"trade: \"t\" is missing or not an unsigned integer"};
  if (!price) return ParseError{"trade: \"p\" is missing or not a valid decimal"};
  if (!quantity) return ParseError{"trade: \"q\" is missing or not a valid decimal"};
  if (maker == object.end() || !maker->is_boolean()) {
    return ParseError{"trade: \"m\" is missing or not a boolean"};
  }
  trade.symbol = *symbol;
  trade.event_time = *event_time;
  trade.trade_time = *trade_time;
  trade.trade_id = *id;
  trade.price = *price;
  trade.quantity = *quantity;
  trade.buyer_is_maker = maker->get<bool>();
  return trade;
}

}  // namespace

StreamMessage parse_stream_message(std::string_view text) {
  const Json root = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) return ParseError{"not valid JSON"};
  if (!root.is_object()) return ParseError{"not a JSON object"};

  // Combined streams wrap the payload; raw streams send it bare.
  const Json* payload = &root;
  if (const auto data = root.find("data"); data != root.end() && root.contains("stream")) {
    if (!data->is_object()) return ParseError{"combined stream \"data\" is not an object"};
    payload = &*data;
  }

  const auto event_type = string_field(*payload, "e");
  if (!event_type) return UnknownMessage{};
  if (*event_type == "depthUpdate") return parse_depth_diff(*payload);
  if (*event_type == "trade") return parse_trade(*payload);
  // UNVERIFIED: the docs announce a `serverShutdown` event "delivered as JSON in a WebSocket
  // text frame" and show no payload, so it is not parsed. It lands here if it carries an "e"
  // field and one line up if it does not; either way the feed reconnects when the
  // connection closes (docs/COMPATIBILITY.md#unverified).
  return UnknownMessage{*event_type};
}

SnapshotParse parse_depth_snapshot(std::string_view text) {
  const Json root = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) return ParseError{"not valid JSON"};
  if (!root.is_object()) return ParseError{"not a JSON object"};

  if (const auto message = string_field(root, "msg"); message && root.contains("code")) {
    return ParseError{"the exchange answered with an error: " + *message};
  }

  DepthSnapshot snapshot;
  const auto last_update_id = unsigned_field(root, "lastUpdateId");
  if (!last_update_id) {
    return ParseError{"depth: \"lastUpdateId\" is missing or not an unsigned integer"};
  }
  snapshot.last_update_id = *last_update_id;
  if (auto error = read_levels(root, "bids", snapshot.bids); !error.empty()) {
    return ParseError{"depth: " + error};
  }
  if (auto error = read_levels(root, "asks", snapshot.asks); !error.empty()) {
    return ParseError{"depth: " + error};
  }
  return snapshot;
}

}  // namespace fauxchange::feed
