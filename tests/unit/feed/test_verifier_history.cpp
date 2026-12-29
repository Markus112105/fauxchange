// SPECIFICATION for VerifierHistory (src/feed/verifier/history.hpp). The implementation
// was written by a coding agent at the owner's request; these tests must pass, for it and for
// any rewrite.
//
// The history is what the viewer's status bar is drawn from: the latest match rate, when the
// book was last reconciled, and what has gone wrong recently.

#include "common/clock.hpp"
#include "feed/support/fixture_replay.hpp"
#include "feed/types.hpp"
#include "feed/verifier/history.hpp"
#include "feed/verifier/reconcile.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using fauxchange::Timestamp;
using fauxchange::feed::BookSide;
using fauxchange::feed::DesyncCause;
using fauxchange::feed::DesyncEvent;
using fauxchange::feed::GhostLevel;
using fauxchange::feed::MatchSample;
using fauxchange::feed::ReconcileReport;
using fauxchange::feed::ReconcileStatus;
using fauxchange::feed::SideMatch;
using fauxchange::feed::VerifierHistory;
using fauxchange::feed::test::price;

namespace {

Timestamp at_second(std::int64_t second) {
  return Timestamp::from_millis(second * 1000);
}

// A report of a comparison at `update_id` in which `bid_matches` of 20 bids and all 20 asks
// matched.
ReconcileReport compared(std::uint64_t update_id, std::size_t bid_matches = 20) {
  ReconcileReport report;
  report.status = ReconcileStatus::Compared;
  report.local_update_id = update_id;
  report.reference_update_id = update_id;
  report.bids = SideMatch{20, bid_matches};
  report.asks = SideMatch{20, 20};
  report.passed = bid_matches == 20;
  return report;
}

ReconcileReport misaligned(std::uint64_t local_id, std::uint64_t reference_id) {
  ReconcileReport report;
  report.status = ReconcileStatus::Misaligned;
  report.local_update_id = local_id;
  report.reference_update_id = reference_id;
  return report;
}

}  // namespace

TEST_CASE("history: a new history is empty", "[verifier][feedspec]") {
  const VerifierHistory history(8);

  CHECK(history.samples().empty());
  CHECK(history.latest() == std::nullopt);
  CHECK(history.desyncs().empty());
  CHECK(history.compared_total() == 0);
  CHECK(history.misaligned_total() == 0);
  CHECK(history.desync_total() == 0);
  CHECK(history.ghosts_total() == 0);
}

TEST_CASE("history: a comparison becomes a sample", "[verifier][feedspec]") {
  VerifierHistory history(8);

  history.record_reconcile(compared(500, 19), at_second(10));

  const MatchSample expected{at_second(10), 500, SideMatch{20, 19}, SideMatch{20, 20}, false};
  CHECK(history.samples() == std::vector<MatchSample>{expected});
  CHECK(history.latest() == expected);
  CHECK(history.compared_total() == 1);
  CHECK(history.misaligned_total() == 0);
}

TEST_CASE("history: samples are kept oldest first and latest is the newest",
          "[verifier][feedspec]") {
  VerifierHistory history(8);

  history.record_reconcile(compared(500), at_second(10));
  history.record_reconcile(compared(600, 18), at_second(20));
  history.record_reconcile(compared(700), at_second(30));

  const std::vector<MatchSample> samples = history.samples();
  REQUIRE(samples.size() == 3);
  CHECK(samples[0].update_id == 500);
  CHECK(samples[1].update_id == 600);
  CHECK(samples[2].update_id == 700);
  CHECK(samples[1].bids == SideMatch{20, 18});
  CHECK_FALSE(samples[1].passed);
  CHECK(history.latest()->update_id == 700);
  CHECK(history.latest()->at == at_second(30));
}

