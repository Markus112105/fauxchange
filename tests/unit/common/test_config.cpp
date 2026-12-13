#include "common/config.hpp"

#include "support/printers.hpp"  // IWYU pragma: keep

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <string>

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using fauxchange::Config;
using fauxchange::ConfigError;
using fauxchange::load_config;
using fauxchange::parse_config;
using fauxchange::Price;
using fauxchange::Quantity;

namespace {

// Asserts that parsing `json` fails with a ConfigError whose message mentions `expected`.
void check_rejected(const std::string& json, const std::string& expected) {
  CAPTURE(json);
  CHECK_THROWS_MATCHES(parse_config(json), ConfigError,
                       MessageMatches(ContainsSubstring(expected)));
}

std::string one_symbol(const std::string& tick_size_json) {
  return R"({"symbols": [{"symbol": "BTCUSDT", "base_asset": "BTC", "quote_asset": "USDT",
             "tick_size": )" +
         tick_size_json + R"(, "step_size": "0.00001"}]})";
}

std::string one_account(const std::string& fields_json) {
  return R"({"accounts": [{)" + fields_json + R"(}]})";
}

}  // namespace

TEST_CASE("the example config in the repository loads", "[common][config]") {
  const std::filesystem::path path =
      std::filesystem::path(FAUXCHANGE_SOURCE_DIR) / "config" / "fauxchange.example.jsonc";
  const Config config = load_config(path);

  CHECK(config.listen.host == "127.0.0.1");
  CHECK(config.listen.rest_port == 8080);
  CHECK(config.listen.ws_port == 8081);

  REQUIRE(config.symbols.size() == 2);
  CHECK(config.symbols[0].symbol == "BTCUSDT");
  CHECK(config.symbols[0].base_asset == "BTC");
  CHECK(config.symbols[0].quote_asset == "USDT");
  CHECK(config.symbols[0].tick_size == *Price::parse("0.01"));
  CHECK(config.symbols[0].step_size == *Quantity::parse("0.00001"));
  CHECK(config.symbols[1].symbol == "ETHUSDT");

  REQUIRE(config.accounts.size() == 2);
  CHECK(config.accounts[0].name == "alice");
  CHECK_FALSE(config.accounts[0].api_key.empty());
  CHECK_FALSE(config.accounts[0].api_secret.empty());
  CHECK(config.accounts[0].api_key != config.accounts[1].api_key);
  REQUIRE(config.accounts[0].balances.count("USDT") == 1);
  CHECK(config.accounts[0].balances.at("USDT") == *Quantity::parse("1000000"));
  CHECK(config.accounts[0].balances.at("BTC") == *Quantity::parse("10"));
}

TEST_CASE("an empty config object gives the defaults", "[common][config]") {
  const Config config = parse_config("{}");

  CHECK(config.listen.host == "127.0.0.1");
  CHECK(config.listen.rest_port == 8080);
  CHECK(config.listen.ws_port == 8081);
  CHECK(config.symbols.empty());
  CHECK(config.accounts.empty());
}

TEST_CASE("config files may contain comments", "[common][config]") {
  const Config config = parse_config(R"(
    // line comment
    {
      /* block comment */
      "listen": { "rest_port": 9000 } // trailing comment
    })");

  CHECK(config.listen.rest_port == 9000);
  // Fields that are left out keep their defaults.
  CHECK(config.listen.host == "127.0.0.1");
  CHECK(config.listen.ws_port == 8081);
}

TEST_CASE("port 0 is accepted so the OS can pick a free port", "[common][config]") {
  CHECK(parse_config(R"({"listen": {"rest_port": 0}})").listen.rest_port == 0);
  CHECK(parse_config(R"({"listen": {"rest_port": 65535}})").listen.rest_port == 65535);
}

TEST_CASE("malformed config is rejected with the offending field named", "[common][config]") {
  SECTION("not JSON") {
    check_rejected("{", "invalid JSON");
  }
  SECTION("not an object") {
    check_rejected("[]", "top level: expected an object");
  }

  SECTION("unknown keys are errors, not silently ignored") {
    check_rejected(R"({"lissten": {}})", "unknown key \"lissten\"");
    check_rejected(R"({"listen": {"rest_prot": 1}})", "listen: unknown key \"rest_prot\"");
  }

  SECTION("ports must be integers in range") {
    check_rejected(R"({"listen": {"rest_port": -1}})", "listen.rest_port");
    check_rejected(R"({"listen": {"rest_port": 65536}})", "listen.rest_port");
    check_rejected(R"({"listen": {"ws_port": "8081"}})", "listen.ws_port");
    check_rejected(R"({"listen": {"rest_port": 80.5}})", "listen.rest_port");
  }

  SECTION("host must be a non-empty string") {
    check_rejected(R"({"listen": {"host": ""}})", "listen.host");
    check_rejected(R"({"listen": {"host": 127}})", "listen.host");
  }
}

