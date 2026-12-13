#pragma once

// A TLS WebSocket client that stays connected.
//
// It connects, delivers every text frame to a handler, answers the server's pings, and
// reconnects with exponential backoff when the connection ends for any reason. It knows
// nothing about market data: frames are handed over as text, stamped with the time they
// were received.
//
// Threading: the client does all its work on the io_context it is given, and every handler
// runs on the thread that runs that io_context. start(), switch_target(), reconnect() and
// stop() may be called from any thread. Handlers must be quick and must not touch the book; they
// are expected to parse and enqueue (see docs/DESIGN.md, "Feed").

#include "common/clock.hpp"
#include "feed/rate_meter.hpp"

#include <boost/asio/io_context.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace fauxchange::feed {

struct WsClientConfig {
  std::string host;
  std::uint16_t port = 443;
  /// PEM file of trusted certificate authorities. Empty means the system trust store.
  std::string ca_file;
  BackoffPolicy backoff;
  /// Limit for each of: TCP connect, TLS handshake, WebSocket handshake.
  std::chrono::seconds connect_timeout{15};
  /// A connection with no incoming frame of any kind for this long is treated as dead. Half
  /// way there the client sends a ping of its own to provoke an answer.
  std::chrono::seconds idle_timeout{60};
  std::string user_agent = "fauxchange-feed";
};

enum class WsEventKind {
  /// The WebSocket handshake completed.
  Connected,
  /// An established connection ended.
  Disconnected,
  /// A connection attempt failed before the WebSocket handshake completed.
  ConnectFailed,
};

struct WsEvent {
  WsEventKind kind = WsEventKind::Connected;
  /// Numbers connection attempts from 1. Frames carry the same number, so a consumer can
  /// tell which connection a queued frame came from.
  std::uint64_t connection_id = 0;
  Timestamp at;
  /// Why, for Disconnected and ConnectFailed.
  std::string detail;
};

struct WsHandlers {
  std::function<void(const WsEvent&)> on_event;
  /// One text frame. `text` is only valid during the call.
  std::function<void(std::uint64_t connection_id, Timestamp received_at, std::string_view text)>
      on_text;
  /// The server sent a ping. The pong has already been queued by the time this runs.
  std::function<void(std::uint64_t connection_id, Timestamp received_at)> on_ping;
};

class WsClient {
 public:
  /// Throws std::runtime_error if the trust store cannot be loaded. `io` and `clock` must
  /// outlive the client.
  WsClient(boost::asio::io_context& io, const Clock& clock, WsClientConfig config,
           WsHandlers handlers);
  ~WsClient();

  WsClient(const WsClient&) = delete;
  WsClient& operator=(const WsClient&) = delete;

  /// Starts connecting to `target` (a path and query, such as `/stream?streams=...`) and
  /// keeps the connection up until stop(). Returns immediately. A second call is ignored.
  void start(std::string target);

  /// Drops the current connection and connects to a different target right away, without
  /// backoff and without counting a reconnect.
  void switch_target(std::string target);

  /// Drops the current connection as if it had failed: Disconnected is reported with
  /// `reason`, the reconnect is counted, and the usual backoff applies. Does nothing when
  /// there is no connection or attempt under way. For a caller that has decided, by its own
  /// means, that the connection is no good.
  void reconnect(std::string reason);

  /// Closes the connection and stops reconnecting. No handler is started after this returns,
  /// though one that is already running on the io_context thread finishes. Stop or join that
  /// thread before destroying anything the handlers use.
  void stop();

  /// Unplanned reconnect attempts so far: every time the client had to connect again after a
  /// failure or a dropped connection.
  [[nodiscard]] std::uint64_t reconnects() const noexcept;

 private:
  class Impl;
  std::shared_ptr<Impl> impl_;
};

}  // namespace fauxchange::feed
