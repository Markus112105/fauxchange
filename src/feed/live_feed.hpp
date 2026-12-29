#pragma once

// LiveFeed: the running feed. It owns the two threads the design allows and the queue
// between them.
//
//   network thread   runs the WebSocket and REST clients. It stamps, parses and enqueues
//                    what arrives. It never touches the book.
//   feed thread      takes messages off the queue one at a time and hands them to a
//                    FeedDriver, which owns the book. After each batch it publishes a
//                    FeedView.
//
// Readers call view() from any thread and get the latest published FeedView. They never
// wait on the feed, and the feed never waits on them.
//
// LiveFeed runs on BookSync and the verifier, written by a coding agent at the owner's
// request on 2026-12-29. If a rewrite leaves part of them throwing NotImplemented,
// missing_owner_code() says which, and start() must not be called.

#include "common/clock.hpp"
#include "feed/feed_config.hpp"
#include "feed/feed_view.hpp"

#include <memory>
#include <string>

namespace fauxchange::feed {

class LiveFeed {
 public:
  /// `clock` must outlive the feed. Throws std::runtime_error if the TLS trust store cannot
  /// be loaded.
  LiveFeed(FeedConfig config, const Clock& clock);
  ~LiveFeed();

  LiveFeed(const LiveFeed&) = delete;
  LiveFeed& operator=(const LiveFeed&) = delete;

  /// Connects and starts following `symbol`. Call once.
  void start(const std::string& symbol);

  /// Disconnects and joins both threads. Safe to call twice.
  void stop();

  /// Throws the book away and syncs again. Returns immediately.
  void request_resync();

  /// Follows a different symbol from now on. Returns immediately.
  void switch_symbol(const std::string& symbol);

  /// The latest published view. Never null. Any thread.
  [[nodiscard]] std::shared_ptr<const FeedView> view() const;

  /// Empty when BookSync and the verifier are implemented, as they are now. Otherwise the
  /// message of the first NotImplemented they raise.
  [[nodiscard]] static std::string missing_owner_code();

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace fauxchange::feed
