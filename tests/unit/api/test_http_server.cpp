// The HTTP server end to end, over a real loopback socket.
//
// test_rest_router.cpp covers what each endpoint returns. These tests cover the part the
// router cannot: accepting connections, reading requests, writing responses, keep-alive.

#include "api/rest/http_server.hpp"
#include "api/rest/router.hpp"
#include "common/clock.hpp"

#include <boost/asio/connect.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/http/read.hpp>
#include <boost/beast/http/write.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>

using fauxchange::Timestamp;
using fauxchange::VirtualClock;
using fauxchange::api::rest::HttpServer;
using fauxchange::api::rest::Request;
using fauxchange::api::rest::Response;
using fauxchange::api::rest::Router;
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = boost::beast::http;
using tcp = asio::ip::tcp;

namespace {

constexpr std::int64_t kFixedTimeMs = 1'499'827'319'559;

// A server on an OS-chosen loopback port, running on its own thread for the test's lifetime.
// The clock is set before the thread starts and never moved, so there is no data race.
class RunningServer {
 public:
  RunningServer() : server_(io_, "127.0.0.1", 0, router_) {
    server_.start();
    thread_ = std::thread([this] { io_.run(); });
  }

  ~RunningServer() {
    io_.stop();
    thread_.join();
  }

  [[nodiscard]] std::uint16_t port() const { return server_.port(); }

 private:
  VirtualClock clock_{Timestamp::from_millis(kFixedTimeMs)};
  Router router_{clock_};
  asio::io_context io_{1};
  HttpServer server_;
  std::thread thread_;
};

// A blocking HTTP client holding one connection.
class Client {
 public:
  explicit Client(std::uint16_t port) : stream_(io_) {
    stream_.connect(tcp::endpoint{asio::ip::make_address("127.0.0.1"), port});
  }

  Response get(const std::string& target, bool keep_alive = true) {
    Request request{http::verb::get, target, /*version=*/11};
    request.set(http::field::host, "127.0.0.1");
    request.keep_alive(keep_alive);
    http::write(stream_, request);

    Response response;
    http::read(stream_, buffer_, response);
    return response;
  }

  // True if the server has closed its side of the connection.
  bool server_closed() {
    Response response;
    boost::system::error_code ec;
    http::read(stream_, buffer_, response, ec);
    return ec == http::error::end_of_stream;
  }

 private:
  asio::io_context io_;
  beast::tcp_stream stream_;
  beast::flat_buffer buffer_;
};

}  // namespace

TEST_CASE("the server answers ping over a socket", "[rest][server][ping]") {
  const RunningServer server;
  Client client{server.port()};

  const Response response = client.get("/api/v3/ping");

  CHECK(response.result() == http::status::ok);
  CHECK(response[http::field::content_type] == "application/json;charset=UTF-8");
  CHECK(response.body() == "{}");
}

TEST_CASE("the server answers time over a socket", "[rest][server][time]") {
  const RunningServer server;
  Client client{server.port()};

  const Response response = client.get("/api/v3/time");

  CHECK(response.result() == http::status::ok);
  const auto json = nlohmann::json::parse(response.body());
  CHECK(json.at("serverTime").get<std::int64_t>() == kFixedTimeMs);
}

TEST_CASE("one connection can carry several requests", "[rest][server]") {
  const RunningServer server;
  Client client{server.port()};

  CHECK(client.get("/api/v3/ping").result() == http::status::ok);
  CHECK(client.get("/api/v3/time").result() == http::status::ok);
  CHECK(client.get("/nope").result() == http::status::not_found);
  // A 404 does not cost the client its connection.
  CHECK(client.get("/api/v3/ping").result() == http::status::ok);
}

TEST_CASE("the server closes the connection when the client asks it to", "[rest][server]") {
  const RunningServer server;
  Client client{server.port()};

  const Response response = client.get("/api/v3/ping", /*keep_alive=*/false);

  CHECK(response.result() == http::status::ok);
  CHECK_FALSE(response.keep_alive());
  CHECK(client.server_closed());
}

TEST_CASE("several clients can be connected at once", "[rest][server]") {
  const RunningServer server;
  Client first{server.port()};
  Client second{server.port()};

  CHECK(first.get("/api/v3/ping").result() == http::status::ok);
  CHECK(second.get("/api/v3/ping").result() == http::status::ok);
  CHECK(first.get("/api/v3/time").result() == http::status::ok);
}

TEST_CASE("a second server cannot bind a port that is in use", "[rest][server]") {
  const RunningServer server;

  const VirtualClock clock;
  const Router router{clock};
  asio::io_context io;
  CHECK_THROWS_AS(HttpServer(io, "127.0.0.1", server.port(), router), std::runtime_error);
}

TEST_CASE("the listen host must be an IP address", "[rest][server]") {
  const VirtualClock clock;
  const Router router{clock};
  asio::io_context io;

  CHECK_THROWS_AS(HttpServer(io, "not an address", 0, router), std::runtime_error);
}
