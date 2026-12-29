// The picture. Each test renders a FeedView into an off-screen buffer and reads the cells
// back: their text, and where it matters their color and whether they are dimmed.

#include "common/clock.hpp"
#include "common/fixed_point.hpp"
#include "feed/feed_view.hpp"
#include "feed/sync_state.hpp"
#include "feed/types.hpp"
#include "feed/verifier/history.hpp"
#include "viewer/render.hpp"
#include "viewer/ui_state.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/screen/screen.hpp>

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::Timestamp;
using fauxchange::feed::BookLevel;
using fauxchange::feed::DesyncCause;
using fauxchange::feed::DesyncEvent;
using fauxchange::feed::FeedView;
using fauxchange::feed::MatchRate;
using fauxchange::feed::PublicTrade;
using fauxchange::feed::SyncState;
using fauxchange::viewer::fitting_depth;
using fauxchange::viewer::kBarWidth;
using fauxchange::viewer::render;
using fauxchange::viewer::UiState;
using fauxchange::viewer::Viewport;

namespace {

// 2026-12-13 21:41:00 UTC
constexpr Timestamp kNow = Timestamp::from_millis(1'797'198'060'000);

BookLevel level(const char* price, const char* quantity) {
  return BookLevel{*Price::parse(price), *Quantity::parse(quantity)};
}

// A small book that is easy to recognize on screen:
//   asks 100.50 x 2.0, 101.00 x 0.5, 102.25 x 1.0
//   bids 100.00 x 1.5,  99.50 x 0.25, 99.00 x 4.0
FeedView synced_view() {
  FeedView view;
  view.exchange = "example";
  view.symbol = "BTCUSDT";
  view.state = SyncState::Synced;
  view.trustworthy = true;
  view.connected = true;
  view.book.update_id = 7;
  view.book.bids = {level("100.00", "1.5"), level("99.50", "0.25"), level("99.00", "4")};
  view.book.asks = {level("100.50", "2"), level("101.00", "0.5"), level("102.25", "1")};
  view.as_of = kNow;
  return view;
}

UiState ui_state() {
  UiState ui;
  ui.depth_levels = 5;
  ui.symbols = {"BTCUSDT", "ETHUSDT"};
  return ui;
}

// One rendered frame. `lines[y][x]` is the character in cell (x, y); anything that is not
// plain ASCII (borders, bar blocks) reads as '#', so a column in the string is a column on
// screen.
struct Frame {
  ftxui::Screen screen;
  std::vector<std::string> lines;

  // Where `needle` first appears.
  struct Position {
    int x = 0;
    int y = 0;
  };
  [[nodiscard]] std::optional<Position> find(std::string_view needle) const {
    for (std::size_t y = 0; y < lines.size(); ++y) {
      const std::size_t x = lines[y].find(needle);
      if (x != std::string::npos) return Position{static_cast<int>(x), static_cast<int>(y)};
    }
    return std::nullopt;
  }
  [[nodiscard]] bool contains(std::string_view needle) const { return find(needle).has_value(); }
  [[nodiscard]] int row_of(std::string_view needle) const {
    const auto position = find(needle);
    REQUIRE(position.has_value());
    return position->y;
  }
  // The cell where `needle` starts.
  [[nodiscard]] const ftxui::Cell& cell_at(std::string_view needle) const {
    const auto position = find(needle);
    REQUIRE(position.has_value());
    return screen.CellAt(position->x, position->y);
  }
  [[nodiscard]] std::string all() const {
    std::string text;
    for (const std::string& line : lines)
      text += line + "\n";
    return text;
  }
};

Frame draw(const FeedView& view, const UiState& ui, int columns = 120, int rows = 40) {
  Frame frame{
      ftxui::Screen::Create(ftxui::Dimension::Fixed(columns), ftxui::Dimension::Fixed(rows)), {}};
  ftxui::Render(frame.screen, render(view, ui, Viewport{rows, columns}));
  for (int y = 0; y < rows; ++y) {
    std::string line;
    for (int x = 0; x < columns; ++x) {
      const std::string& character = frame.screen.CellAt(x, y).character;
      line += character.size() == 1 ? character[0] : (character.empty() ? ' ' : '#');
    }
    frame.lines.push_back(line);
  }
  return frame;
}

// How many bar blocks are on the row that shows `price`. The bars start one column after the
// "total" column ends.
std::size_t bar_length(const Frame& frame, std::string_view price) {
  const auto total_title = frame.find("total");
  REQUIRE(total_title.has_value());
  const auto bar_column = static_cast<std::size_t>(total_title->x) + 5 + 1;
  const std::string& line = frame.lines[static_cast<std::size_t>(frame.row_of(price))];
  std::size_t blocks = 0;
  for (std::size_t x = bar_column; x < bar_column + static_cast<std::size_t>(kBarWidth); ++x) {
    if (x < line.size() && line[x] == '#') ++blocks;
  }
  return blocks;
}

}  // namespace

