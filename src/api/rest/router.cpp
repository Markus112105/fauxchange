#include "api/rest/router.hpp"

#include "api/books.hpp"
#include "api/rest/depth.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fauxchange::api::rest {

namespace {

// Observed on the real API (data-api.binance.vision, 2026-12-13): JSON responses carry
// exactly this Content-Type.
constexpr const char* kJsonContentType = "application/json;charset=UTF-8";
constexpr const char* kHtmlContentType = "text/html; charset=utf-8";

enum class Endpoint { Ping, Time, Depth };

struct Route {
  http::verb method;
  std::string_view path;
  Endpoint endpoint;
};

// Every REST endpoint the server implements. Paths and methods are taken from Binance's
// rest-api.md ("Test connectivity", "Check server time", "Order book"); the status of each
// planned endpoint is tracked in docs/COMPATIBILITY.md.
constexpr std::array kRoutes{
    Route{http::verb::get, "/api/v3/ping", Endpoint::Ping},
    Route{http::verb::get, "/api/v3/time", Endpoint::Time},
    Route{http::verb::get, "/api/v3/depth", Endpoint::Depth},
};

// The error responses of GET /api/v3/depth. Codes and message texts are copied from Binance's
// errors.md. Which request the real API answers with which of them is not documented for
// this endpoint, so every one is UNVERIFIED; the numbers are those of
// tickets/0001-depth/design.md, section 10, and of docs/COMPATIBILITY.md, "Unverified".
//
// Where errors.md gives a code a second message with a placeholder for the parameter's name,
// that one is sent with the name filled in, as the docs' changelog shows it for -1102. No
// message contains anything taken from the request.
struct ApiError {
  int code;
  std::string_view message;
};

// UNVERIFIED (U-15): -1101 TOO_MANY_PARAMETERS for a parameter that is sent twice.
constexpr ApiError kDuplicateParameter{-1101, "Duplicate values for a parameter detected."};
// UNVERIFIED (U-8): -1102 MANDATORY_PARAM_EMPTY_OR_MALFORMED, with this message, when `symbol`
// is not sent, and the same when it is sent empty.
constexpr ApiError kSymbolMissing{
    -1102, "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed."};
// UNVERIFIED (U-7): -1105 PARAM_EMPTY for a `limit` that is sent with no value.
constexpr ApiError kLimitEmpty{-1105, "Parameter 'limit' was empty."};
// UNVERIFIED (U-6): -1130 INVALID_PARAMETER for a `limit` of zero, a negative number, text,
// or a decimal.
constexpr ApiError kLimitInvalid{-1130, "Data sent for parameter 'limit' is not valid."};
// UNVERIFIED (U-9): -1121 BAD_SYMBOL from this endpoint for a symbol the server does not list.
// UNVERIFIED (U-10): the same answer for a listed symbol in lower case and for a symbol with
// characters other than letters and digits. -1100 ILLEGAL_CHARS is never returned here, and a
// lower-case spelling is never accepted as the symbol.
constexpr ApiError kSymbolUnknown{-1121, "Invalid symbol."};
// UNVERIFIED (U-17): -1112 NO_DEPTH for a configured symbol the server holds no book for. The
// state is fauxchange's own: on the real exchange a listed symbol has a book.
constexpr ApiError kNoBook{-1112, "No orders on book for symbol."};

Response make_response(const Request& request, http::status status, const char* content_type,
                       std::string body) {
  Response response{status, request.version()};
  response.set(http::field::server, "fauxchange");
  response.set(http::field::content_type, content_type);
  response.keep_alive(request.keep_alive());
  response.body() = std::move(body);
  response.prepare_payload();
  return response;
}

std::string html_error_page(std::string_view title) {
  std::string page = "<html>\n<head><title>";
  page += title;
  page += "</title></head>\n<body>\n<center><h1>";
  page += title;
  page += "</h1></center>\n</body>\n</html>\n";
  return page;
}

// UNVERIFIED (U-11): HTTP status 400 for every error code of GET /api/v3/depth. The docs give
// only the general rule that 4XX is used for malformed requests, and pair no code with a
// status.
// UNVERIFIED (U-12): the JSON Content-Type on an error response of this endpoint.
Response api_error(const Request& request, const ApiError& error) {
  return make_response(request, http::status::bad_request, kJsonContentType,
                       error_body(error.code, error.message));
}

// Observed on data-api.binance.vision (2026-12-13): an unknown path gets a 404 with a small
// HTML page from the edge proxy, not a JSON error body. Client libraries already cope with
// that, so fauxchange answers the same way.
// UNVERIFIED for api.binance.com itself, which could not be reached from the development
// machine (HTTP 451).
Response not_found(const Request& request) {
  return make_response(request, http::status::not_found, kHtmlContentType,
                       html_error_page("404 Not Found"));
}

// UNVERIFIED: what Binance returns for a known path with the wrong method. 405 with an Allow
// header is plain HTTP semantics, used until the real behavior is confirmed.
Response method_not_allowed(const Request& request, std::string_view path) {
  std::string allow;
  for (const Route& route : kRoutes) {
    if (route.path != path) continue;
    if (!allow.empty()) allow += ", ";
    const auto name = http::to_string(route.method);
    allow.append(name.data(), name.size());
  }

  Response response = make_response(request, http::status::method_not_allowed, kHtmlContentType,
                                    html_error_page("405 Method Not Allowed"));
  response.set(http::field::allow, allow);
  return response;
}

}  // namespace

