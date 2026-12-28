#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace fauxchange::engine {

/// Thrown by every engine method that has not been written yet, and by OrderBook::add for
/// every kind of order it does not handle yet. The message is what the unit tests and the
/// benchmark print, so it says what is missing and who writes it. `function` names the
/// method and, where only a part of the method is missing, that part.
class NotImplemented : public std::logic_error {
 public:
  explicit NotImplemented(std::string_view function)
      : std::logic_error("TODO(phase-1): " + std::string(function) +
                         " is not implemented yet. The matching engine is written by the "
                         "project owner; see docs/PLAN.md, Phase 1.") {}
};

}  // namespace fauxchange::engine