// ---------------------------------------------------------------------------------------
// The ladder
// ---------------------------------------------------------------------------------------

TEST_CASE("render: asks are above the spread line and bids below it", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());
  INFO(frame.all());

  const int spread = frame.row_of("spread");
  // Asks: worst at the top, best right above the spread line.
  CHECK(frame.row_of("102.25") == spread - 3);
  CHECK(frame.row_of("101.00") == spread - 2);
  CHECK(frame.row_of("100.50") == spread - 1);
  // Bids: best right below the spread line.
  CHECK(frame.row_of("100.00") == spread + 1);
  CHECK(frame.row_of("99.50") == spread + 2);
  CHECK(frame.row_of("99.00") == spread + 3);
}

TEST_CASE("render: each row shows price, size and the running total", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());
  INFO(frame.all());

  // Decimals are the most any shown value needs: two for prices, two for sizes (0.25).
  CHECK(frame.contains("100.50       2.00        2.00"));
  CHECK(frame.contains("101.00       0.50        2.50"));
  CHECK(frame.contains("102.25       1.00        3.50"));
  CHECK(frame.contains("100.00       1.50        1.50"));
  CHECK(frame.contains(" 99.50       0.25        1.75"));
  CHECK(frame.contains(" 99.00       4.00        5.75"));
  CHECK(frame.contains("price       size       total"));
}

TEST_CASE("render: size bars are scaled to the largest level on screen", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());
  INFO(frame.all());

  CHECK(bar_length(frame, " 99.00") == static_cast<std::size_t>(kBarWidth));  // 4.0, the largest
  CHECK(bar_length(frame, "100.50") == static_cast<std::size_t>(kBarWidth) / 2);  // 2.0
  CHECK(bar_length(frame, "101.00") == static_cast<std::size_t>(kBarWidth) / 8);  // 0.5
  CHECK(bar_length(frame, " 99.50") == 1);                                        // 0.25
}

TEST_CASE("render: the spread line shows spread and mid price", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());

  CHECK(frame.contains("spread 0.50   mid 100.25"));

  SECTION("with as many decimals as the mid needs") {
    FeedView view = synced_view();
    view.book.asks.front() = level("100.25", "2");
    CHECK(draw(view, ui_state()).contains("spread 0.25   mid 100.125"));
  }
  SECTION("and says so when there is none") {
    FeedView view = synced_view();
    view.book.asks.clear();
    CHECK(draw(view, ui_state()).contains("spread n/a   mid n/a"));
  }
}

TEST_CASE("render: asks are red and bids are green", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());

  CHECK(frame.cell_at("100.50").foreground_color == ftxui::Color(ftxui::Color::Red));
  CHECK(frame.cell_at("100.00").foreground_color == ftxui::Color(ftxui::Color::Green));
}

TEST_CASE("render: only the requested number of levels is drawn", "[viewer][render]") {
  UiState ui = ui_state();
  ui.depth_levels = 2;

  const Frame frame = draw(synced_view(), ui);

  CHECK(frame.contains("100.50"));
  CHECK(frame.contains("101.00"));
  CHECK_FALSE(frame.contains("102.25"));
  CHECK(frame.contains("99.50"));
  CHECK_FALSE(frame.contains("99.00"));
  CHECK(frame.contains("depth (2)"));
}