TEST_CASE("symbol entries are validated", "[common][config]") {
  SECTION("a valid symbol parses") {
    const Config config = parse_config(one_symbol(R"("0.01")"));
    REQUIRE(config.symbols.size() == 1);
    CHECK(config.symbols[0].tick_size == *Price::parse("0.01"));
  }

  SECTION("decimals must be strings so they never pass through a double") {
    check_rejected(one_symbol("0.01"), "symbols[0].tick_size: expected a decimal string");
  }

  SECTION("tick size must be a valid, positive decimal") {
    check_rejected(one_symbol(R"("0")"), "symbols[0].tick_size: must be greater than zero");
    check_rejected(one_symbol(R"("-0.01")"), "symbols[0].tick_size");
    check_rejected(one_symbol(R"("0.000000001")"), "too many decimals");
    check_rejected(one_symbol(R"("abc")"), "symbols[0].tick_size");
  }

  SECTION("required fields must be present") {
    check_rejected(R"({"symbols": [{"symbol": "BTCUSDT"}]})", "symbols[0].base_asset: missing");
  }

  SECTION("names are upper-case letters and digits") {
    check_rejected(R"({"symbols": [{"symbol": "btcusdt", "base_asset": "BTC",
                       "quote_asset": "USDT", "tick_size": "0.01", "step_size": "0.01"}]})",
                   "symbols[0].symbol: must be upper-case");
  }

  SECTION("symbols must be unique") {
    const std::string symbol = R"({"symbol": "BTCUSDT", "base_asset": "BTC", "quote_asset": "USDT",
                                   "tick_size": "0.01", "step_size": "0.00001"})";
    check_rejected(R"({"symbols": [)" + symbol + "," + symbol + "]}",
                   "symbols[1].symbol: duplicate symbol \"BTCUSDT\"");
  }

  SECTION("symbols must be an array") {
    check_rejected(R"({"symbols": {}})", "symbols: expected an array");
  }
}

TEST_CASE("account entries are validated", "[common][config]") {
  SECTION("a valid account parses") {
    const Config config = parse_config(one_account(
        R"("name": "alice", "api_key": "k", "api_secret": "s", "balances": {"USDT": "250.5"})"));
    REQUIRE(config.accounts.size() == 1);
    CHECK(config.accounts[0].name == "alice");
    CHECK(config.accounts[0].api_key == "k");
    CHECK(config.accounts[0].api_secret == "s");
    CHECK(config.accounts[0].balances.at("USDT") == *Quantity::parse("250.5"));
  }

  SECTION("balances are optional and may be zero") {
    const Config no_balances =
        parse_config(one_account(R"("name": "a", "api_key": "k", "api_secret": "s")"));
    CHECK(no_balances.accounts[0].balances.empty());

    const Config zero = parse_config(
        one_account(R"("name": "a", "api_key": "k", "api_secret": "s", "balances": {"BTC": "0"})"));
    CHECK(zero.accounts[0].balances.at("BTC").is_zero());
  }

  SECTION("key and secret are required") {
    check_rejected(one_account(R"("name": "a", "api_key": "k")"),
                   "accounts[0].api_secret: missing");
    check_rejected(one_account(R"("name": "a", "api_secret": "s")"),
                   "accounts[0].api_key: missing");
  }

  SECTION("balances must be decimal strings") {
    check_rejected(
        one_account(R"("name": "a", "api_key": "k", "api_secret": "s", "balances": {"BTC": 10})"),
        "accounts[0].balances.BTC: expected a decimal string");
    check_rejected(
        one_account(R"("name": "a", "api_key": "k", "api_secret": "s", "balances": {"BTC": "-1"})"),
        "accounts[0].balances.BTC");
  }

  SECTION("account names and API keys must be unique") {
    check_rejected(R"({"accounts": [{"name": "a", "api_key": "k1", "api_secret": "s"},
                                    {"name": "a", "api_key": "k2", "api_secret": "s"}]})",
                   "accounts[1].name: duplicate account name");
    check_rejected(R"({"accounts": [{"name": "a", "api_key": "k", "api_secret": "s"},
                                    {"name": "b", "api_key": "k", "api_secret": "s"}]})",
                   "accounts[1].api_key: duplicate API key");
  }
}

TEST_CASE("load_config reports a missing file", "[common][config]") {
  CHECK_THROWS_MATCHES(load_config("/nonexistent/fauxchange-config.jsonc"), ConfigError,
                       MessageMatches(ContainsSubstring("cannot open")));
}
