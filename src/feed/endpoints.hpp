#pragma once

// Where the feed connects, and the request targets it uses.
//
// The scheme, host and port always come from configuration. The paths and stream names
// below are the Binance-compatible ones; their sources are cited in endpoints.cpp.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange::feed {

/// A parsed base URL such as `wss://stream.binance.us:9443`.
struct Url {
  std::string scheme;  // "https" or "wss"
  std::string host;    // lower case
  std::uint16_t port = 443;
  /// Path prefix without a trailing slash: empty, or something like "/v1".
  std::string path;

  friend bool operator==(const Url&, const Url&) = default;
};

struct UrlParse {
  Url url;
  /// Empty on success, otherwise what is wrong with the text.
  std::string error;

  [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};

/// Parses a base URL. Only `https://` and `wss://` are accepted: the feed clients always use
/// TLS. The port defaults to 443. Query strings, fragments and user info are rejected.
[[nodiscard]] UrlParse parse_base_url(std::string_view text);

/// `btcusdt@depth@100ms`, or `btcusdt@depth` for the one-second stream. `update_ms` must be
/// 100 or 1000.
[[nodiscard]] std::string depth_stream_name(std::string_view symbol, int update_ms);

/// `btcusdt@trade`.
[[nodiscard]] std::string trade_stream_name(std::string_view symbol);

/// The request target for a combined stream: `<prefix>/stream?streams=<a>/<b>`.
[[nodiscard]] std::string combined_stream_target(const Url& ws_base,
                                                 const std::vector<std::string>& stream_names);

/// The request target for a depth snapshot:
/// `<prefix>/api/v3/depth?symbol=<SYMBOL>&limit=<limit>`.
[[nodiscard]] std::string depth_snapshot_target(const Url& rest_base, std::string_view symbol,
                                                std::size_t limit);

}  // namespace fauxchange::feed
