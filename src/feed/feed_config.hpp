#pragma once

// Configuration for the feed and the viewer, loaded once at startup from a JSON file.
//
// It follows the same rules as the server config (src/common/config.hpp): comments are
// allowed, unknown keys are errors, and every problem is reported as a ConfigError naming
// the offending field. See config/viewer.example.jsonc.

#include "common/config.hpp"  // IWYU pragma: keep (ConfigError)
#include "feed/endpoints.hpp"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange::feed {

struct ExchangeConfig {
  /// A label for display and for fixture files. It selects nothing.
  std::string name;
  /// Where depth snapshots are fetched from, for example `https://api.binance.us`.
  Url rest_base_url;
  /// Where the market data streams are, for example `wss://stream.binance.us:9443`.
  Url ws_base_url;
  /// A PEM file of trusted certificate authorities. Empty means the system trust store.
  std::string ca_file;
};

struct ReconcileConfig {
  /// How often a fresh REST snapshot is fetched to check the local book against.
  /// At least 5 seconds in a config file: every check costs request weight.
  std::chrono::seconds interval{10};
  /// The `limit` of that snapshot. Must be greater than `compare_levels`.
  std::size_t snapshot_limit = 1000;
  /// How many levels from the top of each side are compared.
  std::size_t compare_levels = 20;
  /// A reconciliation passes when each side matches at least this percentage.
  int min_match_percent = 100;
};

struct InvariantConfig {
  /// The stream counts as stalled after this long without a depth diff or a trade.
  std::chrono::seconds stall_after{30};
  /// More levels than this on one side counts as unbounded growth.
  std::size_t max_levels_per_side = 20000;
};

struct ViewerConfig {
  /// Rows shown on each side of the ladder at startup.
  std::size_t depth_levels = 15;
  int frames_per_second = 20;
  /// Trades kept in the tape.
  std::size_t trade_tape_size = 40;
};

struct FeedConfig {
  ExchangeConfig exchange;
  /// Symbols the viewer can switch between. The first one is shown at startup.
  std::vector<std::string> symbols;
  /// Depth diff stream speed in milliseconds: 100 or 1000.
  int depth_update_ms = 100;
  /// The `limit` of the snapshot a (re)sync starts from.
  std::size_t sync_snapshot_limit = 5000;
  ReconcileConfig reconcile;
  InvariantConfig invariants;
  ViewerConfig viewer;
};

/// Parses and validates feed config JSON. Throws ConfigError.
[[nodiscard]] FeedConfig parse_feed_config(std::string_view json_text);

/// Reads `path` and parses it with parse_feed_config. Throws ConfigError.
[[nodiscard]] FeedConfig load_feed_config(const std::filesystem::path& path);

}  // namespace fauxchange::feed