TEST_CASE("render: a side with fewer levels than the depth leaves the spread line in place",
          "[viewer][render]") {
  FeedView full = synced_view();
  FeedView thin = synced_view();
  thin.book.asks.resize(1);

  CHECK(draw(thin, ui_state()).row_of("spread") == draw(full, ui_state()).row_of("spread"));
}

TEST_CASE("render: an empty book draws an empty ladder", "[viewer][render]") {
  FeedView view = synced_view();
  view.book = {};

  const Frame frame = draw(view, ui_state());

  CHECK(frame.contains("ORDER BOOK"));
  CHECK(frame.contains("spread n/a   mid n/a"));
}

// ---------------------------------------------------------------------------------------
// A stale book is never shown as if it were live
// ---------------------------------------------------------------------------------------

TEST_CASE("render: a trusted book is drawn at full brightness with no warning",
          "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());
  INFO(frame.all());

  CHECK(frame.contains(" SYNCED "));
  CHECK_FALSE(frame.contains("STALE"));
  CHECK_FALSE(frame.cell_at("100.50").dim);
  CHECK_FALSE(frame.cell_at("100.00").dim);
}

TEST_CASE("render: a book that is not trusted is dimmed and marked STALE", "[viewer][render]") {
  const SyncState state =
      GENERATE(SyncState::Initializing, SyncState::OutOfSync, SyncState::Resyncing);
  FeedView view = synced_view();  // the last trusted book is still in the view
  view.state = state;
  view.trustworthy = false;
  const std::string name(fauxchange::feed::to_string(state));
  CAPTURE(name);

  const Frame frame = draw(view, ui_state());
  INFO(frame.all());

  // In words, twice: in the panel title and on a banner inside it that names the state.
  CHECK(frame.contains("ORDER BOOK - STALE"));
  CHECK(frame.contains("STALE: " + name + ", not live"));
  // And in the drawing: every ladder row is dimmed.
  for (const char* price : {"102.25", "101.00", "100.50", "100.00", "99.50", "99.00"}) {
    CAPTURE(price);
    CHECK(frame.cell_at(price).dim);
  }
  CHECK(frame.cell_at("spread").dim);
  // The badge in the status bar names the state too.
  CHECK(frame.contains(" " + name + " "));
  CHECK_FALSE(frame.contains(" SYNCED "));
}

TEST_CASE("render: the STALE banner does not move the ladder", "[viewer][render]") {
  FeedView stale = synced_view();
  stale.state = SyncState::Resyncing;
  stale.trustworthy = false;

  // It takes the place of the column titles, so the rows stay where the eye left them.
  CHECK(draw(stale, ui_state()).row_of("spread") ==
        draw(synced_view(), ui_state()).row_of("spread"));
}

TEST_CASE("render: the state decides the marking, not the label alone", "[viewer][render]") {
  // A view can say SYNCED and still not be trustworthy for a frame, for example when the
  // feed has stopped. The ladder follows `trustworthy`.
  FeedView view = synced_view();
  view.trustworthy = false;

  const Frame frame = draw(view, ui_state());

  CHECK(frame.contains("ORDER BOOK - STALE"));
  CHECK(frame.cell_at("100.50").dim);
}

TEST_CASE("render: a book is drawn as live only when it is trusted, SYNCED and running",
          "[viewer][render]") {
  // `trustworthy` alone is not enough. A view that claims trust in any other state, or from
  // a feed that has stopped, is a view the renderer does not believe.
  FeedView view = synced_view();
  SECTION("trusted but RESYNCING") {
    view.state = SyncState::Resyncing;
  }
  SECTION("trusted but OUT_OF_SYNC") {
    view.state = SyncState::OutOfSync;
  }
  SECTION("trusted but INITIALIZING") {
    view.state = SyncState::Initializing;
  }
  SECTION("trusted and SYNCED but the feed has stopped") {
    view.stopped = true;
  }
  REQUIRE(view.trustworthy);

  const Frame frame = draw(view, ui_state());
  INFO(frame.all());

  CHECK(frame.contains("ORDER BOOK - STALE"));
  CHECK(frame.contains("not live"));
  CHECK(frame.cell_at("100.50").dim);
}

// ---------------------------------------------------------------------------------------
// The status lines
// ---------------------------------------------------------------------------------------

