#pragma once

// Counters for the status bar: how many messages arrived per second lately, and how long a
// reconnect should wait. Both are plain arithmetic on values handed in by the caller, so
// they are deterministic and need no clock of their own.

#include "common/clock.hpp"

#include <chrono>
#include <cstddef>
#include <deque>

namespace fauxchange::feed {

/// Messages per second over a sliding window.
class RateMeter {
 public:
  explicit RateMeter(Duration window = std::chrono::seconds(5)) : window_(window) {}

  /// Notes one message received at `at`. Timestamps must not go backwards.
  void record(Timestamp at) { arrivals_.push_back(at); }

  /// The average rate over the window ending at `now`. Forgets arrivals older than that.
  [[nodiscard]] double per_second(Timestamp now) {
    while (!arrivals_.empty() && now - arrivals_.front() >= window_) {
      arrivals_.pop_front();
    }
    const double seconds = std::chrono::duration<double>(window_).count();
    return static_cast<double>(arrivals_.size()) / seconds;
  }

  [[nodiscard]] std::size_t in_window() const noexcept { return arrivals_.size(); }

 private:
  Duration window_;
  std::deque<Timestamp> arrivals_;
};

struct BackoffPolicy {
  std::chrono::milliseconds initial{500};
  std::chrono::milliseconds max{30000};
  /// A connection that stayed up at least this long resets the delay to `initial`.
  std::chrono::milliseconds stable_after{10000};
};

/// Exponential backoff for reconnects: initial, 2x, 4x, ... capped at max.
class Backoff {
 public:
  explicit Backoff(BackoffPolicy policy = {}) : policy_(policy), next_(policy.initial) {}

  /// The delay before the next attempt. Each call doubles the one after it, up to the cap.
  [[nodiscard]] std::chrono::milliseconds next() {
    const auto delay = next_;
    next_ = next_ * 2 > policy_.max ? policy_.max : next_ * 2;
    return delay;
  }

  /// Call when the connection that just ended had lasted `uptime`. A stable connection puts
  /// the delay back to the start; a short-lived one keeps it growing.
  void connection_ended(std::chrono::milliseconds uptime) {
    if (uptime >= policy_.stable_after) reset();
  }

  void reset() { next_ = policy_.initial; }

 private:
  BackoffPolicy policy_;
  std::chrono::milliseconds next_;
};

}  // namespace fauxchange::feed
