#pragma once

// A TLS server on a loopback port, for testing the feed clients against a real TLS
// handshake without touching the network. Each server makes its own self-signed
// certificate at startup; the client under test is pointed at ca_file() to trust it.
//
// The server runs on its own thread. Handlers and scripts run on that thread.

#include <boost/asio/awaitable.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/websocket/ssl.hpp>  // IWYU pragma: keep (teardown for TLS streams)
#include <boost/beast/websocket/stream.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace fauxchange::feed::test {

struct TestCertificate {
  std::string certificate_pem;
  std::string private_key_pem;
};

/// A new self-signed certificate, valid for one day. `alt_names` is its subject alternative
/// name extension in OpenSSL's syntax; the default covers "localhost" and 127.0.0.1.
[[nodiscard]] TestCertificate make_test_certificate(
    const std::string& alt_names = "DNS:localhost,IP:127.0.0.1");

/// A file in the system temp directory holding `contents`, removed on destruction.
class TempFile {
 public:
  explicit TempFile(std::string_view contents);
  ~TempFile();
  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;

  [[nodiscard]] const std::string& path() const noexcept { return path_; }

 private:
  std::string path_;
};

/// Polls `condition` until it is true or `timeout` has passed. Returns whether it became true.
[[nodiscard]] bool wait_until(const std::function<bool()>& condition,
                              std::chrono::milliseconds timeout = std::chrono::seconds(5));

/// A port on 127.0.0.1 that nothing is listening on.
[[nodiscard]] std::uint16_t unused_port();

struct TestHttpResponse {
  int status = 200;
  std::string body;
  std::vector<std::pair<std::string, std::string>> headers;
  /// Wait this long before answering.
  std::chrono::milliseconds delay{0};
};

/// What the server saw of one request: the target, and the User-Agent header.
struct SeenRequest {
  std::string target;
  std::string user_agent;
};

class TlsTestServer {
 public:
  using HttpHandler = std::function<TestHttpResponse(const std::string& target)>;
  using WsStream =
      boost::beast::websocket::stream<boost::asio::ssl::stream<boost::beast::tcp_stream>>;
  /// Runs once per accepted WebSocket connection, after the handshake. `connection` counts
  /// from 1. The connection is dropped when the script returns or throws.
  using WsScript = std::function<boost::asio::awaitable<void>(
      WsStream& stream, const std::string& target, std::size_t connection)>;

  explicit TlsTestServer(HttpHandler handler);
  explicit TlsTestServer(WsScript script);
  /// The same, presenting `certificate` in place of one made for this host.
  TlsTestServer(HttpHandler handler, TestCertificate certificate);
  TlsTestServer(WsScript script, TestCertificate certificate);
  ~TlsTestServer();

  TlsTestServer(const TlsTestServer&) = delete;
  TlsTestServer& operator=(const TlsTestServer&) = delete;

  [[nodiscard]] std::uint16_t port() const noexcept { return port_; }
  /// A PEM file containing this server's certificate.
  [[nodiscard]] const std::string& ca_file() const noexcept { return ca_file_.path(); }
  /// Requests that got as far as being read, oldest first.
  [[nodiscard]] std::vector<SeenRequest> requests() const;

 private:
  TlsTestServer(HttpHandler handler, WsScript script, TestCertificate certificate);

  boost::asio::awaitable<void> accept_loop();
  boost::asio::awaitable<void> http_session(boost::asio::ip::tcp::socket socket);
  boost::asio::awaitable<void> ws_session(boost::asio::ip::tcp::socket socket,
                                          std::size_t connection);
  void remember(SeenRequest request);

  TestCertificate certificate_;
  TempFile ca_file_;
  HttpHandler handler_;
  WsScript script_;
  boost::asio::io_context io_{1};
  boost::asio::ssl::context tls_;
  boost::asio::ip::tcp::acceptor acceptor_;
  std::uint16_t port_ = 0;
  mutable std::mutex mutex_;
  std::vector<SeenRequest> requests_;
  std::thread thread_;
};

}  // namespace fauxchange::feed::test