TEST_CASE("render: the status bar shows state, match rate, last reconcile, rate and reconnects",
          "[viewer][render]") {
  FeedView view = synced_view();
  view.match = MatchRate{100, 95, 20, kNow + (-std::chrono::seconds(7)), true};
  view.messages_per_second = 311.6;
  view.reconnects = 2;

  const Frame frame = draw(view, ui_state());
  INFO(frame.all());

  CHECK(frame.contains(" SYNCED "));
  CHECK(frame.contains("match bid 100% ask 95% (top 20)"));
  CHECK(frame.contains("reconciled 7s ago"));
  CHECK(frame.contains("312 msg/s"));
  CHECK(frame.contains("reconnects 2"));
}

TEST_CASE("render: no match rate is shown before one has been measured", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());

  CHECK(frame.contains("match n/a"));
  CHECK(frame.contains("reconciled never"));
  CHECK_FALSE(frame.all().find('%') != std::string::npos);
}

TEST_CASE("render: a side with nothing to compare reads n/a, not a percentage",
          "[viewer][render]") {
  FeedView view = synced_view();
  view.match = MatchRate{100, std::nullopt, 20, kNow, true};

  CHECK(draw(view, ui_state()).contains("match bid 100% ask n/a (top 20)"));
}

TEST_CASE("render: a failed reconciliation stands out", "[viewer][render]") {
  FeedView view = synced_view();
  view.match = MatchRate{85, 100, 20, kNow, false};

  const Frame frame = draw(view, ui_state());

  CHECK(frame.contains("match bid 85% ask 100% (top 20)"));
  CHECK(frame.cell_at("match bid").foreground_color == ftxui::Color(ftxui::Color::Red));

  view.match->passed = true;
  CHECK(draw(view, ui_state()).cell_at("match bid").foreground_color !=
        ftxui::Color(ftxui::Color::Red));
}

TEST_CASE("render: the last desync and the feed's notice are shown", "[viewer][render]") {
  FeedView view = synced_view();
  view.last_desync = DesyncEvent{kNow + (-std::chrono::seconds(12)), DesyncCause::Gap};
  view.desync_total = 3;
  view.notice = "snapshot request failed: timed out";

  const Frame frame = draw(view, ui_state(), 140);
  INFO(frame.all());

  CHECK(frame.contains("last desync: gap in update IDs, 12s ago (3 in all)"));
  CHECK(frame.contains("snapshot request failed: timed out"));

  CHECK(draw(synced_view(), ui_state()).contains("no desync so far"));
}

TEST_CASE("render: on a narrow terminal a long notice is cut short, not the counters",
          "[viewer][render]") {
  FeedView view = synced_view();
  view.reconnects = 4;
  view.last_desync = DesyncEvent{kNow + (-std::chrono::seconds(12)), DesyncCause::Gap};
  view.desync_total = 3;
  view.notice = "snapshot request failed: the exchange did not answer within ten seconds";

  const Frame frame = draw(view, ui_state(), 80);
  INFO(frame.all());

  // The line is too long for 80 columns. What is lost is the end of it.
  CHECK(frame.contains("msg/s | reconnects 4 | last desync: gap in update IDs, 12s ago"));
  CHECK_FALSE(frame.contains("within ten seconds"));
  // The first status line is whole.
  CHECK(frame.contains("SYNCED"));
  CHECK(frame.contains("reconciled never"));
}

TEST_CASE("render: a lost connection and unparsed messages are called out", "[viewer][render]") {
  FeedView view = synced_view();
  view.connected = false;
  view.parse_errors = 4;

  const Frame frame = draw(view, ui_state());

  CHECK(frame.contains("not connected"));
  CHECK(frame.contains("unparsed messages 4"));

  const Frame quiet = draw(synced_view(), ui_state());
  CHECK_FALSE(quiet.contains("not connected"));
  CHECK_FALSE(quiet.contains("unparsed"));
}

