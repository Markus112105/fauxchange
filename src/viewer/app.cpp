#include "viewer/app.hpp"

#include "viewer/render.hpp"

#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/screen/terminal.hpp>

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

namespace fauxchange::viewer {

void run_app(ViewSource& source, UiState ui, int frames_per_second) {
  using SteadyClock = std::chrono::steady_clock;
  const auto frame =
      std::chrono::nanoseconds(std::chrono::seconds(1)) / std::clamp(frames_per_second, 1, 60);

  ftxui::App screen = ftxui::App::FullscreenAlternateScreen();
  // Let the handler below see Ctrl-C. By default FTXUI ends the process with SIGINT, which
  // would skip the orderly shutdown of the feed.
  screen.ForceHandleCtrlC(false);

  const ftxui::Component frame_renderer = ftxui::Renderer([&] {
    const ftxui::Dimensions terminal = ftxui::Terminal::Size();
    return render(*source.view(), ui, Viewport{terminal.dimy, terminal.dimx});
  });

  const ftxui::Component root = ftxui::CatchEvent(frame_renderer, [&](const ftxui::Event& event) {
    // Ctrl-C quits the same way "q" does, so the feed is shut down in order.
    if (event == ftxui::Event::CtrlC) {
      screen.Exit();
      return true;
    }
    if (!event.is_character()) return false;
    KeyResult result = on_key(ui, event.character(), source.view()->symbol);
    switch (result.action) {
      case KeyAction::Quit:
        screen.Exit();
        break;
      case KeyAction::Resync:
        source.request_resync();
        break;
      case KeyAction::SwitchSymbol:
        source.switch_symbol(result.symbol);
        break;
      case KeyAction::None:
        break;
    }
    return true;
  });

  ftxui::Loop loop(&screen, root);
  auto next_frame = SteadyClock::now();
  while (!loop.HasQuitted()) {
    // A custom event marks the frame as out of date, so RunOnce() redraws even when no key
    // was pressed. RunOnce() handles whatever input is waiting and returns; it never blocks.
    screen.PostEvent(ftxui::Event::Custom);
    loop.RunOnce();

    next_frame += frame;
    const auto now = SteadyClock::now();
    // After a stall (a suspended process, a slow terminal) carry on from now, without a
    // burst of frames to catch up.
    if (next_frame < now) next_frame = now;
    std::this_thread::sleep_until(next_frame);
  }
}

}  // namespace fauxchange::viewer
