#pragma once

// TEMPORARY. DEMO MODE ONLY. DELETE THIS WHEN PHASE V IS DONE.
//
// DemoReplay plays a fixture file back at the speed it was recorded, through the
// PlaceholderBook, and produces FeedViews for the viewer to draw. It was written so the UI
// could be developed and screenshotted before BookSync and the verifier existed, and it does
// not use them.
//
// Nothing it shows is verified. The sync states it reports are a script that walks the UI
// through all four of them, not the result of any checking:
//
//   INITIALIZING   from the start of the recording until its first snapshot
//   SYNCED         while the recording plays
//   OUT_OF_SYNC    for a few seconds after the recording ends, before it starts over
//   RESYNCING      for a few seconds after "r" is pressed, before it starts over
//
// It never reports a match rate, because nothing is measured.
//
// DemoReplay is pure: time is passed in, so a test can step through a recording instantly.
// DemoSource (demo_source.hpp) runs it against the real clock.

#include "common/clock.hpp"
#include "feed/feed_view.hpp"
#include "feed/fixture.hpp"
#include "feed/rate_meter.hpp"
#include "feed/types.hpp"
#include "viewer/demo/placeholder_book.hpp"

#include <chrono>
#include <cstddef>
#include <deque>

namespace fauxchange::viewer::demo {

class DemoReplay {
 public:
  /// How long the end-of-recording state is shown before the replay starts over.
  static constexpr Duration kEndPause = std::chrono::seconds(3);
  /// How long RESYNCING is shown after a requested resync.
  static constexpr Duration kResyncPause = std::chrono::seconds(2);

  /// Throws feed::FixtureError if the fixture has no records.
  DemoReplay(feed::Fixture fixture, std::size_t trade_tape_size);

  /// Plays the recording forward to `elapsed` since the demo began. Time never goes back.
  void advance_to(Duration elapsed);

  /// The "r" key: show RESYNCING, then start the recording over.
  void request_resync();

  [[nodiscard]] feed::FeedView view(std::size_t max_levels);

 private:
  enum class Phase { Playing, Ended, Resyncing };

  void begin_loop(Duration at);
  void play(const feed::FixtureRecord& record);
  [[nodiscard]] Timestamp recording_time() const;

  const feed::Fixture fixture_;
  const std::size_t trade_tape_size_;
  const Timestamp first_record_at_;
  const Duration length_;

  Phase phase_ = Phase::Playing;
  Duration now_{0};
  Duration loop_started_at_{0};
  Duration pause_until_{0};
  std::size_t next_record_ = 0;
  bool have_book_ = false;
  std::size_t loops_ = 0;

  PlaceholderBook book_;
  std::deque<feed::PublicTrade> trades_;
  feed::RateMeter rate_;
};

}  // namespace fauxchange::viewer::demo
