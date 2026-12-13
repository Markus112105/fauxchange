#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace fauxchange::feed {

/// Thrown by every book-sync and verifier function that has not been written yet. The message
/// is what the unit tests and the viewer print, so it says what is missing and who writes it.
class NotImplemented : public std::logic_error {
 public:
  explicit NotImplemented(std::string_view function)
      : std::logic_error("TODO(phase-V): " + std::string(function) +
                         " is not implemented yet. Book sync and the verifier are written by "
                         "the project owner; see docs/PLAN.md, Phase V.") {}
};

}  // namespace fauxchange::feed
