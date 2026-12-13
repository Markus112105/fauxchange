// capture: records a few minutes of public market data to a fixture file.
//
// It follows the order of the exchange's documented local-order-book procedure: open the
// depth diff and trade streams, wait for the first depth diff, then fetch a depth snapshot.
// After that it fetches a reference snapshot at a steady interval, so the recording carries
// the exchange's own view of the book to check a replayed book against.
//
// Everything is written exactly as received, with the receive time, in the order it
// arrived. See src/feed/fixture.hpp for the file format.
//
// This tool connects to a real exchange. It is run by hand, on purpose; nothing in the build
// or the tests runs it. It reads public data only and sends no credentials.

#include "common/clock.hpp"
#include "feed/endpoints.hpp"
#include "feed/feed_config.hpp"
#include "feed/fixture.hpp"
#include "feed/message_queue.hpp"
#include "feed/parse.hpp"
#include "feed/rest_client/rest_client.hpp"
#include "feed/ws_client/ws_client.hpp"

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>

#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <variant>

namespace asio = boost::asio;
namespace feed = fauxchange::feed;
using fauxchange::SystemClock;
using fauxchange::Timestamp;

namespace {

struct Options {
  std::string config_path;
  std::string out_path;
  std::string symbol;  // empty: the first symbol in the config
  long seconds = 180;
  long snapshot_every = 20;
  long snapshot_limit = 0;  // 0: reconcile.snapshot_limit from the config
};

void print_usage(std::FILE* out) {
  std::fputs(
      "usage: capture --config <file> --out <fixture.jsonl> [options]\n"
      "\n"
      "Records public depth diffs, trades and depth snapshots from the exchange named in\n"
      "the config file. Connects to that exchange; reads public data only.\n"
      "\n"
      "  --symbol <SYMBOL>        symbol to record (default: the first one in the config)\n"
      "  --seconds <n>            how long to record (default 180)\n"
      "  --snapshot-every <n>     seconds between reference snapshots (default 20)\n"
      "  --snapshot-limit <n>     limit of the reference snapshots\n"
      "                           (default: reconcile.snapshot_limit from the config)\n",
      out);
}

bool parse_positive(std::string_view text, long& out) {
  long value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size() || value <= 0) return false;
  out = value;
  return true;
}

std::optional<Options> parse_arguments(int argc, char** argv) {
  Options options;
  int i = 1;
  while (i < argc) {
    const std::string_view name = argv[i];
    if (i + 1 >= argc) return std::nullopt;
    const std::string_view value = argv[i + 1];
    if (name == "--config") {
      options.config_path = value;
    } else if (name == "--out") {
      options.out_path = value;
    } else if (name == "--symbol") {
      options.symbol = value;
    } else if (name == "--seconds") {
      if (!parse_positive(value, options.seconds)) return std::nullopt;
    } else if (name == "--snapshot-every") {
      if (!parse_positive(value, options.snapshot_every)) return std::nullopt;
    } else if (name == "--snapshot-limit") {
      if (!parse_positive(value, options.snapshot_limit)) return std::nullopt;
    } else {
      return std::nullopt;
    }
    i += 2;
  }
  if (options.config_path.empty() || options.out_path.empty()) return std::nullopt;
  return options;
}

// What the network thread hands to the writer.
struct StreamFrame {
  Timestamp received_at;
  std::string text;
};
struct SnapshotResult {
  std::size_t limit = 0;
  feed::HttpResult http;
};
struct ConnectionNote {
  feed::WsEvent event;
};
using Item = std::variant<StreamFrame, SnapshotResult, ConnectionNote>;

std::atomic<bool> interrupted{false};

void on_signal(int) {
  interrupted = true;
}

std::string_view trimmed(std::string_view text) {
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
    text.remove_suffix(1);
  }
  return text;
}

