#pragma once

// HTTPS GET, used for depth snapshots.
//
// Each request opens its own connection, sends one GET, reads the response and closes. That
// is slower than keeping a connection open, and simpler: snapshots are fetched seconds
// apart, and a fresh connection cannot inherit a half-broken one.
//
// Threading: requests run on the io_context the client is given, and the completion handler
// runs on the thread that runs it. async_get() may be called from any thread.

#include "common/clock.hpp"

#include <boost/asio/io_context.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace fauxchange::feed {

struct RestClientConfig {
  std::string host;
  std::uint16_t port = 443;
  /// PEM file of trusted certificate authorities. Empty means the system trust store.
  std::string ca_file;
  /// One deadline for the whole request: name lookup, connect, TLS handshake, send, receive.
  std::chrono::seconds timeout{10};
  /// A response body larger than this is an error.
  std::size_t max_body_bytes = std::size_t{16} * 1024 * 1024;
  std::string user_agent = "fauxchange-feed";
};

struct HttpResult {
  /// The HTTP status code, or 0 when no response arrived (see `error`).
  int status = 0;
  std::string body;
  /// A transport failure: could not connect, TLS verification failed, timed out, and so on.
  /// Empty whenever a response arrived, whatever its status.
  std::string error;
  /// The Retry-After header, in seconds, when the server sent one. The exchange sends it with
  /// 429 and 418 responses to say how long to stay away.
  std::optional<std::chrono::seconds> retry_after;
  /// When the response was fully received.
  Timestamp received_at;

  [[nodiscard]] bool ok() const noexcept { return error.empty() && status == 200; }
};

class RestClient {
 public:
  /// Throws std::runtime_error if the trust store cannot be loaded. `io` and `clock` must
  /// outlive the client and every request still in flight.
  RestClient(boost::asio::io_context& io, const Clock& clock, RestClientConfig config);

  /// Starts `GET <target>` and returns immediately. `done` is called exactly once, on the
  /// io_context thread, unless the io_context is stopped first.
  void async_get(std::string target, std::function<void(HttpResult)> done);

 private:
  struct State;
  std::shared_ptr<State> state_;
};

}  // namespace fauxchange::feed
