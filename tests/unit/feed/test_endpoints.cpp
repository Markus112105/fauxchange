// Base URL parsing, and the request targets built from it.

#include "feed/endpoints.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <stdexcept>
#include <string>

using Catch::Matchers::ContainsSubstring;
using fauxchange::feed::combined_stream_target;
using fauxchange::feed::depth_snapshot_target;
using fauxchange::feed::depth_stream_name;
using fauxchange::feed::parse_base_url;
using fauxchange::feed::trade_stream_name;
using fauxchange::feed::Url;

TEST_CASE("endpoints: base URLs", "[endpoints]") {
  SECTION("https with the default port") {
    const auto parsed = parse_base_url("https://api.binance.us");
    REQUIRE(parsed.ok());
    CHECK(parsed.url == Url{"https", "api.binance.us", 443, ""});
  }
  SECTION("wss with an explicit port") {
    const auto parsed = parse_base_url("wss://stream.binance.us:9443");
    REQUIRE(parsed.ok());
    CHECK(parsed.url == Url{"wss", "stream.binance.us", 9443, ""});
  }
  SECTION("scheme and host are case-insensitive; a trailing slash is dropped") {
    const auto parsed = parse_base_url("HTTPS://API.Example.COM/");
    REQUIRE(parsed.ok());
    CHECK(parsed.url == Url{"https", "api.example.com", 443, ""});
  }
  SECTION("a path prefix is kept") {
    const auto parsed = parse_base_url("https://gateway.example.com:8443/spot/");
    REQUIRE(parsed.ok());
    CHECK(parsed.url == Url{"https", "gateway.example.com", 8443, "/spot"});
  }
}

TEST_CASE("endpoints: base URLs that are rejected", "[endpoints]") {
  CHECK_THAT(parse_base_url("api.binance.us").error, ContainsSubstring("missing scheme"));
  // The feed clients are TLS only.
  CHECK_THAT(parse_base_url("http://api.binance.us").error, ContainsSubstring("TLS only"));
  CHECK_THAT(parse_base_url("ws://localhost:8081").error, ContainsSubstring("TLS only"));
  CHECK_THAT(parse_base_url("https://").error, ContainsSubstring("invalid host"));
  CHECK_THAT(parse_base_url("https://exa mple.com").error, ContainsSubstring("invalid host"));
  CHECK_THAT(parse_base_url("https://example.com:0").error, ContainsSubstring("invalid port"));
  CHECK_THAT(parse_base_url("https://example.com:65536").error, ContainsSubstring("invalid port"));
  CHECK_THAT(parse_base_url("https://example.com:abc").error, ContainsSubstring("invalid port"));
  CHECK_THAT(parse_base_url("https://example.com/api?x=1").error, ContainsSubstring("query"));
  CHECK_THAT(parse_base_url("https://user@example.com").error, ContainsSubstring("user info"));
}

TEST_CASE("endpoints: stream names are lower case", "[endpoints]") {
  CHECK(depth_stream_name("BTCUSDT", 100) == "btcusdt@depth@100ms");
  CHECK(depth_stream_name("BTCUSDT", 1000) == "btcusdt@depth");
  CHECK(trade_stream_name("ETHUSDT") == "ethusdt@trade");
  CHECK_THROWS_AS(depth_stream_name("BTCUSDT", 250), std::invalid_argument);
}

TEST_CASE("endpoints: request targets", "[endpoints]") {
  const Url ws = parse_base_url("wss://stream.binance.us:9443").url;
  const Url rest = parse_base_url("https://api.binance.us").url;

  CHECK(combined_stream_target(ws, {"btcusdt@depth@100ms", "btcusdt@trade"}) ==
        "/stream?streams=btcusdt@depth@100ms/btcusdt@trade");
  CHECK(depth_snapshot_target(rest, "BTCUSDT", 5000) == "/api/v3/depth?symbol=BTCUSDT&limit=5000");

  SECTION("a path prefix from the base URL comes first") {
    const Url prefixed = parse_base_url("https://gateway.example.com/spot").url;
    CHECK(depth_snapshot_target(prefixed, "ETHUSDT", 100) ==
          "/spot/api/v3/depth?symbol=ETHUSDT&limit=100");
  }
}
