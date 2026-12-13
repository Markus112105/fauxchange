#pragma once

// Where the viewer gets its frames from: the live feed, or the demo replay.

#include "feed/feed_view.hpp"

#include <memory>
#include <string>

namespace fauxchange::viewer {

class ViewSource {
 public:
  virtual ~ViewSource() = default;

  /// The latest view. Never null, and never blocks for longer than a pointer copy: the
  /// renderer calls this once per frame.
  [[nodiscard]] virtual std::shared_ptr<const feed::FeedView> view() const = 0;

  /// The "r" key.
  virtual void request_resync() = 0;
  /// The "s" key.
  virtual void switch_symbol(const std::string& symbol) = 0;

 protected:
  ViewSource() = default;
  ViewSource(const ViewSource&) = default;
  ViewSource& operator=(const ViewSource&) = default;
};

}  // namespace fauxchange::viewer
