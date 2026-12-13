#pragma once

// The four states a locally maintained book can be in. This header is vocabulary only: the
// rules for moving between the states are in src/feed/verifier/sync_state_machine.hpp.

#include <cstdint>
#include <string_view>

namespace fauxchange::feed {

enum class SyncState : std::uint8_t {
  /// No book has been built yet.
  Initializing,
  /// The book follows the exchange and nothing has contradicted it.
  Synced,
  /// The book is known or suspected to be wrong. It must not be shown or used as live.
  OutOfSync,
  /// The book is being rebuilt after having been synced before.
  Resyncing,
};

[[nodiscard]] constexpr std::string_view to_string(SyncState state) noexcept {
  switch (state) {
    case SyncState::Initializing:
      return "INITIALIZING";
    case SyncState::Synced:
      return "SYNCED";
    case SyncState::OutOfSync:
      return "OUT_OF_SYNC";
    case SyncState::Resyncing:
      return "RESYNCING";
  }
  return "UNKNOWN";
}

}  // namespace fauxchange::feed
