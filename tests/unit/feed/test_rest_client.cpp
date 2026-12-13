// The REST client against a real HTTPS server on a loopback port. Nothing here touches the
// network.

#include "common/clock.hpp"
#include "feed/rest_client/rest_client.hpp"
#include "feed/support/tls_test_server.hpp"
#include "support/printers.hpp"  // IWYU pragma: keep

#include <boost/asio/io_context.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

using Catch::Matchers::ContainsSubstring;
using fauxchange::Timestamp;
using fauxchange::VirtualClock;
using fauxchange::feed::HttpResult;
using fauxchange::feed::RestClient;
using fauxchange::feed::RestClientConfig;
using fauxchange::feed::test::make_test_certificate;
using fauxchange::feed::test::TestHttpResponse;
using fauxchange::feed::test::TlsTestServer;
using fauxchange::feed::test::unused_port;
using fauxchange::feed::test::wait_until;
namespace asio = boost::asio;

namespace {

constexpr Timestamp kFixedTime = Timestamp::from_micros(1'797'196'460'912'345);
const char* const kDepthTarget = "/api/v3/depth?symbol=BTCUSDT&limit=5";
const char* const kDepthBody =
    R"({"lastUpdateId":1027024,"bids":[["4.00000000","431.00000000"]],"asks":[["4.00000200","12.00000000"]]})";

// Runs one GET on a private io_context thread and waits for its result.
HttpResult get(std::uint16_t port, const std::string& ca_file, const std::string& target,
               std::chrono::seconds timeout = std::chrono::seconds(5),
               std::size_t max_body_bytes = 1024 * 1024) {
  VirtualClock clock{kFixedTime};
  asio::io_context io{1};
  RestClientConfig config;
  config.host = "localhost";
  config.port = port;
  config.ca_file = ca_file;
  config.timeout = timeout;
  config.max_body_bytes = max_body_bytes;
  config.user_agent = "fauxchange-test";
  RestClient client(io, clock, config);

  std::mutex mutex;
  std::optional<HttpResult> result;
  client.async_get(target, [&](HttpResult value) {
    const std::lock_guard lock(mutex);
    result = std::move(value);
  });
  std::thread thread([&] { io.run(); });
  const bool finished = wait_until(
      [&] {
        const std::lock_guard lock(mutex);
        return result.has_value();
      },
      std::chrono::seconds(15));
  io.stop();
  thread.join();
  REQUIRE(finished);
  return *result;
}

}  // namespace

TEST_CASE("rest client: GET returns the status and body", "[rest_client]") {
  TlsTestServer server(
      [](const std::string&) { return TestHttpResponse{200, kDepthBody, {}, {}}; });

  const HttpResult result = get(server.port(), server.ca_file(), kDepthTarget);

  CHECK(result.ok());
  CHECK(result.status == 200);
  CHECK(result.body == kDepthBody);
  CHECK(result.error.empty());
  CHECK_FALSE(result.retry_after.has_value());
  CHECK(result.received_at == kFixedTime);

  const auto requests = server.requests();
  REQUIRE(requests.size() == 1);
  CHECK(requests[0].target == kDepthTarget);
  CHECK(requests[0].user_agent == "fauxchange-test");
}

TEST_CASE("rest client: an error status is a response, not a transport failure", "[rest_client]") {
  // The body is what api.binance.com answered from a blocked location on 2026-12-13.
  const std::string body = R"({"code":0,"msg":"Service unavailable from a restricted location"})";
  TlsTestServer server([&](const std::string&) { return TestHttpResponse{451, body, {}, {}}; });

  const HttpResult result = get(server.port(), server.ca_file(), kDepthTarget);

  CHECK_FALSE(result.ok());
  CHECK(result.status == 451);
  CHECK(result.body == body);
  CHECK(result.error.empty());
}

TEST_CASE("rest client: Retry-After is reported for rate-limit responses", "[rest_client]") {
  TlsTestServer server([](const std::string&) {
    return TestHttpResponse{
        429, R"({"code":-1003,"msg":"Too many requests."})", {{"Retry-After", "7"}}, {}};
  });

  const HttpResult result = get(server.port(), server.ca_file(), kDepthTarget);

  CHECK(result.status == 429);
  REQUIRE(result.retry_after.has_value());
  CHECK(*result.retry_after == std::chrono::seconds(7));
}

TEST_CASE("rest client: refuses a server whose certificate it does not trust", "[rest_client]") {
  TlsTestServer server(
      [](const std::string&) { return TestHttpResponse{200, kDepthBody, {}, {}}; });
  TlsTestServer other([](const std::string&) { return TestHttpResponse{}; });

  const HttpResult result = get(server.port(), other.ca_file(), kDepthTarget);

  CHECK_FALSE(result.ok());
  CHECK(result.status == 0);
  CHECK_FALSE(result.error.empty());
  CHECK(result.body.empty());
  CHECK(server.requests().empty());  // the request was never sent
}

TEST_CASE("rest client: refuses a certificate issued for another host name", "[rest_client]") {
  // The certificate is trusted (it is the CA file the client is given), and it is valid. It
  // is for a different host, which is what a misdirected connection looks like.
  TlsTestServer server([](const std::string&) { return TestHttpResponse{200, kDepthBody, {}, {}}; },
                       make_test_certificate("DNS:elsewhere.test"));

  const HttpResult result = get(server.port(), server.ca_file(), kDepthTarget);

  CHECK_FALSE(result.ok());
  CHECK(result.status == 0);
  CHECK_FALSE(result.error.empty());
  CHECK(server.requests().empty());  // the request was never sent
}

TEST_CASE("rest client: reports a refused connection", "[rest_client]") {
  TlsTestServer certificate_source([](const std::string&) { return TestHttpResponse{}; });

  const HttpResult result = get(unused_port(), certificate_source.ca_file(), kDepthTarget);

  CHECK(result.status == 0);
  CHECK_FALSE(result.error.empty());
  // A failure is stamped like an answer. The feed schedules its retry from this time, so a
  // zero here would make every retry look overdue.
  CHECK(result.received_at == kFixedTime);
}

TEST_CASE("rest client: gives up when the server is too slow", "[rest_client]") {
  TlsTestServer server([](const std::string&) {
    return TestHttpResponse{200, kDepthBody, {}, std::chrono::seconds(4)};
  });

  const auto began = std::chrono::steady_clock::now();
  const HttpResult result =
      get(server.port(), server.ca_file(), kDepthTarget, std::chrono::seconds(1));
  const auto took = std::chrono::steady_clock::now() - began;

  CHECK(result.status == 0);
  CHECK_THAT(result.error, ContainsSubstring("timed out"));
  CHECK(took < std::chrono::seconds(3));
}

TEST_CASE("rest client: rejects a body over the size limit", "[rest_client]") {
  TlsTestServer server(
      [](const std::string&) { return TestHttpResponse{200, std::string(5000, 'x'), {}, {}}; });

  const HttpResult result =
      get(server.port(), server.ca_file(), kDepthTarget, std::chrono::seconds(5), 1000);

  CHECK(result.status == 0);
  CHECK_THAT(result.error, ContainsSubstring("larger than 1000 bytes"));
  CHECK(result.body.empty());
}
