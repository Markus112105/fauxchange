#include "api/rest/http_server.hpp"

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/http/read.hpp>
#include <boost/beast/http/write.hpp>

#include <chrono>
#include <stdexcept>
#include <utility>

namespace fauxchange::api::rest {

namespace asio = boost::asio;
namespace beast = boost::beast;
using tcp = asio::ip::tcp;

namespace {

// A connection that sends nothing for this long is closed.
constexpr std::chrono::seconds kIdleTimeout{30};
// Pause after an unexpected accept error (for example, out of file descriptors) so the
// accept loop cannot spin.
constexpr std::chrono::milliseconds kAcceptBackoff{50};

// Serves one connection: read a request, write the response, repeat while the client keeps
// the connection alive.
asio::awaitable<void> serve_connection(beast::tcp_stream stream, const Router& router) {
  beast::flat_buffer buffer;
  boost::system::error_code ec;

  for (;;) {
    stream.expires_after(kIdleTimeout);

    Request request;
    co_await http::async_read(stream, buffer, request,
                              asio::redirect_error(asio::use_awaitable, ec));
    // Clean close by the client, idle timeout, or a request that is not valid HTTP.
    if (ec) break;

    const Response response = router.handle(request);
    const bool keep_alive = response.keep_alive();

    co_await http::async_write(stream, response, asio::redirect_error(asio::use_awaitable, ec));
    if (ec || !keep_alive) break;
  }

  stream.socket().shutdown(tcp::socket::shutdown_send, ec);
}

}  // namespace

HttpServer::HttpServer(asio::io_context& io, const std::string& host, std::uint16_t port,
                       const Router& router)
    : acceptor_(io), router_(router) {
  boost::system::error_code ec;

  const asio::ip::address address = asio::ip::make_address(host, ec);
  if (ec) {
    throw std::runtime_error("cannot listen on \"" + host + "\": not an IP address");
  }
  const tcp::endpoint endpoint{address, port};

  const auto fail = [&](const char* step) {
    return std::runtime_error("cannot listen on " + host + ":" + std::to_string(port) + ": " +
                              step + ": " + ec.message());
  };

  acceptor_.open(endpoint.protocol(), ec);
  if (ec) throw fail("open");
  acceptor_.set_option(asio::socket_base::reuse_address(true), ec);
  if (ec) throw fail("set SO_REUSEADDR");
  acceptor_.bind(endpoint, ec);
  if (ec) throw fail("bind");
  acceptor_.listen(asio::socket_base::max_listen_connections, ec);
  if (ec) throw fail("listen");
}

std::uint16_t HttpServer::port() const {
  return acceptor_.local_endpoint().port();
}

void HttpServer::start() {
  asio::co_spawn(acceptor_.get_executor(), accept_loop(), asio::detached);
}

asio::awaitable<void> HttpServer::accept_loop() {
  for (;;) {
    boost::system::error_code ec;
    tcp::socket socket =
        co_await acceptor_.async_accept(asio::redirect_error(asio::use_awaitable, ec));

    if (ec == asio::error::operation_aborted || !acceptor_.is_open()) co_return;
    if (ec) {
      asio::steady_timer backoff{acceptor_.get_executor(), kAcceptBackoff};
      co_await backoff.async_wait(asio::redirect_error(asio::use_awaitable, ec));
      continue;
    }

    asio::co_spawn(acceptor_.get_executor(),
                   serve_connection(beast::tcp_stream(std::move(socket)), router_), asio::detached);
  }
}

}  // namespace fauxchange::api::rest
