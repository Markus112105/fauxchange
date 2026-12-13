#include "common/clock.hpp"

#include <stdexcept>

namespace fauxchange {

Timestamp SystemClock::now() const {
  const auto since_epoch = std::chrono::system_clock::now().time_since_epoch();
  return Timestamp::from_micros(std::chrono::duration_cast<Duration>(since_epoch).count());
}

void VirtualClock::advance(Duration by) {
  if (by < Duration::zero()) {
    throw std::invalid_argument("VirtualClock::advance: duration must not be negative");
  }
  now_ = now_ + by;
}

void VirtualClock::set(Timestamp to) {
  if (to < now_) {
    throw std::invalid_argument("VirtualClock::set: time must not move backwards");
  }
  now_ = to;
}

}  // namespace fauxchange
