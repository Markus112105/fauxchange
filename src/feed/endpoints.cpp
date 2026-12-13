#include "feed/endpoints.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <stdexcept>
#include <system_error>

// Sources, checked 2026-12-13 against https://docs.binance.us (latest changelog entry
// 2026-12-08):
//
//   "WebSocket Information":          "Combined streams are accessed at
//                                      /stream?streams=<streamName1>/<streamName2>/<streamName3>"
//                                     "All symbols for streams are in lowercase"
//   "Order Book Depth Diff Stream":   "Stream Name: <symbol>@depth OR <symbol>@depth@100ms"
//                                     "Update Speed: 1000ms or 100ms"
//   "Trade Data Stream":              "Stream Name: <symbol>@trade"
//   "Get Order Book Depth":           "GET /api/v3/depth", parameters symbol and limit
//
// Each of these was also exercised against the live service on the same day.

namespace fauxchange::feed {

namespace {

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

bool is_host_char(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '.' || c == '-';
}

}  // namespace

UrlParse parse_base_url(std::string_view text) {
  UrlParse result;
  const auto fail = [&result](std::string message) {
    result.error = std::move(message);
    return result;
  };

  const std::size_t scheme_end = text.find("://");
  if (scheme_end == std::string_view::npos)
    return fail("missing scheme (expected https:// or wss://)");
  result.url.scheme = lower(text.substr(0, scheme_end));
  if (result.url.scheme != "https" && result.url.scheme != "wss") {
    return fail("unsupported scheme \"" + result.url.scheme +
                "\": the feed clients use TLS only (https:// or wss://)");
  }

  std::string_view rest = text.substr(scheme_end + 3);
  if (rest.find_first_of("?#@") != std::string_view::npos) {
    return fail("a base URL must not contain a query string, a fragment or user info");
  }

  const std::size_t path_start = rest.find('/');
  std::string_view authority = rest.substr(0, path_start);
  std::string_view path = path_start == std::string_view::npos ? "" : rest.substr(path_start);

  std::string_view host = authority;
  if (const std::size_t colon = authority.rfind(':'); colon != std::string_view::npos) {
    host = authority.substr(0, colon);
    const std::string_view port_text = authority.substr(colon + 1);
    unsigned port = 0;
    const auto [end, error] =
        std::from_chars(port_text.data(), port_text.data() + port_text.size(), port);
    if (error != std::errc{} || end != port_text.data() + port_text.size() || port == 0 ||
        port > 65535) {
      return fail("invalid port \"" + std::string(port_text) + "\"");
    }
    result.url.port = static_cast<std::uint16_t>(port);
  }
  if (host.empty() || !std::all_of(host.begin(), host.end(), is_host_char)) {
    return fail("invalid host \"" + std::string(host) + "\"");
  }
  result.url.host = lower(host);

  while (!path.empty() && path.back() == '/')
    path.remove_suffix(1);
  result.url.path = std::string(path);
  return result;
}

std::string depth_stream_name(std::string_view symbol, int update_ms) {
  if (update_ms == 100) return lower(symbol) + "@depth@100ms";
  if (update_ms == 1000) return lower(symbol) + "@depth";
  throw std::invalid_argument("depth stream update speed must be 100 or 1000 ms");
}

std::string trade_stream_name(std::string_view symbol) {
  return lower(symbol) + "@trade";
}

std::string combined_stream_target(const Url& ws_base,
                                   const std::vector<std::string>& stream_names) {
  std::string target = ws_base.path + "/stream?streams=";
  for (std::size_t i = 0; i < stream_names.size(); ++i) {
    if (i > 0) target += '/';
    target += stream_names[i];
  }
  return target;
}

std::string depth_snapshot_target(const Url& rest_base, std::string_view symbol,
                                  std::size_t limit) {
  return rest_base.path + "/api/v3/depth?symbol=" + std::string(symbol) +
         "&limit=" + std::to_string(limit);
}

}  // namespace fauxchange::feed
