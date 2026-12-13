// TEMPORARY. DEMO MODE ONLY. See demo_source.hpp.

#include "viewer/demo/demo_source.hpp"

#include "viewer/ui_state.hpp"

#include <chrono>
#include <utility>

namespace fauxchange::viewer::demo {

namespace {

// How often the replay is moved forward. Finer than a frame, so the picture never lags.
constexpr std::chrono::milliseconds kStep{10};

}  // namespace

DemoSource::DemoSource(feed::Fixture fixture, std::size_t trade_tape_size, const Clock& clock)
    : clock_(clock), replay_(std::move(fixture), trade_tape_size) {
  published_.set(replay_.view(kMaxDepthLevels));
}

DemoSource::~DemoSource() {
  stop();
}

void DemoSource::start() {
  if (thread_.joinable()) return;
  thread_ = std::thread([this] { run(); });
}

void DemoSource::stop() {
  stopping_ = true;
  if (thread_.joinable()) thread_.join();
}

void DemoSource::run() {
  const Timestamp started_at = clock_.now();
  while (!stopping_) {
    if (resync_requested_.exchange(false)) replay_.request_resync();
    replay_.advance_to(clock_.now() - started_at);
    published_.set(replay_.view(kMaxDepthLevels));
    std::this_thread::sleep_for(kStep);
  }
}

std::shared_ptr<const feed::FeedView> DemoSource::view() const {
  return published_.get();
}

void DemoSource::request_resync() {
  resync_requested_ = true;
}

void DemoSource::switch_symbol(const std::string&) {}

}  // namespace fauxchange::viewer::demo
