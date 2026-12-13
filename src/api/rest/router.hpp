#pragma once

// Maps an HTTP request to a response. No sockets here: the router is a plain function from
// request to response, so every endpoint can be unit-tested without a network.

#include "common/clock.hpp"

#include <boost/beast/http/message.hpp>
#include <boost/beast/http/string_body.hpp>

namespace fauxchange::api::rest {

namespace http = boost::beast::http;

using Request = http::request<http::string_body>;
using Response = http::response<http::string_body>;

class Router {
 public:
  /// `clock` supplies the time reported by GET /api/v3/time. It must outlive the router.
  explicit Router(const Clock& clock) noexcept : clock_(&clock) {}

  /// Routes on method and path. The query string is ignored for routing.
  ///   known path, known method   -> the endpoint's response
  ///   known path, other method   -> 405 with an Allow header
  ///   unknown path               -> 404
  [[nodiscard]] Response handle(const Request& request) const;

 private:
  [[nodiscard]] Response ping(const Request& request) const;
  [[nodiscard]] Response time(const Request& request) const;

  const Clock* clock_;
};

}  // namespace fauxchange::api::rest
