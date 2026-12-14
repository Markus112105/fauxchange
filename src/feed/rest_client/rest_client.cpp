#include "feed/rest_client/rest_client.hpp"

#include "feed/tls.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core/error.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/stream_traits.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/http/empty_body.hpp>
#include <boost/beast/http/error.hpp>
#include <boost/beast/http/field.hpp>
#include <boost/beast/http/message.hpp>
#include <boost/beast/http/parser.hpp>
#include <boost/beast/http/read.hpp>
#include <boost/beast/http/string_body.hpp>
#include <boost/beast/http/verb.hpp>
#include <boost/beast/http/write.hpp>
#include <boost/system/system_error.hpp>

#include <charconv>
#include <exception>
#include <string_view>
#include <system_error>
#include <utility>

namespace fauxchange::feed {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = boost::beast::http;
namespace ssl = boost::asio::ssl;
using tcp = asio::ip::tcp;

struct RestClient::State {
  State(asio::io_context& io_in, const Clock& clock_in, RestClientConfig config_in)
      : io(io_in),
        clock(clock_in),
        config(std::move(config_in)),
        tls(make_tls_client_context(config.ca_file)) {}

  // The whole request. Never throws: every failure ends up in the result.
  static asio::awaitable<HttpResult> fetch(std::shared_ptr<State> state, std::string target);

  asio::io_context& io;
  const Clock& clock;
  const RestClientConfig config;
  ssl::context tls;
};

namespace {

std::optional<std::chrono::seconds> parse_retry_after(std::string_view text) {
  // The exchange sends a whole number of seconds. The HTTP-date form is not handled.
  long seconds = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), seconds);
  if (error != std::errc{} || end != text.data() + text.size() || seconds < 0) return std::nullopt;
  return std::chrono::seconds(seconds);
}

std::string describe(const boost::system::error_code& error, const RestClientConfig& config) {
  if (error == beast::error::timeout) {
    return "timed out after " + std::to_string(config.timeout.count()) + " s";
  }
  if (error == http::error::body_limit) {
    return "response body is larger than " + std::to_string(config.max_body_bytes) + " bytes";
  }
  return error.message();
}

}  // namespace

RestClient::RestClient(asio::io_context& io, const Clock& clock, RestClientConfig config)
    : state_(std::make_shared<State>(io, clock, std::move(config))) {}

void RestClient::async_get(std::string target, std::function<void(HttpResult)> done) {
  asio::co_spawn(state_->io, State::fetch(state_, std::move(target)),
                 [done = std::move(done), state = state_](const std::exception_ptr& failure,
                                                          HttpResult result) {
                   // fetch() reports every failure through the result; an exception here
                   // would be a bug in it, and must still not be lost silently.
                   if (failure) {
                     result = HttpResult{};
                     result.error = "internal error in the REST client";
                     result.received_at = state->clock.now();
                   }
                   if (done) done(std::move(result));
                 });
}

asio::awaitable<HttpResult> RestClient::State::fetch(std::shared_ptr<State> state,
                                                     std::string target) {
  const RestClientConfig& config = state->config;
  HttpResult result;
  try {
    tcp::resolver resolver(state->io);
    ssl::stream<beast::tcp_stream> stream(state->io, state->tls);
    auto& tcp_layer = beast::get_lowest_layer(stream);

    const auto endpoints = co_await resolver.async_resolve(config.host, std::to_string(config.port),
                                                           asio::use_awaitable);

    // One deadline covers everything from here to the end of the response.
    tcp_layer.expires_after(config.timeout);
    co_await tcp_layer.async_connect(endpoints, asio::use_awaitable);

    prepare_tls_for_host(stream, config.host);
    co_await stream.async_handshake(ssl::stream_base::client, asio::use_awaitable);

    http::request<http::empty_body> request{http::verb::get, target, 11};
    request.set(http::field::host,
                config.port == 443 ? config.host : config.host + ":" + std::to_string(config.port));
    request.set(http::field::user_agent, config.user_agent);
    request.set(http::field::accept, "application/json");
    request.set(http::field::connection, "close");
    co_await http::async_write(stream, request, asio::use_awaitable);

    beast::flat_buffer buffer;
    http::response_parser<http::string_body> parser;
    parser.body_limit(config.max_body_bytes);
    co_await http::async_read(stream, buffer, parser, asio::use_awaitable);
    result.received_at = state->clock.now();

    auto& response = parser.get();
    result.status = static_cast<int>(response.result_int());
    if (const auto it = response.find(http::field::retry_after); it != response.end()) {
      result.retry_after =
          parse_retry_after(std::string_view(it->value().data(), it->value().size()));
    }
    result.body = std::move(response.body());
    // The response is complete (its length was checked by the parser), so the connection is
    // simply dropped rather than waiting for a TLS close exchange.
  } catch (const boost::system::system_error& error) {
    result = HttpResult{};
    result.error = describe(error.code(), config);
  } catch (const std::exception& error) {
    result = HttpResult{};
    result.error = error.what();
  }
  // A failure is stamped too. The caller schedules its retry from this time; left at zero,
  // every retry would look overdue and be sent at once.
  if (!result.error.empty()) result.received_at = state->clock.now();
  co_return result;
}

}  // namespace fauxchange::feed
