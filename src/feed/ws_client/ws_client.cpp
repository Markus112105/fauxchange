#include "feed/ws_client/ws_client.hpp"

#include "feed/tls.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/error.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/stream_traits.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/http/field.hpp>
#include <boost/beast/websocket/error.hpp>
#include <boost/beast/websocket/rfc6455.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <boost/beast/websocket/stream.hpp>
#include <boost/system/system_error.hpp>

#include <atomic>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

namespace fauxchange::feed {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace ssl = boost::asio::ssl;
namespace websocket = boost::beast::websocket;
using tcp = asio::ip::tcp;

class WsClient::Impl : public std::enable_shared_from_this<Impl> {
 public:
  Impl(asio::io_context& io, const Clock& clock, WsClientConfig config, WsHandlers handlers)
      : io_(io),
        clock_(clock),
        config_(std::move(config)),
        handlers_(std::move(handlers)),
        tls_(make_tls_client_context(config_.ca_file)),
        retry_timer_(io),
        backoff_(config_.backoff) {}

  void start(std::string target) {
    asio::post(io_, [self = shared_from_this(), target = std::move(target)]() mutable {
      if (self->started_ || self->stopped_) return;
      self->started_ = true;
      self->target_ = std::move(target);
      asio::co_spawn(self->io_, self->run(), asio::detached);
    });
  }

  void switch_target(std::string target) {
    asio::post(io_, [self = shared_from_this(), target = std::move(target)]() mutable {
      if (self->stopped_) return;
      self->target_ = std::move(target);
      self->switching_ = true;
      self->interrupt();
    });
  }

  void reconnect(std::string reason) {
    asio::post(io_, [self = shared_from_this(), reason = std::move(reason)]() mutable {
      if (self->stopped_ || self->stream_ == nullptr) return;
      self->drop_reason_ = std::move(reason);
      self->interrupt();
    });
  }

  void stop() {
    // Set first, from the calling thread, so no handler starts after stop() returns.
    stopped_ = true;
    asio::post(io_, [self = shared_from_this()] { self->interrupt(); });
  }

  [[nodiscard]] std::uint64_t reconnects() const noexcept { return reconnects_; }

 private:
  using Stream = websocket::stream<ssl::stream<beast::tcp_stream>>;

  // Aborts whatever the current attempt is waiting on. Runs on the io_context thread.
  void interrupt() {
    static_cast<void>(retry_timer_.cancel());
    if (resolver_ != nullptr) resolver_->cancel();
    if (stream_ != nullptr) {
      boost::system::error_code ignored;
      static_cast<void>(beast::get_lowest_layer(*stream_).socket().close(ignored));
    }
  }

  [[nodiscard]] bool halted() const noexcept { return stopped_ || switching_; }

  void emit(WsEventKind kind, std::uint64_t id, std::string detail) {
    if (stopped_ || !handlers_.on_event) return;
    handlers_.on_event(WsEvent{kind, id, clock_.now(), std::move(detail)});
  }

  static std::string describe(const boost::system::error_code& error) {
    if (error == beast::error::timeout) return "timed out";
    if (error == websocket::error::closed) return "closed by the server";
    return error.message();
  }

  // The connect-forever loop. One iteration is one connection attempt.
  asio::awaitable<void> run() {
    const auto self = shared_from_this();
    while (!stopped_) {
      const std::uint64_t id = ++connection_id_;
      const std::string target = target_;
      bool connected = false;
      std::string reason;
      const auto began = std::chrono::steady_clock::now();
      try {
        co_await session(target, id, connected);
        reason = "closed";
      } catch (const boost::system::system_error& error) {
        reason = describe(error.code());
      } catch (const std::exception& error) {
        reason = error.what();
      }
      resolver_ = nullptr;
      stream_ = nullptr;
      if (stopped_) break;
      if (!drop_reason_.empty()) {
        // reconnect() closed the socket. Report its reason, not "operation canceled".
        reason = std::move(drop_reason_);
        drop_reason_.clear();
      }

      if (switching_) {
        // A requested change of stream, not a failure.
        switching_ = false;
        if (connected) emit(WsEventKind::Disconnected, id, "switching streams");
        backoff_.reset();
        continue;
      }

      emit(connected ? WsEventKind::Disconnected : WsEventKind::ConnectFailed, id, reason);
      if (connected) {
        backoff_.connection_ended(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - began));
      }
      ++reconnects_;
      retry_timer_.expires_after(backoff_.next());
      boost::system::error_code ignored;
      co_await retry_timer_.async_wait(asio::redirect_error(asio::use_awaitable, ignored));
      if (switching_) {
        switching_ = false;
        backoff_.reset();
      }
    }
  }

