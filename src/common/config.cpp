#include "common/config.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <set>
#include <sstream>

namespace fauxchange {

namespace {

using Json = nlohmann::json;

[[noreturn]] void fail(const std::string& where, const std::string& what) {
  throw ConfigError("config: " + where + ": " + what);
}

void require_object(const Json& value, const std::string& where) {
  if (!value.is_object()) fail(where, "expected an object");
}

void reject_unknown_keys(const Json& object, std::initializer_list<std::string_view> allowed,
                         const std::string& where) {
  for (const auto& item : object.items()) {
    if (std::find(allowed.begin(), allowed.end(), item.key()) == allowed.end()) {
      fail(where, "unknown key \"" + item.key() + "\"");
    }
  }
}

std::string field(const std::string& where, std::string_view key) {
  return where.empty() ? std::string(key) : where + "." + std::string(key);
}

std::string required_string(const Json& object, std::string_view key, const std::string& where) {
  const auto it = object.find(key);
  if (it == object.end()) fail(field(where, key), "missing");
  if (!it->is_string()) fail(field(where, key), "expected a string");
  std::string value = it->get<std::string>();
  if (value.empty()) fail(field(where, key), "must not be empty");
  return value;
}

template <class Decimal>
Decimal decimal_from(const Json& value, const std::string& where) {
  if (!value.is_string()) {
    fail(where, "expected a decimal string such as \"0.01\", not a JSON number");
  }
  const DecimalParse parsed = parse_decimal(value.get<std::string>());
  if (!parsed.ok()) {
    fail(where, "\"" + value.get<std::string>() + "\" is not a valid decimal (" +
                    std::string(to_string(parsed.error)) + ")");
  }
  return Decimal::from_raw(parsed.raw);
}

template <class Decimal>
Decimal required_positive_decimal(const Json& object, std::string_view key,
                                  const std::string& where) {
  const auto it = object.find(key);
  if (it == object.end()) fail(field(where, key), "missing");
  const Decimal value = decimal_from<Decimal>(*it, field(where, key));
  if (value.is_zero()) fail(field(where, key), "must be greater than zero");
  return value;
}

std::uint16_t port_from(const Json& value, const std::string& where) {
  if (!value.is_number_integer()) fail(where, "expected an integer port");
  const auto port = value.get<std::int64_t>();
  if (port < 0 || port > 65535) fail(where, "port must be between 0 and 65535");
  return static_cast<std::uint16_t>(port);
}

// A JSON number written without a fraction and without an exponent, from `min` to `max`.
std::uint64_t required_integer(const Json& object, std::string_view key, const std::string& where,
                               std::uint64_t min, std::uint64_t max) {
  const auto it = object.find(key);
  if (it == object.end()) fail(field(where, key), "missing");
  // The parser keeps a number written with a fraction or an exponent ("1.0", "1e3"), and an
  // integer too large for 64 bits, as a floating-point value. None of them is an integer here.
  if (!it->is_number_integer()) {
    fail(field(where, key), "expected an integer, written without a fraction or an exponent");
  }
  const std::string range =
      "must be between " + std::to_string(min) + " and " + std::to_string(max);
  // Only a value written with a minus sign is kept signed.
  if (!it->is_number_unsigned() && it->get<std::int64_t>() < 0) fail(field(where, key), range);
  const std::uint64_t value = it->is_number_unsigned()
                                  ? it->get<std::uint64_t>()
                                  : static_cast<std::uint64_t>(it->get<std::int64_t>());
  if (value < min || value > max) fail(field(where, key), range);
  return value;
}

bool is_upper_alnum(std::string_view text) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
  });
}

ListenConfig parse_listen(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"host", "rest_port", "ws_port"}, where);

  ListenConfig listen;
  if (json.contains("host")) listen.host = required_string(json, "host", where);
  if (json.contains("rest_port"))
    listen.rest_port = port_from(json["rest_port"], field(where, "rest_port"));
  if (json.contains("ws_port"))
    listen.ws_port = port_from(json["ws_port"], field(where, "ws_port"));
  return listen;
}

SymbolConfig parse_symbol(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"symbol", "base_asset", "quote_asset", "tick_size", "step_size"},
                      where);

  SymbolConfig symbol;
  symbol.symbol = required_string(json, "symbol", where);
  symbol.base_asset = required_string(json, "base_asset", where);
  symbol.quote_asset = required_string(json, "quote_asset", where);
  for (const auto& [key, value] :
       {std::pair{"symbol", &symbol.symbol}, std::pair{"base_asset", &symbol.base_asset},
        std::pair{"quote_asset", &symbol.quote_asset}}) {
    if (!is_upper_alnum(*value)) fail(field(where, key), "must be upper-case letters and digits");
  }
  symbol.tick_size = required_positive_decimal<Price>(json, "tick_size", where);
  symbol.step_size = required_positive_decimal<Quantity>(json, "step_size", where);
  return symbol;
}