TEST_CASE("render: a stopped feed says so and why", "[viewer][render]") {
  FeedView view = synced_view();
  view.trustworthy = false;
  view.stopped = true;
  view.notice = "TODO(phase-V): reconcile is not implemented yet.";

  const Frame frame = draw(view, ui_state());

  CHECK(frame.contains("FEED STOPPED: TODO(phase-V): reconcile is not implemented yet."));
  CHECK(frame.contains("ORDER BOOK - STALE"));
  // The state the feed last reported is out of date once it has stopped, so the badge says
  // STOPPED and nothing on screen says SYNCED.
  CHECK(frame.contains(" STOPPED "));
  CHECK(frame.contains("STALE: feed stopped, not live"));
  CHECK_FALSE(frame.contains("SYNCED"));
}

TEST_CASE("render: what a stopped feed last knew is shown as old", "[viewer][render]") {
  // The view is frozen at the moment the feed stopped. Its numbers are kept on screen, as
  // the last thing known, and none of them is drawn as current.
  FeedView view = synced_view();
  view.trustworthy = false;
  view.stopped = true;
  view.notice = "the feed thread stopped";
  view.match = MatchRate{100, 100, 20, kNow + (-std::chrono::seconds(4)), true};
  view.messages_per_second = 12.0;
  view.reconnects = 3;
  view.last_desync = DesyncEvent{kNow + (-std::chrono::seconds(12)), DesyncCause::Gap};
  view.desync_total = 3;

  const Frame frame = draw(view, ui_state(), 140);
  INFO(frame.all());

  CHECK(frame.contains("match bid 100% ask 100% (top 20, at the end)"));
  CHECK(frame.cell_at("match bid").dim);
  CHECK(frame.cell_at("reconciled 4s earlier").dim);
  CHECK(frame.contains("12 msg/s at the end"));
  CHECK(frame.cell_at("12 msg/s").dim);
  CHECK(frame.cell_at("reconnects 3").dim);
  CHECK(frame.contains("last desync: gap in update IDs, 12s earlier (3 in all)"));
  CHECK(frame.cell_at("last update 21:41:00 UTC").dim);
  // The view is frozen, so nothing on it is "ago": ages count back from the last update.
  CHECK_FALSE(frame.contains(" ago"));

  SECTION("and with no match rate there is still nothing drawn as current") {
    view.match.reset();
    const Frame without = draw(view, ui_state(), 140);
    CHECK(without.cell_at("match n/a").dim);
    CHECK(without.cell_at("reconciled never").dim);
  }
  SECTION("and a rate from before the last resync still says so") {
    // "at the end" would read as a statement about the last book, which was never compared.
    view.match->of_current_book = false;
    const Frame rebuilt = draw(view, ui_state(), 140);
    CHECK(rebuilt.contains("match bid 100% ask 100% (top 20, before resync)"));
    CHECK_FALSE(rebuilt.contains("at the end)"));
    CHECK(rebuilt.cell_at("match bid").dim);

    // This status line is two columns wider than an 80-column terminal. What gives way is
    // the end of the age; the rate and its label are not cut.
    const Frame narrow = draw(view, ui_state(), 80);
    INFO(narrow.all());
    CHECK(narrow.contains("match bid 100% ask 100% (top 20, before resync) | reconciled 4s"));
  }
  SECTION("and the status line still fits 80 columns") {
    const Frame narrow = draw(view, ui_state(), 80);
    INFO(narrow.all());
    CHECK(narrow.contains("(top 20, at the end) | reconciled 4s earlier"));
  }
}

TEST_CASE("render: a match rate measured before a resync is shown as history", "[viewer][render]") {
  FeedView view = synced_view();
  view.match = MatchRate{85, 100, 20, kNow + (-std::chrono::seconds(12)), false, false};

  const Frame frame = draw(view, ui_state());
  INFO(frame.all());

  CHECK(frame.contains("match bid 85% ask 100% (top 20, before resync)"));
  CHECK(frame.cell_at("match bid").dim);
  CHECK_FALSE(frame.cell_at("match bid").bold);
}

