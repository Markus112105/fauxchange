#pragma once

// Published<T>: the newest value from one writer thread, readable from any thread.
//
// The writer builds a complete value and swaps it in; a reader takes a shared pointer to
// whatever is current. Both hold the lock only for a pointer copy, so a slow reader cannot
// hold up the writer. This is how the feed thread hands FeedViews to the renderer.

#include <memory>
#include <mutex>
#include <utility>

namespace fauxchange::feed {

template <class T>
class Published {
 public:
  Published() : current_(std::make_shared<const T>()) {}

  void set(T value) {
    auto next = std::make_shared<const T>(std::move(value));
    const std::lock_guard lock(mutex_);
    current_.swap(next);
  }

  /// The most recently published value. Never null.
  [[nodiscard]] std::shared_ptr<const T> get() const {
    const std::lock_guard lock(mutex_);
    return current_;
  }

 private:
  mutable std::mutex mutex_;
  std::shared_ptr<const T> current_;
};

}  // namespace fauxchange::feed
