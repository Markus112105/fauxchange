#pragma once

// Drawing. render() turns one FeedView and the UI state into an FTXUI element tree. It is a
// pure function of its arguments: no clock, no I/O, no state of its own, so a test can render
// to an off-screen Screen and read the cells back.

#include "feed/feed_view.hpp"
#include "viewer/ui_state.hpp"

#include <ftxui/dom/elements.hpp>

#include <cstddef>

namespace fauxchange::viewer {

/// The marker that appears on the ladder whenever the book is not trustworthy. Tests look
/// for it, and so should anyone reading a screenshot.
inline constexpr const char* kStaleMarker = "STALE";

/// The width of a size bar in cells, when the terminal is wide enough for it.
inline constexpr int kBarWidth = 16;

/// The size of the terminal being drawn into. Zero means unknown, which is treated as
/// "large enough for everything".
struct Viewport {
  int rows = 0;
  int columns = 0;
};

/// How many ladder rows per side fit in `viewport` when `wanted` were asked for. The frame
/// around the ladder takes a fixed number of rows; what is left is split between asks and
/// bids, so a short terminal shows fewer levels of both rather than asks only. At least 1.
[[nodiscard]] std::size_t fitting_depth(std::size_t wanted, const feed::FeedView& view,
                                        const UiState& ui, Viewport viewport);

[[nodiscard]] ftxui::Element render(const feed::FeedView& view, const UiState& ui,
                                    Viewport viewport = {});

}  // namespace fauxchange::viewer