TEST_CASE("render: a match rate from before a loss of trust is not shown as current",
          "[viewer][render]") {
  FeedView view = synced_view();
  view.trustworthy = false;
  view.state = GENERATE(SyncState::OutOfSync, SyncState::Resyncing);
  CAPTURE(fauxchange::feed::to_string(view.state));

  SECTION("a check that passed says nothing about the book any more") {
    view.match = MatchRate{100, 100, 20, kNow + (-std::chrono::seconds(4)), true};
    const Frame frame = draw(view, ui_state());
    INFO(frame.all());
    CHECK(frame.contains("match bid 100% ask 100% (top 20, before desync)"));
    CHECK(frame.cell_at("match bid").dim);
  }
  SECTION("a check that failed is why the book is not trusted, and stays marked") {
    view.match = MatchRate{85, 100, 20, kNow + (-std::chrono::seconds(4)), false};
    const Frame frame = draw(view, ui_state());
    INFO(frame.all());
    CHECK(frame.contains("match bid 85% ask 100% (top 20)"));
    CHECK(frame.cell_at("match bid").bold);
  }
}

TEST_CASE("render: reconciles that could not be lined up with the book are counted",
          "[viewer][render]") {
  FeedView view = synced_view();
  SECTION("none: nothing is said") {
    CHECK_FALSE(draw(view, ui_state()).contains("not aligned"));
  }
  SECTION("some, and no comparison yet") {
    view.reconciles_misaligned = 4;
    const Frame frame = draw(view, ui_state());
    INFO(frame.all());
    CHECK(frame.contains("match n/a"));
    CHECK(frame.contains("reconciled never | 4 checks not aligned"));
  }
  SECTION("some, beside a measured rate") {
    view.match = MatchRate{100, 100, 20, kNow + (-std::chrono::seconds(3)), true};
    view.reconciles_misaligned = 1;
    CHECK(draw(view, ui_state()).contains("reconciled 3s ago | 1 check not aligned"));
  }
}

TEST_CASE("render: the header names the symbol, the exchange and the time", "[viewer][render]") {
  const Frame frame = draw(synced_view(), ui_state());

  CHECK(frame.contains("fauxchange viewer"));
  CHECK(frame.contains("BTCUSDT @ example"));
  CHECK(frame.contains("21:41:00 UTC"));
}

TEST_CASE("render: the footer lists the keys", "[viewer][render]") {
  UiState ui = ui_state();
  ui.hint = "only one symbol is configured";

  const Frame frame = draw(synced_view(), ui);

  CHECK(frame.contains("q quit"));
  CHECK(frame.contains("+/- depth (5)"));
  CHECK(frame.contains("s symbol"));
  CHECK(frame.contains("r resync"));
  CHECK(frame.contains("only one symbol is configured"));
}

// ---------------------------------------------------------------------------------------
// The trade tape
// ---------------------------------------------------------------------------------------

TEST_CASE("render: trades are listed newest first and colored by the side that took",
          "[viewer][render]") {
  FeedView view = synced_view();
  PublicTrade bought;  // the buyer took: the resting order was a sell
  bought.trade_time = Timestamp::from_millis(1'797'198'038'523);
  bought.price = *Price::parse("100.50");
  bought.quantity = *Quantity::parse("0.125");
  bought.buyer_is_maker = false;
  PublicTrade sold;  // the seller took: the buyer was resting
  sold.trade_time = Timestamp::from_millis(1'797'198'037'001);
  sold.price = *Price::parse("100.00");
  sold.quantity = *Quantity::parse("2");
  sold.buyer_is_maker = true;
  view.trades = {bought, sold};  // newest first, as the feed publishes them

  const Frame frame = draw(view, ui_state());
  INFO(frame.all());

  const int first = frame.row_of("21:40:38.523");
  const int second = frame.row_of("21:40:37.001");
  CHECK(second == first + 1);

  const std::string& buy_row = frame.lines[static_cast<std::size_t>(first)];
  const std::string& sell_row = frame.lines[static_cast<std::size_t>(second)];
  CHECK(buy_row.find("100.50     0.125   BUY") != std::string::npos);
  CHECK(sell_row.find("100.00     2.000  SELL") != std::string::npos);

  CHECK(frame.cell_at("21:40:38.523").foreground_color == ftxui::Color(ftxui::Color::Green));
  CHECK(frame.cell_at("21:40:37.001").foreground_color == ftxui::Color(ftxui::Color::Red));
}

TEST_CASE("render: an empty tape says there are no trades yet", "[viewer][render]") {
  CHECK(draw(synced_view(), ui_state()).contains("no trades yet"));
}

