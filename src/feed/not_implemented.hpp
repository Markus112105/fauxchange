#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace fauxchange::feed {

/// For a book-sync or verifier function that has no body. Nothing throws it since 2026-12-29,
/// when a coding agent wrote them all at the owner's request; LiveFeed::missing_owner_code()
/// still catches it.
class NotImplemented : public std::logic_error {
 public:
  explicit NotImplemented(std::string_view function)
      : std::logic_error("TODO(phase-V): " + std::string(function) +
                         " is not implemented yet. Book sync and the verifier are written by "
                         "the project owner; see docs/PLAN.md, Phase V.") {}
};

}  // namespace fauxchange::feed
