#pragma once

// Helpers for tests that replay fixture files, and Catch2 printers for the book-sync and
// verifier types.

#include "feed/book_sync/book_sync.hpp"
#include "feed/fixture.hpp"
#include "feed/parse.hpp"
#include "feed/support/feed_printers.hpp"  // IWYU pragma: export
#include "feed/verifier/history.hpp"
#include "feed/verifier/invariants.hpp"
#include "feed/verifier/reconcile.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_tostring.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace fauxchange::feed::test {

using Levels = std::vector<BookLevel>;

inline BookLevel level(const char* price, const char* quantity) {
  return BookLevel{*Price::parse(price), *Quantity::parse(quantity)};
}

inline Price price(const char* text) {
  return *Price::parse(text);
}

/// Loads `tests/fixtures/<name>`.
inline Fixture fixture(std::string_view name) {
  return load_fixture(std::filesystem::path(FAUXCHANGE_SOURCE_DIR) / "tests" / "fixtures" / name);
}

/// Record `index` of the fixture as a depth diff. Fails the test if it is anything else.
inline DepthDiff diff_at(const Fixture& fixture, std::size_t index) {
  REQUIRE(index < fixture.records.size());
  REQUIRE(fixture.records[index].kind == FixtureKind::Stream);
  StreamMessage message = parse_stream_message(fixture.records[index].payload);
  REQUIRE(std::holds_alternative<DepthDiff>(message));
  return std::get<DepthDiff>(std::move(message));
}

/// Record `index` of the fixture as a depth snapshot. Fails the test if it is anything else.
inline DepthSnapshot snapshot_at(const Fixture& fixture, std::size_t index) {
  REQUIRE(index < fixture.records.size());
  REQUIRE(fixture.records[index].kind == FixtureKind::Snapshot);
  SnapshotParse parsed = parse_depth_snapshot(fixture.records[index].payload);
  REQUIRE(std::holds_alternative<DepthSnapshot>(parsed));
  return std::get<DepthSnapshot>(std::move(parsed));
}

}  // namespace fauxchange::feed::test

namespace Catch {

template <>
struct StringMaker<fauxchange::feed::DiffOutcome> {
  static std::string convert(fauxchange::feed::DiffOutcome outcome) {
    switch (outcome) {
      case fauxchange::feed::DiffOutcome::Buffered:
        return "Buffered";
      case fauxchange::feed::DiffOutcome::Applied:
        return "Applied";
      case fauxchange::feed::DiffOutcome::Stale:
        return "Stale";
      case fauxchange::feed::DiffOutcome::Gap:
        return "Gap";
    }
    return "?";
  }
};

template <>
struct StringMaker<fauxchange::feed::SnapshotOutcome> {
  static std::string convert(fauxchange::feed::SnapshotOutcome outcome) {
    return outcome == fauxchange::feed::SnapshotOutcome::Synced ? "Synced" : "TooOld";
  }
};

template <>
struct StringMaker<fauxchange::feed::ReconcileStatus> {
  static std::string convert(fauxchange::feed::ReconcileStatus status) {
    return status == fauxchange::feed::ReconcileStatus::Compared ? "Compared" : "Misaligned";
  }
};

template <>
struct StringMaker<fauxchange::feed::SideMatch> {
  static std::string convert(const fauxchange::feed::SideMatch& side) {
    return std::to_string(side.matched) + " of " + std::to_string(side.compared) + " matched";
  }
};

template <>
struct StringMaker<fauxchange::feed::GhostLevel> {
  static std::string convert(const fauxchange::feed::GhostLevel& ghost) {
    return std::string(ghost.side == fauxchange::feed::BookSide::Bid ? "bid " : "ask ") +
           ghost.price.to_string();
  }
};

template <>
struct StringMaker<fauxchange::feed::AlignmentDecision> {
  static std::string convert(fauxchange::feed::AlignmentDecision decision) {
    switch (decision) {
      case fauxchange::feed::AlignmentDecision::CompareNow:
        return "CompareNow";
      case fauxchange::feed::AlignmentDecision::Wait:
        return "Wait";
      case fauxchange::feed::AlignmentDecision::Discard:
        return "Discard";
    }
    return "?";
  }
};

template <>
struct StringMaker<fauxchange::feed::InvariantViolation> {
  static std::string convert(fauxchange::feed::InvariantViolation violation) {
    return std::string(fauxchange::feed::to_string(violation));
  }
};

template <>
struct StringMaker<fauxchange::feed::DesyncCause> {
  static std::string convert(fauxchange::feed::DesyncCause cause) {
    return std::string(fauxchange::feed::to_string(cause));
  }
};

template <>
struct StringMaker<fauxchange::feed::DesyncEvent> {
  static std::string convert(const fauxchange::feed::DesyncEvent& event) {
    return std::string(fauxchange::feed::to_string(event.cause)) + " at " +
           std::to_string(event.at.micros) + "us";
  }
};

template <>
struct StringMaker<fauxchange::feed::MatchSample> {
  static std::string convert(const fauxchange::feed::MatchSample& sample) {
    return "update " + std::to_string(sample.update_id) + ": bids " +
           StringMaker<fauxchange::feed::SideMatch>::convert(sample.bids) + ", asks " +
           StringMaker<fauxchange::feed::SideMatch>::convert(sample.asks) +
           (sample.passed ? ", passed" : ", failed");
  }
};

}  // namespace Catch
