// The feed and viewer config loader.

#include "feed/feed_config.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <filesystem>
#include <string>

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using fauxchange::ConfigError;
using fauxchange::feed::FeedConfig;
using fauxchange::feed::load_feed_config;
using fauxchange::feed::parse_feed_config;

namespace {

const char* const kMinimal = R"({
  "exchange": {
    "name": "example",
    "rest_base_url": "https://api.example.com",
    "ws_base_url": "wss://stream.example.com:9443"
  },
  "symbols": ["BTCUSDT"]
})";

// kMinimal with `extra` spliced in as additional top-level members.
std::string minimal_plus(const std::string& extra) {
  std::string text = kMinimal;
  text.insert(text.rfind('}'), "," + extra + "\n");
  return text;
}

}  // namespace

TEST_CASE("feed config: the example file loads", "[feed_config]") {
  const auto path =
      std::filesystem::path(FAUXCHANGE_SOURCE_DIR) / "config" / "viewer.example.jsonc";
  const FeedConfig config = load_feed_config(path);

  CHECK(config.exchange.name == "binance.us");
  CHECK(config.exchange.rest_base_url.host == "api.binance.us");
  CHECK(config.exchange.rest_base_url.port == 443);
  CHECK(config.exchange.ws_base_url.host == "stream.binance.us");
  CHECK(config.exchange.ws_base_url.port == 9443);
  CHECK(config.exchange.ca_file.empty());
  REQUIRE_FALSE(config.symbols.empty());
  CHECK(config.symbols.front() == "BTCUSDT");
  // The reference snapshot must reach past the compared window.
  CHECK(config.reconcile.compare_levels < config.reconcile.snapshot_limit);
}

TEST_CASE("feed config: a minimal file gets the defaults", "[feed_config]") {
  const FeedConfig config = parse_feed_config(kMinimal);

  CHECK(config.exchange.rest_base_url.scheme == "https");
  CHECK(config.exchange.ws_base_url.scheme == "wss");
  CHECK(config.symbols == std::vector<std::string>{"BTCUSDT"});
  CHECK(config.depth_update_ms == 100);
  CHECK(config.sync_snapshot_limit == 5000);
  CHECK(config.reconcile.interval == std::chrono::seconds(10));
  CHECK(config.reconcile.snapshot_limit == 1000);
  CHECK(config.reconcile.compare_levels == 20);
  CHECK(config.reconcile.min_match_percent == 100);
  CHECK(config.invariants.stall_after == std::chrono::seconds(30));
  CHECK(config.invariants.max_levels_per_side == 20000);
  CHECK(config.viewer.depth_levels == 15);
  CHECK(config.viewer.frames_per_second == 20);
  CHECK(config.viewer.trade_tape_size == 40);
}

