#pragma once

// Teaches Catch2 how to print feed types, so a failed assertion shows the levels and states
// involved instead of "{?}".

#include "feed/sync_state.hpp"
#include "feed/types.hpp"
#include "support/printers.hpp"  // IWYU pragma: export

#include <catch2/catch_tostring.hpp>

#include <string>

namespace Catch {

template <>
struct StringMaker<fauxchange::feed::BookLevel> {
  static std::string convert(const fauxchange::feed::BookLevel& level) {
    return level.quantity.to_string() + " @ " + level.price.to_string();
  }
};

template <>
struct StringMaker<fauxchange::feed::SyncState> {
  static std::string convert(fauxchange::feed::SyncState state) {
    return std::string(fauxchange::feed::to_string(state));
  }
};

template <>
struct StringMaker<fauxchange::feed::BookSide> {
  static std::string convert(fauxchange::feed::BookSide side) {
    return side == fauxchange::feed::BookSide::Bid ? "Bid" : "Ask";
  }
};

}  // namespace Catch
