#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace fauxchange::engine {

/// Thrown by every engine method that has not been written yet. The message is what the unit
/// tests and the benchmark print, so it says what is missing and who writes it.
class NotImplemented : public std::logic_error {
 public:
  explicit NotImplemented(std::string_view function)
      : std::logic_error("TODO(phase-1): " + std::string(function) +
                         " is not implemented yet. The matching engine is written by the "
                         "project owner; see docs/PLAN.md, Phase 1.") {}
};

}  // namespace fauxchange::engine