Response Router::handle(const Request& request) const {
  const auto target = request.target();
  const std::string_view full{target.data(), target.size()};
  const std::string_view path = full.substr(0, full.find('?'));

  bool path_known = false;
  for (const Route& route : kRoutes) {
    if (route.path != path) continue;
    path_known = true;
    if (route.method != request.method()) continue;

    switch (route.endpoint) {
      case Endpoint::Ping:
        return ping(request);
      case Endpoint::Time:
        return time(request);
      case Endpoint::Depth:
        return depth(request);
    }
  }

  return path_known ? method_not_allowed(request, path) : not_found(request);
}

// GET /api/v3/ping -> {}
Response Router::ping(const Request& request) const {
  return make_response(request, http::status::ok, kJsonContentType, "{}");
}

// GET /api/v3/time -> {"serverTime": <milliseconds since the Unix epoch>}
Response Router::time(const Request& request) const {
  const nlohmann::json body{{"serverTime", clock_->now().to_millis()}};
  return make_response(request, http::status::ok, kJsonContentType, body.dump());
}

// GET /api/v3/depth?symbol=<symbol>[&limit=<n>]
//   -> {"lastUpdateId": <integer>, "bids": [["<price>", "<quantity>"], ...], "asks": [...]}
//
// The first check that fails decides the response, and exactly one error is returned.
// UNVERIFIED (U-13): the docs do not say which error a request that is wrong in more than one
// way gets. The order here: first what the request alone shows, the parameters in the order
// of the docs' parameter table (`symbol`, then `limit`); then what depends on what the server
// holds.
Response Router::depth(const Request& request) const {
  const auto target = request.target();

  // UNVERIFIED (U-14): names are compared byte for byte, so `Symbol` and `LIMIT` are other
  // names. Every name other than `symbol` and `limit` is ignored with its value, however
  // often it occurs. That includes `symbolStatus`, which the docs list for this endpoint and
  // fauxchange does not implement.
  std::size_t symbols_sent = 0;
  std::size_t limits_sent = 0;
  std::string symbol;
  std::string limit_text;
  for (QueryParameter& parameter : parse_query(std::string_view{target.data(), target.size()})) {
    if (parameter.name == "symbol") {
      ++symbols_sent;
      symbol = std::move(parameter.value);
    } else if (parameter.name == "limit") {
      ++limits_sent;
      limit_text = std::move(parameter.value);
    }
  }

  // 1. Neither parameter is sent more than once, counted on the decoded names.
  if (symbols_sent > 1 || limits_sent > 1) return api_error(request, kDuplicateParameter);

  // 2. `symbol` is sent and is not empty.
  if (symbols_sent == 0 || symbol.empty()) return api_error(request, kSymbolMissing);

  // 3 and 4. `limit`, if it is sent, is not empty, is all ASCII digits, and is not zero. A
  // value above the maximum is not an error: it is answered as the maximum.
  std::size_t limit = kDepthDefaultLimit;
  if (limits_sent == 1) {
    const LimitParse parsed = parse_limit(limit_text);
    if (parsed.status == LimitStatus::Empty) return api_error(request, kLimitEmpty);
    if (parsed.status == LimitStatus::Invalid) return api_error(request, kLimitInvalid);
    limit = parsed.value;
  }

  // 5. `symbol` is a configured symbol, byte for byte: nothing is trimmed, no case is folded.
  if (books_ == nullptr ||
      std::find(books_->symbols.begin(), books_->symbols.end(), symbol) == books_->symbols.end()) {
    return api_error(request, kSymbolUnknown);
  }

  // 6. The server holds a book for it, which it does only when its config has `seeded_books`.
  const auto book = books_->books.find(symbol);
  if (book == books_->books.end()) return api_error(request, kNoBook);

  // 7. The levels are written out as OrderBook::depth() returns them: best first on each
  // side, at most `limit` a side. Nothing here sorts, cuts, sums or pads them.
  // UNVERIFIED (U-3): the docs show that order (bids from the highest price down, asks from
  // the lowest up) in an example and state it nowhere.
  // UNVERIFIED (U-12): the JSON Content-Type on a 200 response of this endpoint. The value
  // was observed on live ping and time responses only.
  const engine::DepthSnapshot snapshot = book->second.depth(limit);
  return make_response(request, http::status::ok, kJsonContentType,
                       depth_body(snapshot, books_->last_update_id.value()));
}

}  // namespace fauxchange::api::rest
