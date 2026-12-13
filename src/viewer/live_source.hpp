#pragma once

// The live feed as a ViewSource. A thin adapter: everything interesting is in
// src/feed/live_feed.hpp.

#include "feed/live_feed.hpp"
#include "viewer/view_source.hpp"

#include <memory>
#include <string>

namespace fauxchange::viewer {

class LiveSource final : public ViewSource {
 public:
  explicit LiveSource(feed::LiveFeed& feed) : feed_(feed) {}

  [[nodiscard]] std::shared_ptr<const feed::FeedView> view() const override { return feed_.view(); }
  void request_resync() override { feed_.request_resync(); }
  void switch_symbol(const std::string& symbol) override { feed_.switch_symbol(symbol); }

 private:
  feed::LiveFeed& feed_;
};

}  // namespace fauxchange::viewer
