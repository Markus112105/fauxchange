// What each key does to the viewer's state.

#include "viewer/ui_state.hpp"

#include <catch2/catch_test_macros.hpp>

using fauxchange::viewer::KeyAction;
using fauxchange::viewer::KeyResult;
using fauxchange::viewer::kMaxDepthLevels;
using fauxchange::viewer::kMinDepthLevels;
using fauxchange::viewer::on_key;
using fauxchange::viewer::UiState;

namespace {

UiState three_symbols() {
  UiState ui;
  ui.depth_levels = 15;
  ui.symbols = {"BTCUSDT", "ETHUSDT", "SOLUSDT"};
  return ui;
}

}  // namespace

TEST_CASE("keys: q quits", "[viewer][keys]") {
  UiState ui = three_symbols();

  CHECK(on_key(ui, "q", "BTCUSDT").action == KeyAction::Quit);
  CHECK(on_key(ui, "Q", "BTCUSDT").action == KeyAction::Quit);
}

TEST_CASE("keys: plus and minus change the depth by one level", "[viewer][keys]") {
  UiState ui = three_symbols();

  CHECK(on_key(ui, "+", "BTCUSDT").action == KeyAction::None);
  CHECK(ui.depth_levels == 16);
  CHECK(on_key(ui, "-", "BTCUSDT").action == KeyAction::None);
  CHECK(on_key(ui, "-", "BTCUSDT").action == KeyAction::None);
  CHECK(ui.depth_levels == 14);

  SECTION("the unshifted and shifted versions of the same keys work too") {
    static_cast<void>(on_key(ui, "=", "BTCUSDT"));
    CHECK(ui.depth_levels == 15);
    static_cast<void>(on_key(ui, "_", "BTCUSDT"));
    CHECK(ui.depth_levels == 14);
  }
}

TEST_CASE("keys: the depth stays within its limits", "[viewer][keys]") {
  UiState ui = three_symbols();

  ui.depth_levels = kMaxDepthLevels;
  static_cast<void>(on_key(ui, "+", "BTCUSDT"));
  CHECK(ui.depth_levels == kMaxDepthLevels);

  ui.depth_levels = kMinDepthLevels;
  static_cast<void>(on_key(ui, "-", "BTCUSDT"));
  CHECK(ui.depth_levels == kMinDepthLevels);
}

TEST_CASE("keys: s moves to the next configured symbol and wraps around", "[viewer][keys]") {
  UiState ui = three_symbols();

  KeyResult result = on_key(ui, "s", "BTCUSDT");
  CHECK(result.action == KeyAction::SwitchSymbol);
  CHECK(result.symbol == "ETHUSDT");

  result = on_key(ui, "s", "ETHUSDT");
  CHECK(result.symbol == "SOLUSDT");

  result = on_key(ui, "s", "SOLUSDT");
  CHECK(result.action == KeyAction::SwitchSymbol);
  CHECK(result.symbol == "BTCUSDT");

  // A symbol that is somehow not in the list goes back to the first.
  CHECK(on_key(ui, "s", "DOGEUSDT").symbol == "BTCUSDT");
}

TEST_CASE("keys: s with one symbol does nothing and says why", "[viewer][keys]") {
  UiState ui;
  ui.symbols = {"BTCUSDT"};

  CHECK(on_key(ui, "s", "BTCUSDT").action == KeyAction::None);
  CHECK(ui.hint == "only one symbol is configured");

  ui.demo = true;
  CHECK(on_key(ui, "s", "BTCUSDT").action == KeyAction::None);
  CHECK(ui.hint == "the demo recording holds one symbol");

  // The hint is an answer to one key press. The next key clears it.
  static_cast<void>(on_key(ui, "+", "BTCUSDT"));
  CHECK(ui.hint.empty());
}

TEST_CASE("keys: r asks for a resync", "[viewer][keys]") {
  UiState ui = three_symbols();

  CHECK(on_key(ui, "r", "BTCUSDT").action == KeyAction::Resync);
  CHECK(on_key(ui, "R", "BTCUSDT").action == KeyAction::Resync);
}

TEST_CASE("keys: other keys do nothing", "[viewer][keys]") {
  UiState ui = three_symbols();

  for (const char* key : {"x", "1", " ", "?", ""}) {
    CHECK(on_key(ui, key, "BTCUSDT").action == KeyAction::None);
  }
  CHECK(ui.depth_levels == 15);
}
