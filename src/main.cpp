// fauxchange server entry point. Wiring only: read the config, build the objects, connect
// them, run the event loop. No behavior lives here.

#include "api/books.hpp"
#include "api/rest/http_server.hpp"
#include "api/rest/router.hpp"
#include "common/clock.hpp"
#include "common/config.hpp"

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include <spdlog/spdlog.h>

#include <csignal>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view kUsage =
    "Usage: fauxchange [--config <file>]\n"
    "\n"
    "  --config <file>  JSON config file; see config/fauxchange.example.jsonc.\n"
    "                   Without it the server listens on 127.0.0.1:8080.\n"
    "  --version        Print the version and exit.\n"
    "  --help           Print this help and exit.\n";

}  // namespace

int main(int argc, char** argv) {
  std::optional<std::string> config_path;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      std::cout << kUsage;
      return 0;
    }
    if (arg == "--version") {
      std::cout << "fauxchange " << FAUXCHANGE_VERSION << "\n";
      return 0;
    }
    if (arg == "--config" && i + 1 < argc) {
      config_path = argv[++i];
      continue;
    }
    std::cerr << "fauxchange: unknown or incomplete argument: " << arg << "\n\n" << kUsage;
    return 2;
  }

  try {
    using namespace fauxchange;

    const Config config = config_path ? load_config(*config_path) : Config{};
    if (config_path) {
      spdlog::info("loaded {}: {} symbols, {} accounts", *config_path, config.symbols.size(),
                   config.accounts.size());
    }

    // The order books behind GET /api/v3/depth, complete before any socket is opened. With
    // `seeded_books` in the config this calls OrderBook::add() and OrderBook::depth(); what
    // they throw ends the start-up in the catch below.
    const api::Books books = api::make_books(config);

    // One thread runs everything. See docs/DESIGN.md, "Threading".
    boost::asio::io_context io{1};

    // Sandbox mode uses the wall clock. Replay mode (Phase 4) will pass a VirtualClock here.
    const SystemClock clock;
    const api::rest::Router router{clock, books};
    api::rest::HttpServer server{io, config.listen.host, config.listen.rest_port, router};
    server.start();

    boost::asio::signal_set signals{io, SIGINT, SIGTERM};
    signals.async_wait([&io](const boost::system::error_code&, int) { io.stop(); });

    spdlog::info("fauxchange {} REST API listening on http://{}:{}", FAUXCHANGE_VERSION,
                 config.listen.host, server.port());
    spdlog::warn(
        "early scaffold: only GET /api/v3/ping, GET /api/v3/time and GET /api/v3/depth "
        "are implemented");
    if (config.seeded_books) {
      spdlog::info("order books: {} built from seeded_books (seed {}, lastUpdateId {})",
                   books.books.size(), config.seeded_books->seed,
                   config.seeded_books->last_update_id);
    } else {
      spdlog::info(
          "order books: none. The config has no seeded_books, so the server holds no "
          "order book and GET /api/v3/depth returns no level");
    }

    io.run();
    spdlog::info("shutting down");
    return 0;
  } catch (const std::exception& error) {
    spdlog::error("{}", error.what());
    return 1;
  }
}