  // One connection: connect, handshake, then read until something ends it. Returns or throws
  // when the connection is over.
  asio::awaitable<void> session(const std::string& target, std::uint64_t id, bool& connected) {
    tcp::resolver resolver(io_);
    Stream stream(io_, tls_);
    resolver_ = &resolver;
    stream_ = &stream;

    const auto endpoints = co_await resolver.async_resolve(
        config_.host, std::to_string(config_.port), asio::use_awaitable);
    if (halted()) co_return;

    auto& tcp_layer = beast::get_lowest_layer(stream);
    tcp_layer.expires_after(config_.connect_timeout);
    co_await tcp_layer.async_connect(endpoints, asio::use_awaitable);

    prepare_tls_for_host(stream.next_layer(), config_.host);
    tcp_layer.expires_after(config_.connect_timeout);
    co_await stream.next_layer().async_handshake(ssl::stream_base::client, asio::use_awaitable);

    // From here the WebSocket layer runs its own timers: one for the opening handshake, and
    // an idle timer that pings a silent connection and drops it if nothing comes back.
    tcp_layer.expires_never();
    websocket::stream_base::timeout timeouts{};
    timeouts.handshake_timeout = config_.connect_timeout;
    timeouts.idle_timeout = config_.idle_timeout;
    timeouts.keep_alive_pings = true;
    stream.set_option(timeouts);
    stream.set_option(websocket::stream_base::decorator(
        [agent = config_.user_agent](websocket::request_type& request) {
          request.set(beast::http::field::user_agent, agent);
        }));
    // Beast answers each ping with a pong on its own; this only reports that one arrived.
    stream.control_callback([this, id](websocket::frame_type kind, beast::string_view) {
      if (kind == websocket::frame_type::ping && !halted() && handlers_.on_ping) {
        handlers_.on_ping(id, clock_.now());
      }
    });

    const std::string host_header =
        config_.port == 443 ? config_.host : config_.host + ":" + std::to_string(config_.port);
    websocket::response_type response;
    boost::system::error_code refused;
    co_await stream.async_handshake(response, host_header, target,
                                    asio::redirect_error(asio::use_awaitable, refused));
    if (refused == websocket::error::upgrade_declined) {
      // The server answered with an ordinary HTTP response. Its status is the useful part:
      // 451, for one, is how an exchange refuses a location it does not serve.
      throw std::runtime_error("the server declined the WebSocket upgrade with HTTP " +
                               std::to_string(response.result_int()));
    }
    if (refused) throw boost::system::system_error(refused);
    if (halted()) co_return;
    connected = true;
    emit(WsEventKind::Connected, id, {});

    beast::flat_buffer buffer;
    for (;;) {
      co_await stream.async_read(buffer, asio::use_awaitable);
      const Timestamp received_at = clock_.now();
      if (halted()) co_return;
      if (stream.got_text() && handlers_.on_text) {
        handlers_.on_text(
            id, received_at,
            std::string_view(static_cast<const char*>(buffer.data().data()), buffer.size()));
      }
      buffer.consume(buffer.size());
    }
  }

  asio::io_context& io_;
  const Clock& clock_;
  const WsClientConfig config_;
  const WsHandlers handlers_;
  ssl::context tls_;
  asio::steady_timer retry_timer_;
  Backoff backoff_;

  // Touched only on the io_context thread.
  std::string target_;
  bool started_ = false;
  bool switching_ = false;
  std::string drop_reason_;
  std::uint64_t connection_id_ = 0;
  tcp::resolver* resolver_ = nullptr;
  Stream* stream_ = nullptr;

  // Read from other threads.
  std::atomic<bool> stopped_{false};
  std::atomic<std::uint64_t> reconnects_{0};
};

WsClient::WsClient(asio::io_context& io, const Clock& clock, WsClientConfig config,
                   WsHandlers handlers)
    : impl_(std::make_shared<Impl>(io, clock, std::move(config), std::move(handlers))) {}

WsClient::~WsClient() {
  impl_->stop();
}

void WsClient::start(std::string target) {
  impl_->start(std::move(target));
}

void WsClient::switch_target(std::string target) {
  impl_->switch_target(std::move(target));
}

void WsClient::reconnect(std::string reason) {
  impl_->reconnect(std::move(reason));
}

void WsClient::stop() {
  impl_->stop();
}

std::uint64_t WsClient::reconnects() const noexcept {
  return impl_->reconnects();
}

}  // namespace fauxchange::feed
