#include "viewer/render.hpp"

#include "feed/sync_state.hpp"
#include "viewer/format.hpp"
#include "viewer/ladder.hpp"

#include <ftxui/screen/color.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace fauxchange::viewer {

namespace {

using ftxui::bgcolor;
using ftxui::bold;
using ftxui::Color;
using ftxui::color;
using ftxui::dim;
using ftxui::Element;
using ftxui::Elements;
using ftxui::filler;
using ftxui::hbox;
using ftxui::inverted;
using ftxui::separator;
using ftxui::text;
using ftxui::vbox;
using ftxui::window;

// Column widths. With no size bars the whole frame is 80 columns wide.
constexpr std::size_t kPriceWidth = 12;
constexpr std::size_t kSizeWidth = 11;
constexpr std::size_t kCumulativeWidth = 12;
constexpr std::size_t kTradeTimeWidth = 13;
constexpr std::size_t kTradePriceWidth = 11;
constexpr std::size_t kTradeSizeWidth = 10;
constexpr std::size_t kTradeSideWidth = 6;
constexpr const char* kFullBlock = "█";

const Color kAskColor = Color::Red;
const Color kBidColor = Color::Green;

// --- Status -----------------------------------------------------------------------------

Color state_color(feed::SyncState state) {
  switch (state) {
    case feed::SyncState::Initializing:
      return Color::Blue;
    case feed::SyncState::Synced:
      return Color::Green;
    case feed::SyncState::OutOfSync:
      return Color::Red;
    case feed::SyncState::Resyncing:
      return Color::Yellow;
  }
  return Color::Red;
}

// Whether the book may be drawn as live. Every condition has to hold: the feed says the
// book is trusted, the state is SYNCED, and the feed is still running. A view that gets
// only some of these right is drawn as stale.
bool is_live(const feed::FeedView& view) {
  return view.trustworthy && view.state == feed::SyncState::Synced && !view.stopped;
}

// The badge always spells the state out. The color is a second cue, never the only one. A
// feed that has stopped has no state worth showing: whatever it last said is out of date.
Element state_badge(const feed::FeedView& view) {
  if (view.stopped) {
    return text(" STOPPED ") | bold | color(Color::White) | bgcolor(Color::Red);
  }
  return text(" " + std::string(feed::to_string(view.state)) + " ") | bold | color(Color::Black) |
         bgcolor(state_color(view.state));
}

// Why a book that is not live is not live, for the banner over it.
std::string why_stale(const feed::FeedView& view) {
  if (view.stopped) return "feed stopped";
  if (view.state == feed::SyncState::Synced) return "not trusted";
  return std::string(feed::to_string(view.state));
}

std::string percent(const std::optional<int>& value) {
  return value ? std::to_string(*value) + "%" : "n/a";
}

Element match_rate(const feed::FeedView& view, const UiState& ui) {
  if (!view.match) {
    // No number is shown that was not measured. The demo never measures one.
    Element none = text(ui.demo ? "match n/a (demo)" : "match n/a");
    return view.stopped ? none | dim : none;
  }
  const feed::MatchRate& match = *view.match;
  const std::string numbers = "match bid " + percent(match.bid_percent) + " ask " +
                              percent(match.ask_percent) + " (top " +
                              std::to_string(match.compare_levels);
  // A rate measured on a book that has since been rebuilt, or by a feed that has since
  // stopped, is history, and is shown as such.
  if (!match.of_current_book) return text(numbers + ", before resync)") | dim;
  if (view.stopped) return text(numbers + ", at the end)") | dim;
  // The check passed and then something else ended the trust in that book. A failed check is
  // different: it is the reason, and stays marked as one below.
  if (match.passed && !is_live(view)) return text(numbers + ", before desync)") | dim;
  Element element = text(numbers + ")");
  return match.passed ? element : element | color(Color::Red) | bold;
}

// The time the view was made. In the demo it is the recording's clock, not the wall's. A
// stopped feed's clock is the time of its last view, and is drawn as old like the rest.
Element clock_element(const feed::FeedView& view, const UiState& ui) {
  const std::string clock = format_clock(view.as_of) + " UTC ";
  if (ui.demo) return text("recorded " + clock);
  if (view.stopped) return text("last update " + clock) | dim;
  return text(clock);
}

// How an age is worded. A stopped feed's view is frozen, so its ages are measured from the
// last update (the time in the header) and not from now: "ago" would be untrue.
std::string_view age_suffix(const feed::FeedView& view) {
  return view.stopped ? " earlier" : " ago";
}

std::string reconciled(const feed::FeedView& view) {
  std::string text = view.match ? "reconciled " + format_age(view.as_of - view.match->at) +
                                      std::string(age_suffix(view))
                                : std::string("reconciled never");
  // Checks that were attempted and could not be lined up with the book. Without this a
  // book that is never compared would look the same as one nobody tried to compare.
  if (view.reconciles_misaligned > 0) {
    text += " | " + std::to_string(view.reconciles_misaligned) +
            (view.reconciles_misaligned == 1 ? " check" : " checks") + " not aligned";
  }
  return text;
}

// Marks the one part of a line that gives up its width when the terminal is too narrow for
// the whole line. Without it the layout takes a little from every part, which turns
// "reconnects 4" into "reconnect".
const auto cut_first = ftxui::flex_shrink;

// The first status line: the state, and how the book compares with the exchange.
Element status_bar(const feed::FeedView& view, const UiState& ui) {
  return hbox({
      state_badge(view),
      text("  "),
      match_rate(view, ui),
      // Once the feed has stopped this line no longer changes, and is drawn as old.
      (view.stopped ? text(" | " + reconciled(view)) | dim : text(" | " + reconciled(view))) |
          cut_first,
  });
}

// The second status line: the stream's counters, then what last went wrong, then anything
// the feed has to say. The order is by how much a narrow terminal can afford to lose.
Element detail_line(const feed::FeedView& view, const UiState& ui) {
  if (ui.demo) {
    // The demo has no connection and verifies nothing, so it shows no reconnect count and
    // no desync record: only the rate at which the recording is being replayed.
    std::string line = " " + format_rate(view.messages_per_second) + " msg/s replayed";
    if (!view.notice.empty()) line += " | " + view.notice;
    return text(line) | dim;
  }
  Elements parts;
  if (view.stopped) {
    // The counters froze when the feed stopped. They are kept, as what was last known.
    parts.push_back(text(" " + format_rate(view.messages_per_second) + " msg/s at the end") | dim);
    parts.push_back(text(" | reconnects " + std::to_string(view.reconnects)) | dim);
  } else {
    parts.push_back(text(" " + format_rate(view.messages_per_second) + " msg/s"));
    parts.push_back(text(" | reconnects " + std::to_string(view.reconnects)));
  }
  if (!view.connected) parts.push_back(text(" | not connected") | color(Color::Red));
  if (view.parse_errors > 0) {
    parts.push_back(text(" | unparsed messages " + std::to_string(view.parse_errors)) |
                    color(Color::Red));
  }
  std::string rest;
  if (view.last_desync) {
    rest = " | last desync: " + std::string(feed::to_string(view.last_desync->cause)) + ", " +
           format_age(view.as_of - view.last_desync->at) + std::string(age_suffix(view)) + " (" +
           std::to_string(view.desync_total) + " in all)";
  } else {
    rest = " | no desync so far";
  }
  if (!view.notice.empty()) rest += " | " + view.notice;
  parts.push_back(text(rest) | dim | cut_first);
  return hbox(std::move(parts));
}

// --- Numbers ----------------------------------------------------------------------------

// The digits after the decimal point used for every price and every size on the frame, so
// the ladder and the trade tape agree and the columns hold still.
struct Decimals {
  int price = 0;
  int quantity = 0;
};

Decimals decimals_for(const Ladder& ladder, const feed::FeedView& view) {
  Decimals decimals{ladder.price_decimals, ladder.quantity_decimals};
  for (const feed::PublicTrade& trade : view.trades) {
    decimals.price = std::max(decimals.price, needed_decimals(trade.price.raw()));
    decimals.quantity = std::max(decimals.quantity, needed_decimals(trade.quantity.raw()));
  }
  return decimals;
}

// --- Ladder -----------------------------------------------------------------------------

// Columns the frame needs besides the size bars: the ladder's three number columns, a gap,
// its border, and a trade tape wide enough to read.
constexpr int kColumnsWithoutBars =
    static_cast<int>(kPriceWidth + kSizeWidth + kCumulativeWidth) + 1 + 2 +
    static_cast<int>(kTradeTimeWidth + kTradePriceWidth + kTradeSizeWidth + kTradeSideWidth) + 2;

// A narrow terminal gets shorter bars, so the trade tape keeps its columns.
int bar_width(Viewport viewport) {
  if (viewport.columns <= 0) return kBarWidth;
  return std::clamp(viewport.columns - kColumnsWithoutBars, 0, kBarWidth);
}

std::string bar(Quantity quantity, Quantity largest, int width) {
  std::string cells;
  const int filled = bar_cells(quantity, largest, width);
  for (int i = 0; i < filled; ++i)
    cells += kFullBlock;
  for (int i = filled; i < width; ++i)
    cells += ' ';
  return cells;
}

Element ladder_row(const LadderRow& row, const Ladder& ladder, Decimals decimals, Color side_color,
                   int bars) {
  return hbox({
      text(pad_left(format_fixed(row.price.raw(), decimals.price), kPriceWidth)) |
          color(side_color),
      text(pad_left(format_fixed(row.quantity.raw(), decimals.quantity), kSizeWidth)),
      text(pad_left(format_fixed(row.cumulative.raw(), decimals.quantity), kCumulativeWidth)),
      text(" "),
      text(bar(row.quantity, ladder.largest, bars)) | color(side_color),
  });
}

Element empty_row() {
  return text("");
}

// A spread or a mid price can need a digit more than any single price does.
std::string spread_number(const std::optional<Price>& value, Decimals decimals) {
  if (!value) return "n/a";
  return format_fixed(value->raw(), std::max(decimals.price, needed_decimals(value->raw())));
}

Element spread_line(const Ladder& ladder, Decimals decimals) {
  return text(" spread " + spread_number(ladder.spread, decimals) + "   mid " +
              spread_number(ladder.mid, decimals)) |
         bold;
}

Element ladder_panel(const feed::FeedView& view, const Ladder& ladder, Decimals decimals,
                     std::size_t depth, Viewport viewport) {
  const int bars = bar_width(viewport);
  const std::size_t width =
      kPriceWidth + kSizeWidth + kCumulativeWidth + 1 + static_cast<std::size_t>(bars);

  Elements rows;
  // Asks above, worst at the top, so the best ask sits right above the spread line. Blank
  // rows fill the top when the side is short, which keeps the spread line where it is.
  for (std::size_t i = ladder.asks.size(); i < depth; ++i) {
    rows.push_back(empty_row());
  }
  for (auto row = ladder.asks.rbegin(); row != ladder.asks.rend(); ++row) {
    rows.push_back(ladder_row(*row, ladder, decimals, kAskColor, bars));
  }
  rows.push_back(spread_line(ladder, decimals));
  // Bids below, best at the top.
  for (const LadderRow& row : ladder.bids) {
    rows.push_back(ladder_row(row, ladder, decimals, kBidColor, bars));
  }
  for (std::size_t i = ladder.bids.size(); i < depth; ++i) {
    rows.push_back(empty_row());
  }
  Element body = vbox(std::move(rows));

  const std::string columns =
      pad_right(pad_left("price", kPriceWidth) + pad_left("size", kSizeWidth) +
                    pad_left("total", kCumulativeWidth),
                width);
  if (is_live(view)) {
    return window(text(" ORDER BOOK "), vbox({text(columns) | dim, std::move(body)}));
  }

  // A book that is not known to follow the exchange is never drawn as if it did: the rows
  // are dimmed, and the panel says so in words for terminals that do not render dim. The
  // warning takes the place of the column titles, so the ladder does not move when it
  // appears.
  const std::string why = " " + std::string(kStaleMarker) + ": " + why_stale(view) + ", not live";
  const Color banner =
      view.state == feed::SyncState::Synced ? Color(Color::Red) : state_color(view.state);
  return window(text(" ORDER BOOK - " + std::string(kStaleMarker) + " ") | bold,
                vbox({
                    text(pad_right(why, width)) | bold | color(Color::Black) | bgcolor(banner),
                    std::move(body) | dim,
                }));
}

// --- Trade tape -------------------------------------------------------------------------

Element trade_panel(const feed::FeedView& view, Decimals decimals, std::size_t depth) {
  Elements rows;
  rows.push_back(text(pad_right("time (UTC)", kTradeTimeWidth) +
                      pad_left("price", kTradePriceWidth) + pad_left("size", kTradeSizeWidth) +
                      pad_left("side", kTradeSideWidth)) |
                 dim);
  // As tall as the ladder: two sides and the spread line.
  const std::size_t capacity = depth * 2 + 1;
  for (std::size_t i = 0; i < view.trades.size() && i < capacity; ++i) {
    const feed::PublicTrade& trade = view.trades[i];
    // When the buyer was the resting order, the trade was a sell hitting the bid.
    const bool sell = trade.buyer_is_maker;
    rows.push_back(
        hbox({
            text(pad_right(format_clock_millis(trade.trade_time), kTradeTimeWidth)),
            text(pad_left(format_fixed(trade.price.raw(), decimals.price), kTradePriceWidth)),
            text(pad_left(format_fixed(trade.quantity.raw(), decimals.quantity), kTradeSizeWidth)),
            text(pad_left(sell ? "SELL" : "BUY", kTradeSideWidth)) | bold,
        }) |
        color(sell ? kAskColor : kBidColor));
  }
  if (view.trades.empty()) rows.push_back(text(" no trades yet") | dim);
  return window(text(" TRADES "), vbox(std::move(rows)));
}

// --- Frame ------------------------------------------------------------------------------

Element header(const feed::FeedView& view, const UiState& ui) {
  Elements parts = {
      text(" fauxchange viewer ") | bold,
      text(" " + view.symbol + " @ " + view.exchange + " "),
      filler(),
      clock_element(view, ui),
  };
  if (ui.demo) {
    parts.push_back(text(" DEMO ") | bold | color(Color::Black) | bgcolor(Color::Yellow));
  }
  return hbox(std::move(parts));
}

Element footer(const UiState& ui, std::size_t shown_depth) {
  std::string keys = " q quit   +/- depth (" + std::to_string(ui.depth_levels);
  if (shown_depth < ui.depth_levels) {
    keys += ", " + std::to_string(shown_depth) + " fit this window";
  }
  keys += ")   s symbol   r resync";
  if (!ui.hint.empty()) keys += "   |  " + ui.hint;
  return text(keys) | dim;
}

}  // namespace