// ---------------------------------------------------------------------------------------
// DEMO mode
// ---------------------------------------------------------------------------------------

TEST_CASE("render: DEMO mode is stated on the frame", "[viewer][render]") {
  UiState ui = ui_state();
  ui.demo = true;
  ui.demo_source = "recording.jsonl";

  const Frame frame = draw(synced_view(), ui);
  INFO(frame.all());

  CHECK(frame.contains(" DEMO "));
  CHECK(frame.contains("DEMO MODE - not live, not verified. Replaying recording.jsonl"));
  CHECK(frame.contains("match n/a (demo)"));

  SECTION("and nothing the demo does not have is shown as a number") {
    // No connection and no verifier: so no reconnect count and no desync record, and the
    // clock is the recording's, not the wall's.
    CHECK(frame.contains("msg/s replayed"));
    CHECK_FALSE(frame.contains("reconnects"));
    CHECK_FALSE(frame.contains("desync"));
    CHECK(frame.contains("recorded 21:41:00 UTC"));
  }
  SECTION("and the warning survives a narrow terminal") {
    const Frame narrow = draw(synced_view(), ui, 60, 30);
    CHECK(narrow.contains("DEMO MODE - not live, not verified."));
  }
}

TEST_CASE("render: nothing says DEMO in live mode", "[viewer][render]") {
  CHECK_FALSE(draw(synced_view(), ui_state()).contains("DEMO"));
}

// ---------------------------------------------------------------------------------------
// Fitting the terminal
// ---------------------------------------------------------------------------------------

TEST_CASE("render: a short terminal shows fewer levels of both sides", "[viewer][render]") {
  UiState ui = ui_state();
  ui.depth_levels = 3;

  // 13 rows: nine for the frame around the ladder, leaving two levels per side.
  const Frame frame = draw(synced_view(), ui, 120, 13);
  INFO(frame.all());

  CHECK(frame.contains("100.50"));
  CHECK(frame.contains("101.00"));
  CHECK_FALSE(frame.contains("102.25"));
  CHECK(frame.contains("100.00"));
  CHECK(frame.contains("99.50"));
  CHECK_FALSE(frame.contains("99.00"));
  // Nothing fell off the bottom, and the footer says what happened.
  CHECK(frame.contains("depth (3, 2 fit this window)"));
  CHECK(frame.contains("r resync"));
}

TEST_CASE("render: fitting_depth splits the rows that are left between the two sides",
          "[viewer][render]") {
  const FeedView view = synced_view();
  UiState ui = ui_state();

  CHECK(fitting_depth(15, view, ui, Viewport{}) == 15);  // size unknown: as asked
  CHECK(fitting_depth(15, view, ui, Viewport{40, 120}) == 15);
  CHECK(fitting_depth(15, view, ui, Viewport{39, 120}) == 15);  // 9 + 2 * 15
  CHECK(fitting_depth(15, view, ui, Viewport{38, 120}) == 14);
  CHECK(fitting_depth(15, view, ui, Viewport{24, 80}) == 7);
  CHECK(fitting_depth(15, view, ui, Viewport{5, 80}) == 1);   // never none at all
  CHECK(fitting_depth(3, view, ui, Viewport{60, 120}) == 3);  // never more than asked

  ui.demo = true;  // the DEMO line takes a row
  CHECK(fitting_depth(15, view, ui, Viewport{24, 80}) == 7);
  CHECK(fitting_depth(15, view, ui, Viewport{39, 120}) == 14);
}

TEST_CASE("render: a narrow terminal gives up the size bars before anything else",
          "[viewer][render]") {
  const Frame wide = draw(synced_view(), ui_state(), 120);
  const Frame narrow = draw(synced_view(), ui_state(), 80);
  INFO(narrow.all());

  CHECK(bar_length(wide, " 99.00") == static_cast<std::size_t>(kBarWidth));
  // At 80 columns there is no room for bars, and the numbers and the trade tape are whole.
  CHECK(narrow.contains("100.50       2.00        2.00"));
  CHECK(narrow.contains("time (UTC)"));
  CHECK(narrow.contains("side"));
}
