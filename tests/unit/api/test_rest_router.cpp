// REST endpoints, tested through the Router without any sockets.
//
// Expected shapes come from Binance's rest-api.md:
//   GET /api/v3/ping -> {}
//   GET /api/v3/time -> {"serverTime": 1499827319559}

#include "api/rest/router.hpp"
#include "common/clock.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <string>

using fauxchange::Timestamp;
using fauxchange::VirtualClock;
using fauxchange::api::rest::Request;
using fauxchange::api::rest::Response;
using fauxchange::api::rest::Router;
namespace http = boost::beast::http;

namespace {

Request make_request(http::verb method, const std::string& target) {
  Request request{method, target, /*version=*/11};
  request.set(http::field::host, "localhost");
  request.prepare_payload();
  return request;
}

std::string header(const Response& response, http::field field) {
  const auto value = response[field];
  return std::string{value.data(), value.size()};
}

}  // namespace

TEST_CASE("GET /api/v3/ping returns an empty JSON object", "[rest][ping]") {
  const VirtualClock clock;
  const Router router{clock};

  const Response response = router.handle(make_request(http::verb::get, "/api/v3/ping"));

  CHECK(response.result() == http::status::ok);
  CHECK(header(response, http::field::content_type) == "application/json;charset=UTF-8");
  CHECK(response.body() == "{}");

  const auto json = nlohmann::json::parse(response.body());
  CHECK(json.is_object());
  CHECK(json.empty());
}

TEST_CASE("GET /api/v3/time returns the clock's time in milliseconds", "[rest][time]") {
  VirtualClock clock{Timestamp::from_millis(1'499'827'319'559)};
  const Router router{clock};

  const Response response = router.handle(make_request(http::verb::get, "/api/v3/time"));

  CHECK(response.result() == http::status::ok);
  CHECK(header(response, http::field::content_type) == "application/json;charset=UTF-8");

  // Exactly one key, an integer number of milliseconds: no string, no fraction.
  const auto json = nlohmann::json::parse(response.body());
  REQUIRE(json.is_object());
  CHECK(json.size() == 1);
  REQUIRE(json.contains("serverTime"));
  CHECK(json["serverTime"].is_number_integer());
  CHECK(json["serverTime"].get<std::int64_t>() == 1'499'827'319'559);
  CHECK(response.body() == R"({"serverTime":1499827319559})");

  SECTION("the reported time follows the clock") {
    clock.advance(std::chrono::milliseconds{1'500});

    const Response later = router.handle(make_request(http::verb::get, "/api/v3/time"));
    CHECK(nlohmann::json::parse(later.body())["serverTime"].get<std::int64_t>() ==
          1'499'827'321'059);
  }

  SECTION("sub-millisecond time is truncated, not rounded") {
    clock.advance(std::chrono::microseconds{999});

    const Response later = router.handle(make_request(http::verb::get, "/api/v3/time"));
    CHECK(nlohmann::json::parse(later.body())["serverTime"].get<std::int64_t>() ==
          1'499'827'319'559);
  }
}

TEST_CASE("the query string is ignored when routing", "[rest][routing]") {
  const VirtualClock clock;
  const Router router{clock};

  CHECK(router.handle(make_request(http::verb::get, "/api/v3/ping?")).result() == http::status::ok);
  CHECK(router.handle(make_request(http::verb::get, "/api/v3/ping?foo=bar")).result() ==
        http::status::ok);
  CHECK(router.handle(make_request(http::verb::get, "/api/v3/time?x=1&y=2")).result() ==
        http::status::ok);
}

TEST_CASE("an unknown path returns 404", "[rest][routing]") {
  const VirtualClock clock;
  const Router router{clock};

  for (const char* target : {"/", "/api/v3", "/api/v3/pin", "/api/v3/ping/", "/api/v3/pingx",
                             "/api/v1/ping", "/sapi/v1/system/status", "/api/v3/exchangeInfo"}) {
    CAPTURE(target);
    const Response response = router.handle(make_request(http::verb::get, target));
    CHECK(response.result() == http::status::not_found);
    CHECK(header(response, http::field::content_type) == "text/html; charset=utf-8");
  }
}

TEST_CASE("a known path with the wrong method returns 405 and says what is allowed",
          "[rest][routing]") {
  const VirtualClock clock;
  const Router router{clock};

  for (const http::verb method : {http::verb::post, http::verb::put, http::verb::delete_}) {
    CAPTURE(http::to_string(method));
    const Response response = router.handle(make_request(method, "/api/v3/ping"));
    CHECK(response.result() == http::status::method_not_allowed);
    CHECK(header(response, http::field::allow) == "GET");
  }
}

TEST_CASE("responses follow the request's keep-alive choice and declare their length",
          "[rest][routing]") {
  const VirtualClock clock;
  const Router router{clock};

  Request request = make_request(http::verb::get, "/api/v3/ping");

  request.keep_alive(true);
  const Response kept = router.handle(request);
  CHECK(kept.keep_alive());
  CHECK(header(kept, http::field::content_length) == "2");

  request.keep_alive(false);
  CHECK_FALSE(router.handle(request).keep_alive());
}