std::size_t fitting_depth(std::size_t wanted, const feed::FeedView& view, const UiState& ui,
                          Viewport viewport) {
  if (viewport.rows <= 0) return wanted;
  // Header, separator, two status lines, footer; then the ladder panel's two borders, its
  // title row, and the spread line.
  int fixed_rows = 5 + 4;
  if (ui.demo) ++fixed_rows;
  if (view.stopped) ++fixed_rows;
  const int per_side = (viewport.rows - fixed_rows) / 2;
  return std::clamp<std::size_t>(per_side > 0 ? static_cast<std::size_t>(per_side) : 0, 1,
                                 std::max<std::size_t>(wanted, 1));
}

ftxui::Element render(const feed::FeedView& view, const UiState& ui, Viewport viewport) {
  const std::size_t depth = fitting_depth(ui.depth_levels, view, ui, viewport);

  Elements rows;
  rows.push_back(header(view, ui));
  if (ui.demo) {
    // The warning comes first so a narrow terminal cuts the file name, not the warning.
    rows.push_back(text(" DEMO MODE - not live, not verified. Replaying " + ui.demo_source +
                        " through a placeholder book.") |
                   bold | color(Color::Yellow));
  }
  if (view.stopped) {
    rows.push_back(text(" FEED STOPPED: " + view.notice + " ") | bold | color(Color::White) |
                   bgcolor(Color::Red));
  }
  rows.push_back(separator());
  rows.push_back(status_bar(view, ui));
  rows.push_back(detail_line(view, ui));
  const Ladder ladder = build_ladder(view.book, depth);
  const Decimals decimals = decimals_for(ladder, view);
  rows.push_back(hbox({ladder_panel(view, ladder, decimals, depth, viewport),
                       trade_panel(view, decimals, depth) | ftxui::flex}));
  rows.push_back(footer(ui, depth));
  return vbox(std::move(rows));
}

}  // namespace fauxchange::viewer
