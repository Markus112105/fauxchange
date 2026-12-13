#pragma once

// Server configuration, loaded once at startup from a JSON file.
//
// The file may contain // and /* */ comments. Decimal values (tick sizes, balances) must be
// JSON strings such as "0.01", never JSON numbers, so they reach the fixed-point parser
// without passing through a double. See config/fauxchange.example.jsonc.

#include "common/fixed_point.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange {

struct ListenConfig {
  std::string host = "127.0.0.1";
  /// REST API port. 0 asks the OS for a free port, which the tests rely on.
  std::uint16_t rest_port = 8080;
  /// WebSocket stream port. Parsed now, used from Phase 3.
  std::uint16_t ws_port = 8081;
};

struct SymbolConfig {
  std::string symbol;       // "BTCUSDT"
  std::string base_asset;   // "BTC"
  std::string quote_asset;  // "USDT"
  Price tick_size;          // smallest price increment
  Quantity step_size;       // smallest quantity increment
};

struct AccountConfig {
  std::string name;
  std::string api_key;
  std::string api_secret;
  /// Starting balance per asset. An ordered map, so iteration order is the same on every
  /// platform; that matters once balances feed the state hash.
  std::map<std::string, Quantity> balances;
};

struct Config {
  ListenConfig listen;
  std::vector<SymbolConfig> symbols;
  std::vector<AccountConfig> accounts;
};

/// Thrown for any problem with a config file. The message names the offending field, for
/// example `symbols[0].tick_size`.
class ConfigError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/// Parses and validates config JSON. Unknown keys are errors, so a typo cannot be silently
/// ignored. Throws ConfigError.
[[nodiscard]] Config parse_config(std::string_view json_text);

/// Reads `path` and parses it with parse_config. Throws ConfigError.
[[nodiscard]] Config load_config(const std::filesystem::path& path);

}  // namespace fauxchange
