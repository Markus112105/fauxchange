#include "viewer/ui_state.hpp"

#include <algorithm>

namespace fauxchange::viewer {

KeyResult on_key(UiState& ui, std::string_view key, std::string_view current_symbol) {
  ui.hint.clear();
  if (key == "q" || key == "Q") return {KeyAction::Quit, {}};
  if (key == "r" || key == "R") return {KeyAction::Resync, {}};

  if (key == "+" || key == "=") {
    ui.depth_levels = std::min(kMaxDepthLevels, ui.depth_levels + 1);
    return {};
  }
  if (key == "-" || key == "_") {
    ui.depth_levels = std::max(kMinDepthLevels, ui.depth_levels > 0 ? ui.depth_levels - 1 : 0);
    return {};
  }

  if (key == "s" || key == "S") {
    if (ui.symbols.size() < 2) {
      ui.hint = ui.demo ? "the demo recording holds one symbol" : "only one symbol is configured";
      return {};
    }
    const auto here = std::find(ui.symbols.begin(), ui.symbols.end(), current_symbol);
    // A symbol that is not in the list (which should not happen) goes to the first one.
    const std::size_t next =
        here == ui.symbols.end()
            ? 0
            : (static_cast<std::size_t>(here - ui.symbols.begin()) + 1) % ui.symbols.size();
    return {KeyAction::SwitchSymbol, ui.symbols[next]};
  }
  return {};
}

}  // namespace fauxchange::viewer
