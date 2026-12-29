#include "feed/rest_client/rest_client.hpp"

#include "feed/tls.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/asio/steady_timer.hpp>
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
#include <chrono>
#include <exception>
#include <memory>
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

// A name lookup and the time by which it has to be done.
struct Lookup {
  Lookup(asio::io_context& io, asio::steady_timer::time_point give_up_at)
      : resolver(io), timer(io, give_up_at) {}

  tcp::resolver resolver;
  asio::steady_timer timer;
  // What the caller sees if the timer runs out first.
  boost::system::error_code error = beast::error::timeout;
  tcp::resolver::results_type endpoints;
};

// Finds the host's addresses, or throws a timeout at `give_up_at`. A lookup cannot be
// interrupted: cancelling the resolver has no effect until the system call returns. So the
// timer is what is waited for, and an answer ends the wait early. A lookup that is given up
// on finishes by itself later; the handler keeps what it needs alive until then.
asio::awaitable<tcp::resolver::results_type> resolve(asio::io_context& io,
                                                     const RestClientConfig& config,
                                                     asio::steady_timer::time_point give_up_at) {
  const auto lookup = std::make_shared<Lookup>(io, give_up_at);
  lookup->resolver.async_resolve(
      config.host, std::to_string(config.port),
      [lookup](const boost::system::error_code& error, tcp::resolver::results_type endpoints) {
        lookup->error = error;
        lookup->endpoints = std::move(endpoints);
        lookup->timer.cancel();
      });
  boost::system::error_code ignored;
  co_await lookup->timer.async_wait(asio::redirect_error(asio::use_awaitable, ignored));
  if (lookup->error) throw boost::system::system_error(lookup->error);
  co_return lookup->endpoints;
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
    // One deadline covers everything from here to the end of the response.
    const auto deadline = std::chrono::steady_clock::now() + config.timeout;
    ssl::stream<beast::tcp_stream> stream(state->io, state->tls);
    auto& tcp_layer = beast::get_lowest_layer(stream);

    const auto endpoints = co_await resolve(state->io, config, deadline);

    tcp_layer.expires_at(deadline);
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
