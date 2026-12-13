// The WebSocket client against a real TLS WebSocket server on a loopback port.
//
// Nothing here touches the network: the server is tests/unit/feed/support/tls_test_server,
// with a certificate made for the test.

#include "common/clock.hpp"
#include "feed/support/tls_test_server.hpp"
#include "feed/ws_client/ws_client.hpp"
#include "support/printers.hpp"  // IWYU pragma: keep

#include <boost/asio/io_context.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/websocket/rfc6455.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using fauxchange::Timestamp;
using fauxchange::VirtualClock;
using fauxchange::feed::WsClient;
using fauxchange::feed::WsClientConfig;
using fauxchange::feed::WsEvent;
using fauxchange::feed::WsEventKind;
using fauxchange::feed::WsHandlers;
using fauxchange::feed::test::make_test_certificate;
using fauxchange::feed::test::TestHttpResponse;
using fauxchange::feed::test::TlsTestServer;
using fauxchange::feed::test::unused_port;
using fauxchange::feed::test::wait_until;
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace websocket = boost::beast::websocket;

namespace {

constexpr Timestamp kFixedTime = Timestamp::from_micros(1'797'196'460'042'123);

struct Frame {
  std::uint64_t connection_id;
  Timestamp received_at;
  std::string text;
};

// Keeps the server side of a connection open until the client goes away.
asio::awaitable<void> hold_open(TlsTestServer::WsStream& stream) {
  beast::flat_buffer buffer;
  for (;;)
    co_await stream.async_read(buffer, asio::use_awaitable);
}

// A client on its own io_context thread that records everything it is told.
class RecordingClient {
 public:
  RecordingClient(std::uint16_t port, const std::string& ca_file)
      : client_(io_, clock_, config(port, ca_file), handlers()) {
    thread_ = std::thread([this] {
      const auto keep_running = asio::make_work_guard(io_);
      io_.run();
    });
  }

  ~RecordingClient() {
    client_.stop();
    io_.stop();
    thread_.join();
  }

  WsClient& client() { return client_; }

  std::vector<Frame> frames() const {
    const std::lock_guard lock(mutex_);
    return frames_;
  }
  std::vector<WsEvent> events() const {
    const std::lock_guard lock(mutex_);
    return events_;
  }
  std::size_t count(WsEventKind kind) const {
    const std::lock_guard lock(mutex_);
    std::size_t n = 0;
    for (const WsEvent& event : events_)
      n += event.kind == kind ? 1 : 0;
    return n;
  }
  bool has_text(const std::string& text) const {
    const std::lock_guard lock(mutex_);
    for (const Frame& frame : frames_) {
      if (frame.text == text) return true;
    }
    return false;
  }
  int pings() const { return pings_; }

 private:
  static WsClientConfig config(std::uint16_t port, const std::string& ca_file) {
    WsClientConfig config;
    config.host = "localhost";
    config.port = port;
    config.ca_file = ca_file;
    config.backoff.initial = std::chrono::milliseconds(10);
    config.backoff.max = std::chrono::milliseconds(50);
    config.connect_timeout = std::chrono::seconds(5);
    config.user_agent = "fauxchange-test";
    return config;
  }

  WsHandlers handlers() {
    WsHandlers handlers;
    handlers.on_event = [this](const WsEvent& event) {
      const std::lock_guard lock(mutex_);
      events_.push_back(event);
    };
    handlers.on_text = [this](std::uint64_t id, Timestamp at, std::string_view text) {
      const std::lock_guard lock(mutex_);
      frames_.push_back(Frame{id, at, std::string(text)});
    };
    handlers.on_ping = [this](std::uint64_t, Timestamp) { ++pings_; };
    return handlers;
  }

  VirtualClock clock_{kFixedTime};
  asio::io_context io_{1};
  mutable std::mutex mutex_;
  std::vector<Frame> frames_;
  std::vector<WsEvent> events_;
  std::atomic<int> pings_{0};
  WsClient client_;
  std::thread thread_;
};

}  // namespace

TEST_CASE("ws client: delivers text frames in order, stamped by the injected clock",
          "[ws_client]") {
  TlsTestServer server([](TlsTestServer::WsStream& stream, const std::string&,
                          std::size_t) -> asio::awaitable<void> {
    for (const char* text : {"first", "second", "third"}) {
      co_await stream.async_write(asio::buffer(std::string(text)), asio::use_awaitable);
    }
    co_await hold_open(stream);
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/stream?streams=btcusdt@depth@100ms/btcusdt@trade");
  REQUIRE(wait_until([&] { return recorder.frames().size() == 3; }));

  const auto frames = recorder.frames();
  CHECK(frames[0].text == "first");
  CHECK(frames[1].text == "second");
  CHECK(frames[2].text == "third");
  for (const Frame& frame : frames) {
    CHECK(frame.connection_id == 1);
    CHECK(frame.received_at == kFixedTime);
  }

  const auto events = recorder.events();
  REQUIRE(events.size() == 1);
  CHECK(events[0].kind == WsEventKind::Connected);
  CHECK(events[0].connection_id == 1);
  CHECK(recorder.client().reconnects() == 0);

  const auto requests = server.requests();
  REQUIRE(requests.size() == 1);
  CHECK(requests[0].target == "/stream?streams=btcusdt@depth@100ms/btcusdt@trade");
  CHECK(requests[0].user_agent == "fauxchange-test");
}

TEST_CASE("ws client: refuses a server whose certificate it does not trust", "[ws_client]") {
  std::atomic<bool> script_ran{false};
  TlsTestServer server([&](TlsTestServer::WsStream& stream, const std::string&,
                           std::size_t) -> asio::awaitable<void> {
    script_ran = true;
    co_await hold_open(stream);
  });
  // Trust a different certificate from the one the server presents.
  TlsTestServer other([](TlsTestServer::WsStream& stream, const std::string&,
                         std::size_t) -> asio::awaitable<void> { co_await hold_open(stream); });
  RecordingClient recorder(server.port(), other.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.count(WsEventKind::ConnectFailed) >= 2; }));

  CHECK(recorder.count(WsEventKind::Connected) == 0);
  CHECK(recorder.frames().empty());
  CHECK_FALSE(script_ran);
  CHECK_FALSE(recorder.events().front().detail.empty());
}

TEST_CASE("ws client: refuses a certificate issued for another host name", "[ws_client]") {
  std::atomic<bool> script_ran{false};
  // Trusted and valid, but for a different host than the one the client connects to.
  TlsTestServer server(
      [&](TlsTestServer::WsStream& stream, const std::string&,
          std::size_t) -> asio::awaitable<void> {
        script_ran = true;
        co_await hold_open(stream);
      },
      make_test_certificate("DNS:elsewhere.test"));
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.count(WsEventKind::ConnectFailed) >= 1; }));

  CHECK(recorder.count(WsEventKind::Connected) == 0);
  CHECK_FALSE(script_ran);
  CHECK(server.requests().empty());  // the upgrade request was never sent
}

