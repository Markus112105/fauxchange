// Smoke test: one whole frame of the viewer in DEMO mode, from a fixture file on disk.
//
// This is the path `viewer --demo <fixture>` takes, minus the terminal: load the file,
// replay it through the demo's placeholder book, and draw one frame into an off-screen
// buffer. Run it with `-s` to see the frame:
//
//   ./build/bin/unit_tests "[smoke]" -s
//
// Like the rest of DEMO mode it goes when the placeholder book goes.

#include "feed/feed_view.hpp"
#include "feed/fixture.hpp"
#include "feed/sync_state.hpp"
#include "viewer/demo/demo_replay.hpp"
#include "viewer/format.hpp"
#include "viewer/render.hpp"
#include "viewer/ui_state.hpp"

#include <catch2/catch_test_macros.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

using fauxchange::feed::FeedView;
using fauxchange::feed::SyncState;
using fauxchange::viewer::format_fixed;
using fauxchange::viewer::render;
using fauxchange::viewer::UiState;
using fauxchange::viewer::Viewport;
using fauxchange::viewer::demo::DemoReplay;

namespace {

// The frame as text, one line per row of the screen, borders and bars included.
std::string draw(const FeedView& view, const UiState& ui, int columns, int rows) {
  ftxui::Screen screen =
      ftxui::Screen::Create(ftxui::Dimension::Fixed(columns), ftxui::Dimension::Fixed(rows));
  ftxui::Render(screen, render(view, ui, Viewport{rows, columns}));
  std::string text;
  for (int y = 0; y < rows; ++y) {
    for (int x = 0; x < columns; ++x) {
      const std::string& character = screen.CellAt(x, y).character;
      text += character.empty() ? " " : character;
    }
    text += '\n';
  }
  return text;
}

}  // namespace

TEST_CASE("smoke: DEMO mode draws a frame from the recorded fixture file",
          "[viewer][demo][smoke]") {
  const std::filesystem::path file = std::filesystem::path(FAUXCHANGE_SOURCE_DIR) / "tests" /
                                     "fixtures" / "binance_us_btcusdt_2026-12-13.jsonl";
  DemoReplay replay(fauxchange::feed::load_fixture(file), 40);
  replay.advance_to(std::chrono::seconds(60));

  UiState ui;
  ui.demo = true;
  ui.demo_source = file.filename().string();
  ui.depth_levels = 8;
  const FeedView view = replay.view(ui.depth_levels);
  ui.symbols = {view.symbol};

  REQUIRE(view.state == SyncState::Synced);
  REQUIRE(view.book.bids.size() == ui.depth_levels);
  REQUIRE(view.book.asks.size() == ui.depth_levels);
  REQUIRE_FALSE(view.trades.empty());

  const std::string frame = draw(view, ui, 100, 30);

  const std::vector<std::string> expected = {
      " DEMO ",
      "DEMO MODE - not live, not verified.",
      "binance_us_btcusdt_2026-12-13.jsonl",
      "BTCUSDT @ binance.us",
      "SYNCED",
      "match n/a (demo)",
      " ORDER BOOK ",
      " TRADES ",
      "spread",
      "mid",
      // The top of the book and the latest trade, as the recording has them.
      format_fixed(view.book.asks.front().price.raw(), 2),
      format_fixed(view.book.bids.front().price.raw(), 2),
      format_fixed(view.book.asks.back().price.raw(), 2),
      format_fixed(view.book.bids.back().price.raw(), 2),
      format_fixed(view.trades.front().price.raw(), 2),
      "q quit",
  };
  std::vector<std::string> missing;
  for (const std::string& text : expected) {
    if (frame.find(text) == std::string::npos) missing.push_back(text);
  }

  INFO("the frame:\n" << frame);
  CAPTURE(missing);
  CHECK(missing.empty());
  // The book is SYNCED in the demo's script at this point, so nothing marks it stale.
  CHECK(frame.find("STALE") == std::string::npos);
}