int run(const Options& options) {
  const feed::FeedConfig config = feed::load_feed_config(options.config_path);
  std::string symbol = options.symbol.empty() ? config.symbols.front() : options.symbol;
  // Stream names are lower case and REST symbols upper case; both are built from this.
  for (char& character : symbol) {
    character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
  }
  const auto reference_limit = options.snapshot_limit > 0
                                   ? static_cast<std::size_t>(options.snapshot_limit)
                                   : config.reconcile.snapshot_limit;

  const SystemClock clock;
  feed::MessageQueue<Item> queue;
  asio::io_context io{1};

  feed::WsClientConfig ws_config;
  ws_config.host = config.exchange.ws_base_url.host;
  ws_config.port = config.exchange.ws_base_url.port;
  ws_config.ca_file = config.exchange.ca_file;
  ws_config.user_agent = "fauxchange-capture";
  feed::WsHandlers handlers;
  handlers.on_text = [&queue](std::uint64_t, Timestamp at, std::string_view text) {
    queue.push(StreamFrame{at, std::string(text)});
  };
  handlers.on_event = [&queue](const feed::WsEvent& event) { queue.push(ConnectionNote{event}); };
  feed::WsClient ws(io, clock, ws_config, handlers);

  feed::RestClientConfig rest_config;
  rest_config.host = config.exchange.rest_base_url.host;
  rest_config.port = config.exchange.rest_base_url.port;
  rest_config.ca_file = config.exchange.ca_file;
  rest_config.user_agent = "fauxchange-capture";
  feed::RestClient rest(io, clock, rest_config);

  feed::FixtureWriter writer(
      options.out_path,
      feed::FixtureMeta{
          config.exchange.name, symbol, /*synthetic=*/false,
          "Recorded by tools/capture: " + feed::depth_stream_name(symbol, config.depth_update_ms) +
              " and " + feed::trade_stream_name(symbol) +
              ", with a depth snapshot after the "
              "first diff and a reference snapshot every " +
              std::to_string(options.snapshot_every) + " s."});

  const std::string stream_target = feed::combined_stream_target(
      config.exchange.ws_base_url,
      {feed::depth_stream_name(symbol, config.depth_update_ms), feed::trade_stream_name(symbol)});
  const auto request_snapshot = [&](std::size_t limit) {
    rest.async_get(feed::depth_snapshot_target(config.exchange.rest_base_url, symbol, limit),
                   [&queue, limit](feed::HttpResult result) {
                     queue.push(SnapshotResult{limit, std::move(result)});
                   });
  };

  std::printf("recording %s from %s for %ld s -> %s\n", symbol.c_str(),
              config.exchange.name.c_str(), options.seconds, options.out_path.c_str());
  std::thread network([&io] {
    const auto keep_running = asio::make_work_guard(io);
    io.run();
  });
  // Stops the network thread on every way out of this function. An exception from the writer
  // (a full disk, say) would otherwise unwind past a running thread and end the process
  // without its message.
  const auto stop_network = [&] {
    ws.stop();
    io.stop();
    if (network.joinable()) network.join();
  };
  struct Finally {
    std::function<void()> action;
    ~Finally() { action(); }
  } const stop_on_exit{stop_network};
  ws.start(stream_target);

  using SteadyClock = std::chrono::steady_clock;
  const auto deadline = SteadyClock::now() + std::chrono::seconds(options.seconds);
  std::optional<SteadyClock::time_point> next_snapshot;  // unset until the first depth diff
  bool snapshots_allowed = true;
  std::size_t diffs = 0;
  std::size_t trades = 0;
  std::size_t snapshots = 0;
  int exit_code = 0;

  while (!interrupted && SteadyClock::now() < deadline) {
    if (snapshots_allowed && next_snapshot && SteadyClock::now() >= *next_snapshot) {
      request_snapshot(reference_limit);
      next_snapshot = SteadyClock::now() + std::chrono::seconds(options.snapshot_every);
    }

    const auto item = queue.pop(std::chrono::milliseconds(100));
    if (!item) continue;

    if (const auto* frame = std::get_if<StreamFrame>(&*item)) {
      const feed::StreamMessage message = feed::parse_stream_message(frame->text);
      if (std::holds_alternative<feed::ParseError>(message)) {
        std::fprintf(stderr, "warning: unreadable stream message recorded as is: %s\n",
                     std::get<feed::ParseError>(message).message.c_str());
      }
      writer.write_stream(frame->received_at, trimmed(frame->text));
      trades += std::holds_alternative<feed::PublicTrade>(message) ? 1 : 0;
      if (std::holds_alternative<feed::DepthDiff>(message)) {
        // The documented order: buffer diffs first, then fetch the snapshot.
        if (++diffs == 1) {
          request_snapshot(config.sync_snapshot_limit);
          next_snapshot = SteadyClock::now() + std::chrono::seconds(options.snapshot_every);
        }
      }
    } else if (const auto* snapshot = std::get_if<SnapshotResult>(&*item)) {
      if (snapshot->http.ok()) {
        writer.write_snapshot(snapshot->http.received_at, snapshot->limit,
                              trimmed(snapshot->http.body));
        ++snapshots;
      } else if (snapshot->http.status == 429 || snapshot->http.status == 418) {
        // The exchange asked us to back off. Stop asking, keep listening.
        snapshots_allowed = false;
        std::fprintf(stderr,
                     "warning: HTTP %d from the snapshot endpoint; no more snapshots "
                     "will be requested in this run\n",
                     snapshot->http.status);
      } else {
        std::fprintf(stderr, "warning: snapshot request failed: %s\n",
                     snapshot->http.error.empty()
                         ? ("HTTP " + std::to_string(snapshot->http.status)).c_str()
                         : snapshot->http.error.c_str());
      }
    } else if (const auto* note = std::get_if<ConnectionNote>(&*item)) {
      if (note->event.kind == feed::WsEventKind::Connected) {
        std::printf("connected\n");
      } else {
        // A fixture has no way to mark a break in the stream, so a recording that loses its
        // connection ends there instead of hiding the hole.
        std::fprintf(stderr, "error: %s: %s; stopping\n",
                     note->event.kind == feed::WsEventKind::Disconnected ? "connection lost"
                                                                         : "could not connect",
                     note->event.detail.c_str());
        exit_code = 1;
        break;
      }
    }
  }

  stop_network();

  std::error_code ignored;
  const auto bytes = std::filesystem::file_size(options.out_path, ignored);
  std::printf("wrote %zu records (%zu depth diffs, %zu trades, %zu snapshots), %ju bytes\n",
              writer.records_written(), diffs, trades, snapshots,
              static_cast<std::uintmax_t>(ignored ? 0 : bytes));
  if (interrupted) std::printf("stopped early by signal\n");
  return exit_code;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 2 && (std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h")) {
    print_usage(stdout);
    return 0;
  }
  const std::optional<Options> options = parse_arguments(argc, argv);
  if (!options) {
    print_usage(stderr);
    return 2;
  }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);
  try {
    return run(*options);
  } catch (const std::exception& error) {
    std::fprintf(stderr, "capture: %s\n", error.what());
    return 1;
  }
}
