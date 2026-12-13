#include "api/rest/router.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace fauxchange::api::rest {

namespace {

// Observed on the real API (data-api.binance.vision, 2026-12-13): JSON responses carry
// exactly this Content-Type.
constexpr const char* kJsonContentType = "application/json;charset=UTF-8";
constexpr const char* kHtmlContentType = "text/html; charset=utf-8";

enum class Endpoint { Ping, Time };

struct Route {
  http::verb method;
  std::string_view path;
  Endpoint endpoint;
};

// Every REST endpoint the server implements. Paths and methods are taken from Binance's
// rest-api.md ("Test connectivity", "Check server time"); the status of each planned
// endpoint is tracked in docs/COMPATIBILITY.md.
constexpr std::array kRoutes{
    Route{http::verb::get, "/api/v3/ping", Endpoint::Ping},
    Route{http::verb::get, "/api/v3/time", Endpoint::Time},
};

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

}  // namespace fauxchange::api::rest