TEST_CASE("ws client: says which HTTP status declined the upgrade", "[ws_client]") {
  // An ordinary HTTP answer where a WebSocket upgrade was asked for. 451 is the status an
  // exchange uses for a location it does not serve; the user needs to see that number.
  TlsTestServer server([](const std::string&) {
    return TestHttpResponse{451, R"({"code":0,"msg":"unavailable"})", {}, {}};
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.count(WsEventKind::ConnectFailed) >= 1; }));

  CHECK(recorder.count(WsEventKind::Connected) == 0);
  CHECK(recorder.events().front().detail ==
        "the server declined the WebSocket upgrade with HTTP 451");
}

TEST_CASE("ws client: reconnects after the server drops the connection", "[ws_client]") {
  TlsTestServer server([](TlsTestServer::WsStream& stream, const std::string&,
                          std::size_t connection) -> asio::awaitable<void> {
    if (connection == 1) {
      co_await stream.async_write(asio::buffer(std::string("from the first connection")),
                                  asio::use_awaitable);
      co_return;  // returning drops the connection without a close handshake
    }
    co_await stream.async_write(asio::buffer(std::string("from the second connection")),
                                asio::use_awaitable);
    co_await hold_open(stream);
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.has_text("from the second connection"); }));

  const auto events = recorder.events();
  REQUIRE(events.size() == 3);
  CHECK(events[0].kind == WsEventKind::Connected);
  CHECK(events[0].connection_id == 1);
  CHECK(events[1].kind == WsEventKind::Disconnected);
  CHECK(events[1].connection_id == 1);
  CHECK_FALSE(events[1].detail.empty());
  CHECK(events[2].kind == WsEventKind::Connected);
  CHECK(events[2].connection_id == 2);

  // Frames carry the number of the connection they arrived on.
  const auto frames = recorder.frames();
  REQUIRE(frames.size() == 2);
  CHECK(frames[0].connection_id == 1);
  CHECK(frames[1].connection_id == 2);
  CHECK(recorder.client().reconnects() == 1);
}