TEST_CASE("history: a misaligned reconcile is counted and leaves no sample",
          "[verifier][feedspec]") {
  // There was no comparison, so there is no match rate to show. Showing 0 percent here would
  // be the false alarm that comparing only at equal update IDs exists to avoid.
  VerifierHistory history(8);
  history.record_reconcile(compared(500), at_second(10));

  history.record_reconcile(misaligned(603, 600), at_second(20));

  CHECK(history.samples().size() == 1);
  CHECK(history.latest()->update_id == 500);  // still the last real comparison
  CHECK(history.latest()->at == at_second(10));
  CHECK(history.compared_total() == 1);
  CHECK(history.misaligned_total() == 1);
}

TEST_CASE("history: only the most recent samples are kept", "[verifier][feedspec]") {
  VerifierHistory history(3);

  for (std::uint64_t i = 1; i <= 5; ++i) {
    history.record_reconcile(compared(i * 100), at_second(static_cast<std::int64_t>(i)));
  }

  const std::vector<MatchSample> samples = history.samples();
  REQUIRE(samples.size() == 3);
  CHECK(samples[0].update_id == 300);
  CHECK(samples[1].update_id == 400);
  CHECK(samples[2].update_id == 500);
  CHECK(history.latest()->update_id == 500);
  CHECK(history.compared_total() == 5);  // totals do not roll off
}

TEST_CASE("history: desync events are recorded oldest first", "[verifier][feedspec]") {
  VerifierHistory history(8);

  history.record_desync(DesyncCause::Gap, at_second(5));
  history.record_desync(DesyncCause::ConnectionLost, at_second(9));

  CHECK(history.desyncs() == std::vector<DesyncEvent>{{at_second(5), DesyncCause::Gap},
                                                      {at_second(9), DesyncCause::ConnectionLost}});
  CHECK(history.desync_total() == 2);
  CHECK(history.samples().empty());  // desyncs and samples are separate records
}

TEST_CASE("history: only the most recent desync events are kept", "[verifier][feedspec]") {
  VerifierHistory history(2);

  history.record_desync(DesyncCause::Gap, at_second(1));
  history.record_desync(DesyncCause::StalledStream, at_second(2));
  history.record_desync(DesyncCause::ReconcileFailed, at_second(3));
  history.record_desync(DesyncCause::Requested, at_second(4));

  CHECK(history.desyncs() == std::vector<DesyncEvent>{{at_second(3), DesyncCause::ReconcileFailed},
                                                      {at_second(4), DesyncCause::Requested}});
  CHECK(history.desync_total() == 4);
}

TEST_CASE("history: samples and desync events roll off independently", "[verifier][feedspec]") {
  VerifierHistory history(2);

  for (std::uint64_t i = 1; i <= 4; ++i) {
    history.record_reconcile(compared(i * 100), at_second(static_cast<std::int64_t>(i)));
  }
  history.record_desync(DesyncCause::CrossedBook, at_second(5));

  CHECK(history.samples().size() == 2);
  CHECK(history.desyncs() == std::vector<DesyncEvent>{{at_second(5), DesyncCause::CrossedBook}});
}

TEST_CASE("history: ghost levels are counted across comparisons", "[verifier][feedspec]") {
  VerifierHistory history(8);
  ReconcileReport first = compared(500);
  first.ghosts = {GhostLevel{BookSide::Bid, price("93.50")},
                  GhostLevel{BookSide::Ask, price("106.50")}};
  ReconcileReport second = compared(600);
  second.ghosts = {GhostLevel{BookSide::Bid, price("91.25")}};

  history.record_reconcile(first, at_second(10));
  history.record_reconcile(compared(550), at_second(15));
  history.record_reconcile(second, at_second(20));

  CHECK(history.ghosts_total() == 3);
  CHECK(history.compared_total() == 3);
}

TEST_CASE("history: a failed comparison is a sample, and the desync it causes is recorded apart",
          "[verifier][feedspec]") {
  // record_reconcile does not decide what a failure means. The driver does: it records the
  // sample, and if the comparison failed it also reports the desync.
  VerifierHistory history(8);

  history.record_reconcile(compared(500, 12), at_second(10));
  CHECK(history.desyncs().empty());
  CHECK(history.desync_total() == 0);
  CHECK_FALSE(history.latest()->passed);

  history.record_desync(DesyncCause::ReconcileFailed, at_second(10));
  CHECK(history.desync_total() == 1);
}
