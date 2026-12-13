#pragma once

// The hand-off between network threads and the one thread that owns the book.
//
// Any thread may push. One consumer pops. The queue is unbounded on purpose: dropping a depth
// diff would punch a hole in the update IDs and force a resync, which is worse than using
// memory for a moment. high_water_mark() shows how far the consumer has ever fallen behind.

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

namespace fauxchange::feed {

template <class T>
class MessageQueue {
 public:
  /// Appends a message. Messages pushed after close() are dropped.
  void push(T value) {
    {
      const std::lock_guard lock(mutex_);
      if (closed_) return;
      items_.push_back(std::move(value));
      if (items_.size() > high_water_mark_) high_water_mark_ = items_.size();
    }
    ready_.notify_one();
  }

  /// Removes the oldest message, waiting up to `timeout` for one to arrive. Returns nothing on
  /// timeout, or when the queue is closed and empty.
  [[nodiscard]] std::optional<T> pop(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    ready_.wait_for(lock, timeout, [this] { return !items_.empty() || closed_; });
    return take(lock);
  }

  /// Removes the oldest message if there is one. Never waits.
  [[nodiscard]] std::optional<T> try_pop() {
    std::unique_lock lock(mutex_);
    return take(lock);
  }

  /// Wakes the consumer and refuses further pushes. Messages already queued can still be
  /// popped.
  void close() {
    {
      const std::lock_guard lock(mutex_);
      closed_ = true;
    }
    ready_.notify_all();
  }

  [[nodiscard]] bool closed() const {
    const std::lock_guard lock(mutex_);
    return closed_;
  }

  [[nodiscard]] std::size_t size() const {
    const std::lock_guard lock(mutex_);
    return items_.size();
  }

  /// The largest number of messages that were ever waiting at once.
  [[nodiscard]] std::size_t high_water_mark() const {
    const std::lock_guard lock(mutex_);
    return high_water_mark_;
  }

 private:
  std::optional<T> take(std::unique_lock<std::mutex>&) {
    if (items_.empty()) return std::nullopt;
    std::optional<T> value(std::move(items_.front()));
    items_.pop_front();
    return value;
  }

  mutable std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<T> items_;
  std::size_t high_water_mark_ = 0;
  bool closed_ = false;
};

}  // namespace fauxchange::feed