TEST_CASE("ws client: keeps trying while nothing is listening", "[ws_client]") {
  TlsTestServer certificate_source(
      [](TlsTestServer::WsStream& stream, const std::string&,
         std::size_t) -> asio::awaitable<void> { co_await hold_open(stream); });
  RecordingClient recorder(unused_port(), certificate_source.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.count(WsEventKind::ConnectFailed) >= 3; }));

  CHECK(recorder.count(WsEventKind::Connected) == 0);
  CHECK(recorder.client().reconnects() >= 3);
  // Each attempt gets its own number.
  const auto events = recorder.events();
  CHECK(events[0].connection_id == 1);
  CHECK(events[1].connection_id == 2);
}

TEST_CASE("ws client: answers a server ping with a pong", "[ws_client]") {
  std::atomic<bool> pong_seen{false};
  TlsTestServer server([&](TlsTestServer::WsStream& stream, const std::string&,
                           std::size_t) -> asio::awaitable<void> {
    stream.control_callback([&](websocket::frame_type kind, beast::string_view payload) {
      if (kind == websocket::frame_type::pong && payload == "are you there") pong_seen = true;
    });
    co_await stream.async_ping("are you there", asio::use_awaitable);
    co_await hold_open(stream);  // control frames are only processed while reading
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/ws/btcusdt@depth");

  REQUIRE(wait_until([&] { return pong_seen.load(); }));
  CHECK(wait_until([&] { return recorder.pings() == 1; }));
}

TEST_CASE("ws client: switch_target moves to another stream without counting a reconnect",
          "[ws_client]") {
  // The server answers every connection with the target it was asked for.
  TlsTestServer server([](TlsTestServer::WsStream& stream, const std::string& target,
                          std::size_t) -> asio::awaitable<void> {
    co_await stream.async_write(asio::buffer(target), asio::use_awaitable);
    co_await hold_open(stream);
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/stream?streams=btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.has_text("/stream?streams=btcusdt@depth"); }));

  recorder.client().switch_target("/stream?streams=ethusdt@depth");
  REQUIRE(wait_until([&] { return recorder.has_text("/stream?streams=ethusdt@depth"); }));

  CHECK(recorder.client().reconnects() == 0);
  CHECK(recorder.count(WsEventKind::Connected) == 2);
  CHECK(recorder.count(WsEventKind::ConnectFailed) == 0);
  // The frames from the two streams carry different connection numbers.
  const auto frames = recorder.frames();
  REQUIRE(frames.size() == 2);
  CHECK(frames[0].connection_id != frames[1].connection_id);
}

TEST_CASE("ws client: reconnect drops the connection and counts a reconnect", "[ws_client]") {
  TlsTestServer server([](TlsTestServer::WsStream& stream, const std::string&,
                          std::size_t connection) -> asio::awaitable<void> {
    co_await stream.async_write(asio::buffer("connection " + std::to_string(connection)),
                                asio::use_awaitable);
    co_await hold_open(stream);
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.has_text("connection 1"); }));

  recorder.client().reconnect("stream stalled");
  REQUIRE(wait_until([&] { return recorder.has_text("connection 2"); }));

  const auto events = recorder.events();
  REQUIRE(events.size() == 3);
  CHECK(events[0].kind == WsEventKind::Connected);
  CHECK(events[1].kind == WsEventKind::Disconnected);
  CHECK(events[1].detail == "stream stalled");  // the caller's reason, not a socket error
  CHECK(events[2].kind == WsEventKind::Connected);
  CHECK(recorder.client().reconnects() == 1);
}

TEST_CASE("ws client: stop closes the connection and reports nothing further", "[ws_client]") {
  std::atomic<bool> server_saw_close{false};
  TlsTestServer server([&](TlsTestServer::WsStream& stream, const std::string&,
                           std::size_t) -> asio::awaitable<void> {
    try {
      co_await hold_open(stream);
    } catch (const std::exception&) {
      server_saw_close = true;
    }
  });
  RecordingClient recorder(server.port(), server.ca_file());

  recorder.client().start("/ws/btcusdt@depth");
  REQUIRE(wait_until([&] { return recorder.count(WsEventKind::Connected) == 1; }));

  recorder.client().stop();

  REQUIRE(wait_until([&] { return server_saw_close.load(); }));
  // Give a stray reconnect or event a moment to show up, then check that none did.
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK(recorder.events().size() == 1);
  CHECK(server.requests().size() == 1);
}
