#pragma once

// Maps an HTTP request to a response. No sockets here: the router is a plain function from
// request to response, so every endpoint can be unit-tested without a network.

#include "common/clock.hpp"

#include <boost/beast/http/message.hpp>
#include <boost/beast/http/string_body.hpp>

namespace fauxchange::api {
struct Books;  // api/books.hpp
}  // namespace fauxchange::api

namespace fauxchange::api::rest {

namespace http = boost::beast::http;

using Request = http::request<http::string_body>;
using Response = http::response<http::string_body>;

class Router {
 public:
  /// `clock` supplies the time reported by GET /api/v3/time. It must outlive the router.
  /// A router built this way knows no symbol and holds no book.
  explicit Router(const Clock& clock) noexcept : clock_(&clock) {}

  /// As above, and `books` is what GET /api/v3/depth answers from: the configured symbols
  /// and their order books (api/books.hpp). It must outlive the router. The router only
  /// reads it.
  Router(const Clock& clock, const Books& books) noexcept : clock_(&clock), books_(&books) {}

  /// Routes on method and path. The query string is ignored for routing.
  ///   known path, known method   -> the endpoint's response
  ///   known path, other method   -> 405 with an Allow header
  ///   unknown path               -> 404
  [[nodiscard]] Response handle(const Request& request) const;

 private:
  [[nodiscard]] Response ping(const Request& request) const;
  [[nodiscard]] Response time(const Request& request) const;
  [[nodiscard]] Response depth(const Request& request) const;

  const Clock* clock_;
  const Books* books_ = nullptr;
};

}  // namespace fauxchange::api::rest
