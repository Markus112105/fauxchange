#pragma once

// The interactive viewer: a full-screen terminal UI that redraws at a fixed frame rate.
//
// The UI thread does three things per frame: take the latest FeedView from the source (a
// pointer copy), draw it, and handle any keys. It then sleeps until the next frame. It never
// waits on the feed, and the feed never waits on it.

#include "viewer/ui_state.hpp"
#include "viewer/view_source.hpp"

namespace fauxchange::viewer {

/// Runs the UI until the user quits. Must be called from a process attached to a terminal.
/// `frames_per_second` is clamped to 1..60.
void run_app(ViewSource& source, UiState ui, int frames_per_second);

}  // namespace fauxchange::viewer
