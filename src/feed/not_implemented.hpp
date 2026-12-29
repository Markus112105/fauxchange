#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace fauxchange::feed {

/// For a book-sync or verifier function that has no body. Nothing throws it today, because
/// all of them are implemented; LiveFeed::missing_code() still catches it.
class NotImplemented : public std::logic_error {
 public:
  explicit NotImplemented(std::string_view function)
      : std::logic_error("TODO(phase-V): " + std::string(function) +
                         " is not implemented yet; see docs/PLAN.md, Phase V.") {}
};

}  // namespace fauxchange::feed
