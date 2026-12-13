// viewer: a terminal order-book viewer.
//
//   viewer --config <file>                  live mode: follow a real exchange's public feed
//   viewer --demo <fixture.jsonl>           DEMO mode: replay a recording
//
// Live mode needs BookSync and the verifier, which the project owner writes in Phase V
// (docs/PLAN.md). Until then live mode explains what is missing and exits, and DEMO mode is
// how the UI is run.

#include "common/clock.hpp"
#include "common/config.hpp"
#include "feed/feed_config.hpp"
#include "feed/fixture.hpp"
#include "feed/live_feed.hpp"
#include "viewer/app.hpp"
#include "viewer/demo/demo_source.hpp"
#include "viewer/live_source.hpp"
#include "viewer/ui_state.hpp"

#include <unistd.h>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace {

using fauxchange::viewer::UiState;

constexpr int kExitUsage = 2;
constexpr int kExitNotImplemented = 3;
constexpr int kExitError = 1;

struct Arguments {
  std::optional<std::string> config_path;
  std::optional<std::string> demo_fixture;
  bool help = false;
};

void print_usage(std::ostream& out) {
  out << "usage:\n"
         "  viewer --config <file>                  follow a live exchange feed\n"
         "  viewer --demo <fixture.jsonl>           DEMO mode: replay a recorded fixture\n"
         "         [--config <file>]                (optional: viewer settings for the demo)\n"
         "\n"
         "keys: q quit, +/- depth levels, s next symbol, r force resync\n"
         "\n"
         "example:\n"
         "  viewer --demo tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl\n";
}

std::optional<Arguments> parse_arguments(int argc, char** argv) {
  Arguments arguments;
  for (int i = 1; i < argc; ++i) {
    const std::string_view argument = argv[i];
    const auto value = [&]() -> std::optional<std::string> {
      if (i + 1 >= argc) return std::nullopt;
      return std::string(argv[++i]);
    };
    if (argument == "--help" || argument == "-h") {
      arguments.help = true;
    } else if (argument == "--config") {
      if (!(arguments.config_path = value())) return std::nullopt;
    } else if (argument == "--demo") {
      if (!(arguments.demo_fixture = value())) return std::nullopt;
    } else {
      return std::nullopt;
    }
  }
  if (!arguments.help && !arguments.config_path && !arguments.demo_fixture) return std::nullopt;
  return arguments;
}

bool has_terminal() {
  return isatty(STDIN_FILENO) != 0 && isatty(STDOUT_FILENO) != 0;
}

int no_terminal() {
  std::cerr << "viewer: this is a full-screen terminal program and needs a terminal on "
               "standard input and output.\n";
  return kExitUsage;
}

UiState ui_from(const fauxchange::feed::ViewerConfig& viewer) {
  UiState ui;
  ui.depth_levels = std::clamp(viewer.depth_levels, fauxchange::viewer::kMinDepthLevels,
                               fauxchange::viewer::kMaxDepthLevels);
  return ui;
}

int run_demo(const Arguments& arguments) {
  // The demo needs no config. If one is given, its viewer settings are used.
  fauxchange::feed::ViewerConfig viewer;
  if (arguments.config_path) {
    viewer = fauxchange::feed::load_feed_config(*arguments.config_path).viewer;
  }
  fauxchange::feed::Fixture fixture = fauxchange::feed::load_fixture(*arguments.demo_fixture);
  // Asked only now, so a bad config or fixture is reported whether or not there is a terminal.
  if (!has_terminal()) return no_terminal();

  UiState ui = ui_from(viewer);
  ui.demo = true;
  ui.demo_source = std::filesystem::path(*arguments.demo_fixture).filename().string();
  ui.symbols = {fixture.meta.symbol};

  const fauxchange::SystemClock clock;
  fauxchange::viewer::demo::DemoSource source(std::move(fixture), viewer.trade_tape_size, clock);
  source.start();
  fauxchange::viewer::run_app(source, ui, viewer.frames_per_second);
  source.stop();
  return 0;
}

int run_live(const Arguments& arguments) {
  const fauxchange::feed::FeedConfig config =
      fauxchange::feed::load_feed_config(*arguments.config_path);

  if (const std::string missing = fauxchange::feed::LiveFeed::missing_owner_code();
      !missing.empty()) {
    std::cerr << "viewer: live mode is not available yet.\n"
                 "  "
              << missing
              << "\n\n"
                 "Until then, run the demo:\n"
                 "  viewer --demo tests/fixtures/binance_us_btcusdt_2026-12-13.jsonl\n";
    return kExitNotImplemented;
  }
  if (!has_terminal()) return no_terminal();

  UiState ui = ui_from(config.viewer);
  ui.symbols = config.symbols;

  const fauxchange::SystemClock clock;
  fauxchange::feed::LiveFeed feed(config, clock);
  fauxchange::viewer::LiveSource source(feed);
  feed.start(config.symbols.front());
  fauxchange::viewer::run_app(source, ui, config.viewer.frames_per_second);
  const auto last = feed.view();
  feed.stop();

  if (last->stopped) {
    std::cerr << "viewer: the feed stopped: " << last->notice << "\n";
    return kExitError;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  const std::optional<Arguments> arguments = parse_arguments(argc, argv);
  if (!arguments) {
    print_usage(std::cerr);
    return kExitUsage;
  }
  if (arguments->help) {
    print_usage(std::cout);
    return 0;
  }

  try {
    return arguments->demo_fixture ? run_demo(*arguments) : run_live(*arguments);
  } catch (const fauxchange::ConfigError& error) {
    std::cerr << "viewer: config error: " << error.what() << "\n";
  } catch (const fauxchange::feed::FixtureError& error) {
    std::cerr << "viewer: fixture error: " << error.what() << "\n";
  } catch (const std::exception& error) {
    std::cerr << "viewer: " << error.what() << "\n";
  }
  return kExitError;
}