TEST_CASE("feed config: every section can be set", "[feed_config]") {
  const FeedConfig config = parse_feed_config(minimal_plus(R"(
    "depth_update_ms": 1000,
    "sync_snapshot_limit": 1000,
    "reconcile": {"interval_seconds": 30, "snapshot_limit": 500, "compare_levels": 50,
                  "min_match_percent": 95},
    "invariants": {"stall_seconds": 12, "max_levels_per_side": 9000},
    "viewer": {"depth_levels": 25, "frames_per_second": 10, "trade_tape_size": 100}
  )"));

  CHECK(config.depth_update_ms == 1000);
  CHECK(config.sync_snapshot_limit == 1000);
  CHECK(config.reconcile.interval == std::chrono::seconds(30));
  CHECK(config.reconcile.snapshot_limit == 500);
  CHECK(config.reconcile.compare_levels == 50);
  CHECK(config.reconcile.min_match_percent == 95);
  CHECK(config.invariants.stall_after == std::chrono::seconds(12));
  CHECK(config.invariants.max_levels_per_side == 9000);
  CHECK(config.viewer.depth_levels == 25);
  CHECK(config.viewer.frames_per_second == 10);
  CHECK(config.viewer.trade_tape_size == 100);
}

TEST_CASE("feed config: comments are allowed", "[feed_config]") {
  CHECK_NOTHROW(parse_feed_config(minimal_plus("// a comment\n \"depth_update_ms\": 100")));
}

TEST_CASE("feed config: problems are reported with the field that caused them", "[feed_config]") {
  const auto fails_with = [](const std::string& text, const std::string& expected) {
    CHECK_THROWS_MATCHES(parse_feed_config(text), ConfigError,
                         MessageMatches(ContainsSubstring(expected)));
  };

  fails_with("{", "not valid JSON");
  fails_with(R"({"symbols": ["BTCUSDT"]})", "exchange: is required");
  fails_with(minimal_plus(R"("depth_levels": 10)"), "depth_levels: unknown key");
  fails_with(minimal_plus(R"("depth_update_ms": 250)"), "depth_update_ms: must be 100 or 1000");
  fails_with(minimal_plus(R"("viewer": {"frames_per_second": 0})"),
             "viewer.frames_per_second: must be between 1 and 60");
  fails_with(minimal_plus(R"("viewer": {"fps": 30})"), "viewer.fps: unknown key");
  fails_with(minimal_plus(R"("reconcile": {"min_match_percent": 101})"),
             "reconcile.min_match_percent");
  fails_with(minimal_plus(R"("reconcile": {"snapshot_limit": 20, "compare_levels": 20})"),
             "reconcile.compare_levels: must be less than snapshot_limit");
  fails_with(minimal_plus(R"("invariants": {"stall_seconds": "soon"})"),
             "invariants.stall_seconds: must be a whole number");
}

TEST_CASE("feed config: checks may not be closer together than 5 seconds", "[feed_config]") {
  // Each one costs request weight, and one a second with a large snapshot is over the limit.
  CHECK_THROWS_MATCHES(
      parse_feed_config(minimal_plus(R"("reconcile": {"interval_seconds": 4})")), ConfigError,
      MessageMatches(ContainsSubstring("reconcile.interval_seconds: must be between 5 and 86400")));
  const FeedConfig config =
      parse_feed_config(minimal_plus(R"("reconcile": {"interval_seconds": 5})"));
  CHECK(config.reconcile.interval == std::chrono::seconds(5));
}

TEST_CASE("feed config: base URLs must be TLS URLs of the right kind", "[feed_config]") {
  const auto with_urls = [](const std::string& rest, const std::string& ws) {
    return R"({"exchange": {"name": "x", "rest_base_url": ")" + rest + R"(", "ws_base_url": ")" +
           ws + R"("}, "symbols": ["BTCUSDT"]})";
  };

  CHECK_THROWS_MATCHES(
      parse_feed_config(with_urls("http://api.example.com", "wss://s.example.com")), ConfigError,
      MessageMatches(ContainsSubstring("exchange.rest_base_url")));
  CHECK_THROWS_MATCHES(
      parse_feed_config(with_urls("wss://api.example.com", "wss://s.example.com")), ConfigError,
      MessageMatches(ContainsSubstring("rest_base_url: must start with https://")));
  CHECK_THROWS_MATCHES(
      parse_feed_config(with_urls("https://api.example.com", "https://s.example.com")), ConfigError,
      MessageMatches(ContainsSubstring("ws_base_url: must start with wss://")));
}

TEST_CASE("feed config: symbols must be distinct upper-case names", "[feed_config]") {
  const auto with_symbols = [](const std::string& symbols) {
    return R"({"exchange": {"name": "x", "rest_base_url": "https://a.example.com",
               "ws_base_url": "wss://s.example.com"}, "symbols": )" +
           symbols + "}";
  };

  CHECK_THROWS_MATCHES(parse_feed_config(with_symbols("[]")), ConfigError,
                       MessageMatches(ContainsSubstring("symbols: must be a non-empty array")));
  CHECK_THROWS_MATCHES(parse_feed_config(with_symbols(R"(["btcusdt"])")), ConfigError,
                       MessageMatches(ContainsSubstring("symbols[0]")));
  CHECK_THROWS_MATCHES(parse_feed_config(with_symbols(R"(["BTCUSDT", "BTCUSDT"])")), ConfigError,
                       MessageMatches(ContainsSubstring("symbols[1]: duplicate symbol")));
}

TEST_CASE("feed config: a missing file is a ConfigError", "[feed_config]") {
  CHECK_THROWS_AS(load_feed_config("/nonexistent/viewer.jsonc"), ConfigError);
}