AccountConfig parse_account(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"name", "api_key", "api_secret", "balances"}, where);

  AccountConfig account;
  account.name = required_string(json, "name", where);
  account.api_key = required_string(json, "api_key", where);
  account.api_secret = required_string(json, "api_secret", where);

  if (const auto it = json.find("balances"); it != json.end()) {
    const std::string balances_where = field(where, "balances");
    require_object(*it, balances_where);
    for (const auto& item : it->items()) {
      const std::string asset_where = field(balances_where, item.key());
      if (!is_upper_alnum(item.key()))
        fail(asset_where, "asset must be upper-case letters and digits");
      account.balances.emplace(item.key(), decimal_from<Quantity>(item.value(), asset_where));
    }
  }
  return account;
}

std::string indexed(std::string_view array, std::size_t index) {
  return std::string(array) + "[" + std::to_string(index) + "]";
}

SeededBooksConfig parse_seeded_books(const Json& json, const std::string& where) {
  require_object(json, where);
  reject_unknown_keys(json, {"seed", "last_update_id"}, where);

  SeededBooksConfig seeded;
  seeded.seed = required_integer(json, "seed", where, 0, kMaxSeed);
  // UNVERIFIED (U-16): the range of `lastUpdateId` is fauxchange's choice; see kMaxLastUpdateId.
  seeded.last_update_id = required_integer(json, "last_update_id", where, 1, kMaxLastUpdateId);
  return seeded;
}

}  // namespace

Config parse_config(std::string_view json_text) {
  Json root;
  try {
    root =
        Json::parse(json_text, /*cb=*/nullptr, /*allow_exceptions=*/true, /*ignore_comments=*/true);
  } catch (const Json::parse_error& error) {
    throw ConfigError(std::string("config: invalid JSON: ") + error.what());
  }

  require_object(root, "top level");
  reject_unknown_keys(root, {"listen", "symbols", "accounts", "seeded_books"}, "top level");

  Config config;
  if (const auto it = root.find("listen"); it != root.end()) {
    config.listen = parse_listen(*it, "listen");
  }

  if (const auto it = root.find("symbols"); it != root.end()) {
    if (!it->is_array()) fail("symbols", "expected an array");
    std::set<std::string> seen;
    for (std::size_t i = 0; i < it->size(); ++i) {
      SymbolConfig symbol = parse_symbol((*it)[i], indexed("symbols", i));
      if (!seen.insert(symbol.symbol).second) {
        fail(indexed("symbols", i) + ".symbol", "duplicate symbol \"" + symbol.symbol + "\"");
      }
      config.symbols.push_back(std::move(symbol));
    }
  }

  if (const auto it = root.find("accounts"); it != root.end()) {
    if (!it->is_array()) fail("accounts", "expected an array");
    std::set<std::string> names;
    std::set<std::string> keys;
    for (std::size_t i = 0; i < it->size(); ++i) {
      AccountConfig account = parse_account((*it)[i], indexed("accounts", i));
      if (!names.insert(account.name).second) {
        fail(indexed("accounts", i) + ".name", "duplicate account name \"" + account.name + "\"");
      }
      // The API key identifies the account on every signed request, so it must be unique.
      // The key itself is left out of the message: config errors end up in logs.
      if (!keys.insert(account.api_key).second) {
        fail(indexed("accounts", i) + ".api_key", "duplicate API key");
      }
      config.accounts.push_back(std::move(account));
    }
  }

  if (const auto it = root.find("seeded_books"); it != root.end()) {
    config.seeded_books = parse_seeded_books(*it, "seeded_books");
    // A seeded book multiplies a tick count by tick_size and a step count by step_size. This
    // bound and the one on the seed keep every such product inside the fixed-point range.
    for (std::size_t i = 0; i < config.symbols.size(); ++i) {
      if (config.symbols[i].tick_size.raw() > kMaxSeededStepRaw) {
        fail(indexed("symbols", i) + ".tick_size",
             "must be at most 10000 when seeded_books is present");
      }
      if (config.symbols[i].step_size.raw() > kMaxSeededStepRaw) {
        fail(indexed("symbols", i) + ".step_size",
             "must be at most 10000 when seeded_books is present");
      }
    }
  }

  return config;
}

Config load_config(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file) throw ConfigError("config: cannot open " + path.string());
  std::ostringstream text;
  text << file.rdbuf();
  return parse_config(text.str());
}

}  // namespace fauxchange
