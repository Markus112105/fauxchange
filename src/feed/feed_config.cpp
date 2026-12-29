#include "feed/feed_config.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>

namespace fauxchange::feed {

namespace {

using Json = nlohmann::json;

[[noreturn]] void fail(const std::string& where, const std::string& problem) {
  throw ConfigError(where + ": " + problem);
}

void require_object(const Json& value, const std::string& where) {
  if (!value.is_object()) fail(where, "must be an object");
}

void reject_unknown_keys(const Json& object, std::initializer_list<std::string_view> allowed,
                         const std::string& where) {
  for (const auto& item : object.items()) {
    if (std::find(allowed.begin(), allowed.end(), item.key()) == allowed.end()) {
      fail(where.empty() ? item.key() : where + "." + item.key(), "unknown key");
    }
  }
}

std::string field(const std::string& where, std::string_view key) {
  return where.empty() ? std::string(key) : where + "." + std::string(key);
}

std::string required_string(const Json& object, std::string_view key, const std::string& where) {
  const auto it = object.find(key);
  if (it == object.end()) fail(field(where, key), "is required");
  if (!it->is_string()) fail(field(where, key), "must be a string");
  auto value = it->get<std::string>();
  if (value.empty()) fail(field(where, key), "must not be empty");
  return value;
}

// Reads an optional whole number in [min, max] into `out`, leaving it alone when absent.
template <class Integer>
void optional_integer(const Json& object, std::string_view key, const std::string& where,
                      std::int64_t min, std::int64_t max, Integer& out) {
  const auto it = object.find(key);
  if (it == object.end()) return;
  if (!it->is_number_integer()) fail(field(where, key), "must be a whole number");
  const auto value = it->get<std::int64_t>();
  if (value < min || value > max) {
    fail(field(where, key),
         "must be between " + std::to_string(min) + " and " + std::to_string(max));
  }
  out = static_cast<Integer>(value);
}

Url url_from(const Json& object, std::string_view key, const std::string& where,
             std::string_view required_scheme) {
  const std::string text = required_string(object, key, where);
  UrlParse parsed = parse_base_url(text);
  if (!parsed.ok()) fail(field(where, key), parsed.error);
  if (parsed.url.scheme != required_scheme) {
    fail(field(where, key), "must start with " + std::string(required_scheme) + "://");
  }
  return parsed.url;
}

bool is_upper_alnum(std::string_view text) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char c) {
    return std::isdigit(c) != 0 || (std::isalpha(c) != 0 && std::isupper(c) != 0);
  });
}

constexpr std::int64_t kMaxLimit = 100000;

ExchangeConfig parse_exchange(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"name", "rest_base_url", "ws_base_url", "ca_file"}, where);
  ExchangeConfig exchange;
  exchange.name = required_string(json, "name", where);
  exchange.rest_base_url = url_from(json, "rest_base_url", where, "https");
  exchange.ws_base_url = url_from(json, "ws_base_url", where, "wss");
  if (json.contains("ca_file")) exchange.ca_file = required_string(json, "ca_file", where);
  return exchange;
}

ReconcileConfig parse_reconcile(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(
      json, {"interval_seconds", "snapshot_limit", "compare_levels", "min_match_percent"}, where);
  ReconcileConfig reconcile;
  std::int64_t interval = reconcile.interval.count();
  // Each check costs request weight. At 5 s even the heaviest snapshot (250) stays at 3000 a
  // minute, half of what the exchange allows.
  optional_integer(json, "interval_seconds", where, 5, 86400, interval);
  reconcile.interval = std::chrono::seconds(interval);
  optional_integer(json, "snapshot_limit", where, 1, kMaxLimit, reconcile.snapshot_limit);
  optional_integer(json, "compare_levels", where, 1, kMaxLimit, reconcile.compare_levels);
  optional_integer(json, "min_match_percent", where, 0, 100, reconcile.min_match_percent);
  if (reconcile.compare_levels >= reconcile.snapshot_limit) {
    // The reference snapshot has to reach past the compared window, otherwise the last
    // compared level could not be told apart from the edge of the snapshot.
    fail(field(where, "compare_levels"), "must be less than snapshot_limit");
  }
  return reconcile;
}

