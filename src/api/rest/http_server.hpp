#pragma once

// The HTTP edge: accepts TCP connections, reads requests, and hands each one to the Router.
//
// Everything runs on the io_context it is given. With a single thread calling io.run(),
// requests are handled one at a time, which is what the single-threaded engine needs.

#include "api/rest/router.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>

#include <cstdint>
#include <string>

namespace fauxchange::api::rest {

class HttpServer {
 public:
  /// Binds and listens right away, so a port that is already in use fails here and not
  /// later. `host` must be an IP address such as "127.0.0.1". Port 0 lets the OS choose.
  /// Throws std::runtime_error if the address cannot be used.
  ///
  /// `io` and `router` must outlive the server and every connection it accepted.
  HttpServer(boost::asio::io_context& io, const std::string& host, std::uint16_t port,
             const Router& router);

  HttpServer(const HttpServer&) = delete;
  HttpServer& operator=(const HttpServer&) = delete;

  /// The port actually bound. Differs from the requested port when that was 0.
  [[nodiscard]] std::uint16_t port() const;

  /// Starts accepting connections. Returns immediately; the work happens in io.run().
  void start();

 private:
  boost::asio::awaitable<void> accept_loop();

  boost::asio::ip::tcp::acceptor acceptor_;
  const Router& router_;
};

}  // namespace fauxchange::api::rest
