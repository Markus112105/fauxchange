#pragma once

// What the viewer itself remembers between frames, and what a key press does to it. Pure:
// app.cpp feeds it keys and acts on the result.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange::viewer {

inline constexpr std::size_t kMinDepthLevels = 1;
/// The most rows per side. LiveFeed and the demo publish this many levels.
inline constexpr std::size_t kMaxDepthLevels = 50;

struct UiState {
  /// Rows shown on each side of the ladder.
  std::size_t depth_levels = 15;
  /// True in DEMO mode, which is stated on every frame.
  bool demo = false;
  /// What the demo is replaying, for the banner.
  std::string demo_source;
  /// The symbols the "s" key cycles through.
  std::vector<std::string> symbols;
  /// A one-line answer to the last key press, when it needs one.
  std::string hint;
};

enum class KeyAction {
  None,
  Quit,
  Resync,
  /// Switch to the symbol in `KeyResult::symbol`.
  SwitchSymbol,
};

struct KeyResult {
  KeyAction action = KeyAction::None;
  std::string symbol;
};

/// Applies one typed character. `current_symbol` is the symbol on screen.
///
///   q        quit
///   + or =   one more depth level (= is the same key without shift)
///   - or _   one fewer
///   s        the next symbol in `ui.symbols`, wrapping around
///   r        force a resync
[[nodiscard]] KeyResult on_key(UiState& ui, std::string_view key, std::string_view current_symbol);

}  // namespace fauxchange::viewer
