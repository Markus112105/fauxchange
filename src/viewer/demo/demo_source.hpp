#pragma once

// TEMPORARY. DEMO MODE ONLY. DELETE THIS WHEN PHASE V IS DONE.
//
// DemoSource runs a DemoReplay against the real clock on its own thread and publishes its
// views, so the viewer can draw a demo the same way it draws the live feed.

#include "common/clock.hpp"
#include "feed/feed_view.hpp"
#include "feed/fixture.hpp"
#include "feed/published.hpp"
#include "viewer/demo/demo_replay.hpp"
#include "viewer/view_source.hpp"

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <thread>

namespace fauxchange::viewer::demo {

class DemoSource final : public ViewSource {
 public:
  /// `clock` must outlive the source. Throws feed::FixtureError if the fixture is empty.
  DemoSource(feed::Fixture fixture, std::size_t trade_tape_size, const Clock& clock);
  ~DemoSource() override;

  DemoSource(const DemoSource&) = delete;
  DemoSource& operator=(const DemoSource&) = delete;

  void start();
  void stop();

  [[nodiscard]] std::shared_ptr<const feed::FeedView> view() const override;
  void request_resync() override;
  /// A recording holds one symbol, so there is nothing to switch to.
  void switch_symbol(const std::string& symbol) override;

 private:
  void run();

  const Clock& clock_;
  DemoReplay replay_;
  feed::Published<feed::FeedView> published_;
  std::atomic<bool> stopping_{false};
  std::atomic<bool> resync_requested_{false};
  std::thread thread_;
};

}  // namespace fauxchange::viewer::demo