InvariantConfig parse_invariants(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"stall_seconds", "max_levels_per_side"}, where);
  InvariantConfig invariants;
  std::int64_t stall = invariants.stall_after.count();
  optional_integer(json, "stall_seconds", where, 1, 86400, stall);
  invariants.stall_after = std::chrono::seconds(stall);
  optional_integer(json, "max_levels_per_side", where, 1, 10'000'000,
                   invariants.max_levels_per_side);
  return invariants;
}

ViewerConfig parse_viewer(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"depth_levels", "frames_per_second", "trade_tape_size"}, where);
  ViewerConfig viewer;
  optional_integer(json, "depth_levels", where, 1, 100, viewer.depth_levels);
  optional_integer(json, "frames_per_second", where, 1, 60, viewer.frames_per_second);
  optional_integer(json, "trade_tape_size", where, 1, 1000, viewer.trade_tape_size);
  return viewer;
}

}  // namespace

FeedConfig parse_feed_config(std::string_view json_text) {
  const Json root = Json::parse(json_text, nullptr, /*allow_exceptions=*/false,
                                /*ignore_comments=*/true);
  if (root.is_discarded()) throw ConfigError("config is not valid JSON");
  if (!root.is_object()) throw ConfigError("config must be a JSON object");
  reject_unknown_keys(root,
                      {"exchange", "symbols", "depth_update_ms", "sync_snapshot_limit", "reconcile",
                       "invariants", "viewer"},
                      "");

  FeedConfig config;
  if (!root.contains("exchange")) throw ConfigError("exchange: is required");
  config.exchange = parse_exchange(root["exchange"], "exchange");

  const auto symbols = root.find("symbols");
  if (symbols == root.end()) throw ConfigError("symbols: is required");
  if (!symbols->is_array() || symbols->empty()) {
    throw ConfigError("symbols: must be a non-empty array");
  }
  for (std::size_t i = 0; i < symbols->size(); ++i) {
    const Json& entry = (*symbols)[i];
    const std::string where = "symbols[" + std::to_string(i) + "]";
    if (!entry.is_string() || !is_upper_alnum(entry.get_ref<const std::string&>())) {
      fail(where, "must be an upper-case symbol such as \"BTCUSDT\"");
    }
    const auto& symbol = entry.get_ref<const std::string&>();
    if (std::find(config.symbols.begin(), config.symbols.end(), symbol) != config.symbols.end()) {
      fail(where, "duplicate symbol \"" + symbol + "\"");
    }
    config.symbols.push_back(symbol);
  }

  if (const auto it = root.find("depth_update_ms"); it != root.end()) {
    if (!it->is_number_integer() ||
        (it->get<std::int64_t>() != 100 && it->get<std::int64_t>() != 1000)) {
      throw ConfigError("depth_update_ms: must be 100 or 1000");
    }
    config.depth_update_ms = it->get<int>();
  }
  optional_integer(root, "sync_snapshot_limit", "", 1, kMaxLimit, config.sync_snapshot_limit);
  if (root.contains("reconcile"))
    config.reconcile = parse_reconcile(root["reconcile"], "reconcile");
  if (root.contains("invariants")) {
    config.invariants = parse_invariants(root["invariants"], "invariants");
  }
  if (root.contains("viewer")) config.viewer = parse_viewer(root["viewer"], "viewer");
  return config;
}

FeedConfig load_feed_config(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file) throw ConfigError("cannot open config file: " + path.string());
  std::ostringstream text;
  text << file.rdbuf();
  return parse_feed_config(text.str());
}

}  // namespace fauxchange::feed
