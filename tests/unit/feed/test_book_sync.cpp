// SPECIFICATION for BookSync (src/feed/book_sync). The implementation was written by a
// coding agent at the owner's request; these tests must pass, for it and for any rewrite.
//
// Every test replays a fixture file from tests/fixtures. The synthetic ones are small enough
// to read: open the file next to the test, and the comments in it say what each record is
// for. Record numbers count from 0 and skip the meta line.
//
// The rules come from the exchange's "Managing a Local Order Book" procedure, quoted in
// src/feed/book_sync/book_sync.hpp.

#include "feed/book_sync/book_sync.hpp"
#include "feed/fixture.hpp"
#include "feed/support/fixture_replay.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <variant>

using fauxchange::feed::BookLevel;
using fauxchange::feed::BookSide;
using fauxchange::feed::BookSync;
using fauxchange::feed::BookView;
using fauxchange::feed::DepthSnapshot;
using fauxchange::feed::DiffOutcome;
using fauxchange::feed::Fixture;
using fauxchange::feed::FixtureKind;
using fauxchange::feed::SnapshotOutcome;
using fauxchange::feed::test::diff_at;
using fauxchange::feed::test::fixture;
using fauxchange::feed::test::level;
using fauxchange::feed::test::Levels;
using fauxchange::feed::test::price;
using fauxchange::feed::test::snapshot_at;

namespace {

// Feeds records [first, last] of a fixture into the book without checking the outcomes:
// diffs go to on_diff, snapshots to on_snapshot.
void replay(BookSync& book, const Fixture& source, std::size_t first, std::size_t last) {
  for (std::size_t i = first; i <= last; ++i) {
    if (source.records[i].kind == FixtureKind::Stream) {
      static_cast<void>(book.on_diff(diff_at(source, i)));
    } else {
      static_cast<void>(book.on_snapshot(snapshot_at(source, i)));
    }
  }
}

void check_not_crossed(const BookSync& book) {
  const auto bid = book.best_bid();
  const auto ask = book.best_ask();
  if (bid && ask) CHECK(bid->price < ask->price);
}

}  // namespace

// ---------------------------------------------------------------------------------------
// The documented procedure
// ---------------------------------------------------------------------------------------

TEST_CASE("book sync: a new book is empty and asks for nothing", "[book_sync][feedspec]") {
  const BookSync book;

  CHECK_FALSE(book.synced());
  CHECK_FALSE(book.wants_snapshot());  // step 2 (buffer a diff) comes before step 3
  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());
  CHECK(book.level_count(BookSide::Bid) == 0);
  CHECK(book.level_count(BookSide::Ask) == 0);
  CHECK(book.view().bids.empty());
  CHECK(book.view().asks.empty());
}

TEST_CASE("book sync: diffs are buffered until a snapshot arrives", "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;

  CHECK(book.on_diff(diff_at(source, 0)) == DiffOutcome::Buffered);
  CHECK(book.wants_snapshot());  // one buffered diff is enough to ask
  CHECK(book.on_diff(diff_at(source, 1)) == DiffOutcome::Buffered);
  CHECK(book.on_diff(diff_at(source, 2)) == DiffOutcome::Buffered);

  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());
  CHECK_FALSE(book.best_bid().has_value());  // buffered diffs are not a book
  CHECK_FALSE(book.best_ask().has_value());
}

TEST_CASE("book sync: the snapshot becomes the book and the buffered diffs are applied on top",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 2);

  CHECK(book.on_snapshot(snapshot_at(source, 3)) == SnapshotOutcome::Synced);

  CHECK(book.synced());
  CHECK_FALSE(book.wants_snapshot());
  // Snapshot at 105, then [104,106] and [107,110] on top: the book is as of 110.
  CHECK(book.update_id() == 110);
  CHECK(book.view().bids == Levels{level("98.00", "5.0"), level("97.00", "2.0")});
  CHECK(book.view().asks ==
        Levels{level("101.00", "2.0"), level("102.00", "4.0"), level("103.00", "6.0")});
}

TEST_CASE("book sync: a buffered diff that ends before the snapshot is discarded",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 3);

  // Record 0 is [101,103] and the snapshot is as of 105. Applying it would add a bid at 96.00.
  for (const BookLevel& bid : book.view().bids)
    CHECK(bid.price != price("96.00"));
  CHECK(book.level_count(BookSide::Bid) == 2);
}

TEST_CASE("book sync: the first diff applied is the one that straddles the snapshot",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 1);  // buffer [101,103] and [104,106] only

  CHECK(book.on_snapshot(snapshot_at(source, 3)) == SnapshotOutcome::Synced);

  // [104,106] has U <= 105 < u, so it is applied on top of the snapshot: the bid at 98.00
  // goes from the snapshot's 3.0 to 5.0, and the ask at 101.00 from 1.0 to 2.0.
  CHECK(book.update_id() == 106);
  CHECK(book.view().bids ==
        Levels{level("99.00", "1.0"), level("98.00", "5.0"), level("97.00", "2.0")});
  CHECK(book.view().asks == Levels{level("101.00", "2.0"), level("103.00", "6.0")});
}

TEST_CASE("book sync: a diff that starts right after the book's update ID is applied",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 3);
  REQUIRE(book.update_id() == 110);

  CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Applied);  // [111,112]
  CHECK(book.update_id() == 112);
  CHECK(book.on_diff(diff_at(source, 5)) == DiffOutcome::Applied);  // [113,113]
  CHECK(book.update_id() == 113);
  CHECK(book.synced());
}

TEST_CASE("book sync: quantity zero removes a level and any other quantity replaces it",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 3);

  SECTION("replace: the new quantity is the level's quantity, not an amount to add") {
    // The snapshot had 98.00 at 3.0; [104,106] said 5.0. The result is 5.0, not 8.0.
    CHECK(book.best_bid() == level("98.00", "5.0"));
  }
  SECTION("remove: a zero quantity takes the level out") {
    // The snapshot had a bid at 99.00; [107,110] set it to zero.
    CHECK(book.best_bid()->price == price("98.00"));

    CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Applied);  // removes the ask at 101.00
    CHECK(book.view().asks == Levels{level("102.00", "4.0"), level("103.00", "6.0")});
  }
  SECTION("insert: a price that was not in the book becomes a new level") {
    CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Applied);  // adds a bid at 99.50
    CHECK(book.best_bid() == level("99.50", "0.7"));
    CHECK(book.level_count(BookSide::Bid) == 3);
  }
  SECTION("removing a level that is not in the book changes nothing") {
    replay(book, source, 4, 4);
    const Levels bids_before = book.view().bids;

    CHECK(book.on_diff(diff_at(source, 5)) == DiffOutcome::Applied);  // zero at 95.00

    CHECK(book.view().bids == bids_before);
    CHECK(book.best_ask() == level("100.50", "0.3"));  // the rest of the diff still applied
  }
}

TEST_CASE("book sync: view returns the best levels of each side, best first",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 5);

  const BookView top = book.view(2);
  CHECK(top.update_id == 113);
  CHECK(top.bids == Levels{level("99.50", "0.7"), level("98.00", "5.0")});    // highest first
  CHECK(top.asks == Levels{level("100.50", "0.3"), level("102.00", "4.0")});  // lowest first

  const BookView all = book.view();
  CHECK(all.update_id == 113);
  CHECK(all.bids == Levels{level("99.50", "0.7"), level("98.00", "5.0"), level("97.00", "2.0")});
  CHECK(all.asks == Levels{level("100.50", "0.3"), level("102.00", "4.0"), level("103.00", "6.0")});

  CHECK(book.view(100).bids.size() == 3);  // asking for more than there is returns what there is
  CHECK(book.level_count(BookSide::Bid) == 3);
  CHECK(book.level_count(BookSide::Ask) == 3);
  CHECK(book.best_bid() == level("99.50", "0.7"));
  CHECK(book.best_ask() == level("100.50", "0.3"));
}

TEST_CASE("book sync: a snapshot older than the first buffered diff is refused",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/snapshot_too_old.jsonl");
  BookSync book;
  replay(book, source, 0, 1);  // buffered: [201,203] and [204,205]

  // lastUpdateId 150: updates 151 to 200 are missing between it and the first buffered diff.
  CHECK(book.on_snapshot(snapshot_at(source, 2)) == SnapshotOutcome::TooOld);

  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());  // step 4: go back and fetch another
  CHECK_FALSE(book.best_bid().has_value());

  SECTION("a newer snapshot then syncs, using the diffs that were kept") {
    CHECK(book.on_snapshot(snapshot_at(source, 3)) == SnapshotOutcome::Synced);  // as of 204

    CHECK(book.synced());
    CHECK(book.update_id() == 205);
    CHECK(book.view().bids == Levels{level("50.00", "1.0"), level("49.00", "1.0")});
    CHECK(book.view().asks == Levels{level("51.00", "1.0"), level("52.00", "1.0")});
  }
}

TEST_CASE("book sync: a snapshot that leaves one update unaccounted for is refused",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/one_update_missing.jsonl");
  BookSync book;
  replay(book, source, 0, 0);  // buffered: [801,802]

  // lastUpdateId 799: only update 800 lies between it and the buffered diff. One missing
  // update is as much of a hole as fifty.
  CHECK(book.on_snapshot(snapshot_at(source, 1)) == SnapshotOutcome::TooOld);
  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());

  CHECK(book.on_snapshot(snapshot_at(source, 2)) == SnapshotOutcome::Synced);  // as of 801
  CHECK(book.update_id() == 802);
  CHECK(book.view().bids == Levels{level("70.00", "1.0"), level("69.00", "1.0")});
  CHECK(book.view().asks == Levels{level("71.00", "1.0")});
}

TEST_CASE("book sync: a snapshot one below the first buffered U is refused, as step 4 says",
          "[book_sync][feedspec]") {
  // No update is missing here: 200 is followed directly by the buffered [201,203]. Step 4 as
  // written still asks for another snapshot, and that is what is done.
  const Fixture source = fixture("synthetic/snapshot_too_old.jsonl");
  BookSync book;
  replay(book, source, 0, 1);  // buffered: [201,203] and [204,205]
  DepthSnapshot snapshot = snapshot_at(source, 2);

  snapshot.last_update_id = 200;
  CHECK(book.on_snapshot(snapshot) == SnapshotOutcome::TooOld);
  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());

  snapshot.last_update_id = 201;
  CHECK(book.on_snapshot(snapshot) == SnapshotOutcome::Synced);
  CHECK(book.update_id() == 205);
}

TEST_CASE("book sync: a hole among the buffered diffs is not bridged by a snapshot",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/buffered_gap.jsonl");
  BookSync book;
  // Buffered: [601,603], [604,606] and then [609,610]. Updates 607 and 608 never arrived.
  // What on_diff() answers for the third is not pinned here; there is no book for it to be a
  // gap in. What matters is what the next snapshot is allowed to do.
  replay(book, source, 0, 2);
  REQUIRE_FALSE(book.synced());

  // The snapshot is as of 604, inside the second buffered diff, and on its own it could be
  // used. But a book built from it stops at 606. Carrying on from [609,610] would give a
  // book with two updates missing that calls itself synced, which is the one thing book
  // sync exists to prevent. So the continuity rule holds among buffered diffs as well, and
  // this snapshot is refused like any other that cannot be joined to the stream.
  CHECK(book.on_snapshot(snapshot_at(source, 3)) == SnapshotOutcome::TooOld);

  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());  // a newer snapshot is still needed
  CHECK_FALSE(book.best_bid().has_value());
  CHECK_FALSE(book.best_ask().has_value());

  SECTION("a snapshot from after the hole syncs") {
    CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Buffered);            // [611,612]
    CHECK(book.on_snapshot(snapshot_at(source, 5)) == SnapshotOutcome::Synced);  // as of 610

    CHECK(book.synced());
    CHECK(book.update_id() == 612);
    CHECK(book.view().bids ==
          Levels{level("60.00", "1.0"), level("59.00", "2.0"), level("58.00", "1.0")});
    CHECK(book.view().asks == Levels{level("61.00", "1.0")});
  }
}

TEST_CASE("book sync: a snapshot newer than every buffered diff becomes the book as it is",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/snapshot_ahead.jsonl");
  BookSync book;
  replay(book, source, 0, 0);  // buffered: [301,302]

  CHECK(book.on_snapshot(snapshot_at(source, 1)) == SnapshotOutcome::Synced);  // as of 310

  CHECK(book.synced());
  CHECK(book.update_id() == 310);
  CHECK(book.view().bids == Levels{level("10.00", "2.0")});
  CHECK(book.view().asks == Levels{level("11.00", "1.0")});

  SECTION("a diff the snapshot already covers is stale and changes nothing") {
    CHECK(book.on_diff(diff_at(source, 2)) == DiffOutcome::Stale);  // [303,308]

    CHECK(book.update_id() == 310);
    CHECK(book.view().bids == Levels{level("10.00", "2.0")});
    CHECK(book.synced());
  }
  SECTION("the diff that straddles the snapshot is applied when it arrives") {
    replay(book, source, 2, 2);

    CHECK(book.on_diff(diff_at(source, 3)) == DiffOutcome::Applied);  // [309,312]
    CHECK(book.update_id() == 312);
    CHECK(book.view().bids == Levels{level("10.00", "3.0")});

    CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Applied);  // [313,313]
    CHECK(book.update_id() == 313);
    CHECK(book.view().asks == Levels{level("12.00", "1.0")});
  }
}

// ---------------------------------------------------------------------------------------
// Gaps, duplicates, and diffs out of order
// ---------------------------------------------------------------------------------------

TEST_CASE("book sync: a gap in update IDs discards the book and asks for a resync",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/gap.jsonl");
  BookSync book;
  replay(book, source, 0, 2);
  REQUIRE(book.synced());
  REQUIRE(book.update_id() == 404);

  // [407,408]: updates 405 and 406 never arrived.
  CHECK(book.on_diff(diff_at(source, 3)) == DiffOutcome::Gap);

  // BookSync has no visible state of its own. The driver reports this outcome to the sync
  // state machine as SyncEvent::GapDetected, which moves the state to OUT_OF_SYNC (see
  // test_sync_state_machine.cpp), and follows it at once with ResyncStarted, because the
  // resync is already under way here. A viewer therefore sees RESYNCING after a gap.
  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());              // the resync is already under way
  CHECK_FALSE(book.best_bid().has_value());  // "discard your local order book"
  CHECK_FALSE(book.best_ask().has_value());
  CHECK(book.level_count(BookSide::Bid) == 0);
  CHECK(book.level_count(BookSide::Ask) == 0);
}

TEST_CASE("book sync: a single missing update is a gap", "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/one_update_missing.jsonl");
  BookSync book;
  replay(book, source, 0, 3);
  REQUIRE(book.synced());
  REQUIRE(book.update_id() == 805);

  // [807,808]: only update 806 is missing. That is enough.
  CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Gap);

  CHECK_FALSE(book.synced());
  CHECK(book.wants_snapshot());
  CHECK(book.level_count(BookSide::Bid) == 0);
  CHECK(book.level_count(BookSide::Ask) == 0);
}

TEST_CASE("book sync: after a gap, diffs buffer again and the next snapshot resyncs",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/gap.jsonl");
  BookSync book;
  replay(book, source, 0, 3);  // synced, then the gap at record 3
  REQUIRE_FALSE(book.synced());

  CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Buffered);            // [409,410]
  CHECK(book.on_snapshot(snapshot_at(source, 5)) == SnapshotOutcome::Synced);  // as of 407

  CHECK(book.synced());
  CHECK(book.update_id() == 410);
  // The diff that revealed the gap, [407,408], was kept as the first buffered event. It
  // straddles the snapshot and sets the bid at 20.50 to 1.0. A book showing the snapshot's
  // 0.4 there has thrown that diff away, and would hit a second gap at [409,410].
  CHECK(book.view().bids ==
        Levels{level("20.50", "1.0"), level("20.00", "1.0"), level("19.00", "1.0")});
  CHECK(book.view().asks == Levels{level("21.00", "2.0"), level("22.00", "1.0")});

  CHECK(book.on_diff(diff_at(source, 6)) == DiffOutcome::Applied);  // [411,411]
  CHECK(book.update_id() == 411);
}

TEST_CASE("book sync: a repeated diff changes nothing", "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/out_of_order_and_duplicates.jsonl");
  BookSync book;
  replay(book, source, 0, 2);
  REQUIRE(book.update_id() == 505);

  // Record 3 is record 2 again. The documented text is not consistent about a diff whose
  // final update ID equals the book's ("ignore if u is less than" in one place, "discard if
  // u is <=" in another), so either outcome is accepted. Both leave the same book.
  const DiffOutcome outcome = book.on_diff(diff_at(source, 3));
  CHECK((outcome == DiffOutcome::Applied || outcome == DiffOutcome::Stale));

  CHECK(book.synced());
  CHECK(book.update_id() == 505);
  CHECK(book.view().bids == Levels{level("30.00", "2.0")});
  CHECK(book.view().asks == Levels{level("31.00", "3.0")});
}

TEST_CASE("book sync: a diff that arrives late is ignored", "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/out_of_order_and_duplicates.jsonl");
  BookSync book;
  replay(book, source, 0, 3);

  SECTION("an old diff from before the book's update ID") {
    // [501,502] while the book is at 505. Applying it would put the bid back to 1.0.
    CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Stale);

    CHECK(book.update_id() == 505);
    CHECK(book.view().bids == Levels{level("30.00", "2.0")});
    CHECK(book.synced());
  }
  SECTION("a late diff that overlaps what was applied but still ends before the book") {
    replay(book, source, 4, 5);
    REQUIRE(book.update_id() == 507);

    // [504,506] while the book is at 507. Applying it would set the bid to 9.0.
    CHECK(book.on_diff(diff_at(source, 6)) == DiffOutcome::Stale);

    CHECK(book.update_id() == 507);
    CHECK(book.view().bids == Levels{level("30.00", "2.0")});
    CHECK(book.view().asks == Levels{level("32.00", "1.0")});
  }
}

TEST_CASE("book sync: a diff that overlaps the book's update ID and runs past it is applied",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/out_of_order_and_duplicates.jsonl");
  BookSync book;
  replay(book, source, 0, 7);
  REQUIRE(book.update_id() == 509);

  // [508,511]: it does not end before the book (511 >= 509) and it does not start after
  // 509 + 1, so the documented rule applies it. This is the same rule that lets the first
  // diff after a snapshot straddle it.
  CHECK(book.on_diff(diff_at(source, 8)) == DiffOutcome::Applied);

  CHECK(book.update_id() == 511);
  CHECK(book.view().bids == Levels{level("30.00", "4.0"), level("29.00", "1.0")});
}

TEST_CASE("book sync: a diff that arrives early is a gap", "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/out_of_order_and_duplicates.jsonl");
  BookSync book;
  replay(book, source, 0, 8);
  REQUIRE(book.update_id() == 511);

  // [514,515]: 512 and 513 have not been seen. Whether they are lost or merely late, the
  // book can no longer be trusted.
  CHECK(book.on_diff(diff_at(source, 9)) == DiffOutcome::Gap);
  CHECK_FALSE(book.synced());
}

// ---------------------------------------------------------------------------------------
// Operations the driver and the verifier need
// ---------------------------------------------------------------------------------------

TEST_CASE("book sync: reset forgets the book and the buffered diffs", "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;

  SECTION("while synced") {
    replay(book, source, 0, 3);
    REQUIRE(book.synced());

    book.reset();

    CHECK_FALSE(book.synced());
    CHECK_FALSE(book.wants_snapshot());  // nothing is buffered any more
    CHECK_FALSE(book.best_bid().has_value());
    CHECK(book.view().asks.empty());
    // The next diff starts a new sync from step 2; it is not applied to anything.
    CHECK(book.on_diff(diff_at(source, 4)) == DiffOutcome::Buffered);
    CHECK(book.wants_snapshot());
  }
  SECTION("while buffering") {
    replay(book, source, 0, 1);
    REQUIRE(book.wants_snapshot());

    book.reset();

    CHECK_FALSE(book.wants_snapshot());
    CHECK_FALSE(book.synced());
  }
}

TEST_CASE("book sync: erase_level removes one level and leaves the update ID alone",
          "[book_sync][feedspec]") {
  const Fixture source = fixture("synthetic/sync_basic.jsonl");
  BookSync book;
  replay(book, source, 0, 5);
  REQUIRE(book.update_id() == 113);

  CHECK(book.erase_level(BookSide::Bid, price("98.00")));

  CHECK(book.view().bids == Levels{level("99.50", "0.7"), level("97.00", "2.0")});
  CHECK(book.update_id() == 113);
  CHECK(book.synced());

  CHECK_FALSE(book.erase_level(BookSide::Bid, price("98.00")));  // already gone
  CHECK_FALSE(book.erase_level(BookSide::Ask, price("97.00")));  // that price is a bid
  CHECK(book.level_count(BookSide::Bid) == 2);
  CHECK(book.level_count(BookSide::Ask) == 3);
}

// ---------------------------------------------------------------------------------------
// Invariant: the book is never crossed
// ---------------------------------------------------------------------------------------

TEST_CASE("book sync: best bid is below best ask after every applied diff",
          "[book_sync][feedspec]") {
  for (const char* name : {"synthetic/sync_basic.jsonl", "synthetic/snapshot_too_old.jsonl",
                           "synthetic/snapshot_ahead.jsonl", "synthetic/gap.jsonl",
                           "synthetic/out_of_order_and_duplicates.jsonl"}) {
    CAPTURE(name);
    const Fixture source = fixture(name);
    BookSync book;
    for (std::size_t i = 0; i < source.records.size(); ++i) {
      CAPTURE(i);
      if (source.records[i].kind == FixtureKind::Stream) {
        static_cast<void>(book.on_diff(diff_at(source, i)));
      } else {
        static_cast<void>(book.on_snapshot(snapshot_at(source, i)));
      }
      check_not_crossed(book);
    }
  }
}

// ---------------------------------------------------------------------------------------
// A real recording
// ---------------------------------------------------------------------------------------

TEST_CASE("book sync: a recorded session replays without a gap and matches the exchange",
          "[book_sync][feedspec]") {
  // Two minutes of BTCUSDT from binance.us, recorded by tools/capture on 2026-12-13. The
  // first snapshot record is the one the sync starts from. The eleven after it were fetched
  // ten seconds apart and are the exchange's own answer to "what did the book look like at
  // that update ID"; they are never fed to the book, only compared with it.
  const Fixture source = fixture("binance_us_btcusdt_2026-12-13.jsonl");

  std::map<std::uint64_t, DepthSnapshot> references;
  std::optional<std::size_t> sync_snapshot;
  for (std::size_t i = 0; i < source.records.size(); ++i) {
    if (source.records[i].kind != FixtureKind::Snapshot) continue;
    if (!sync_snapshot) {
      sync_snapshot = i;
    } else {
      DepthSnapshot snapshot = snapshot_at(source, i);
      references.emplace(snapshot.last_update_id, std::move(snapshot));
    }
  }
  REQUIRE(sync_snapshot.has_value());
  REQUIRE(references.size() == 11);

  BookSync book;
  std::size_t applied = 0;
  std::size_t compared = 0;
  const auto compare_if_reference_exists = [&] {
    const auto reference = references.find(book.update_id());
    if (reference == references.end()) return;
    // Same update ID, so the two must agree level for level, as deep as the reference goes.
    const std::size_t depth = reference->second.bids.size();
    REQUIRE(depth == 100);
    const BookView view = book.view(depth);
    CHECK(view.bids == reference->second.bids);
    CHECK(view.asks == reference->second.asks);
    ++compared;
  };

  for (std::size_t i = 0; i < source.records.size(); ++i) {
    CAPTURE(i);
    if (source.records[i].kind == FixtureKind::Snapshot) {
      if (i != *sync_snapshot) continue;
      REQUIRE(book.wants_snapshot());
      REQUIRE(book.on_snapshot(snapshot_at(source, i)) == SnapshotOutcome::Synced);
      check_not_crossed(book);
      compare_if_reference_exists();
      continue;
    }
    const auto message = fauxchange::feed::parse_stream_message(source.records[i].payload);
    const auto* diff = std::get_if<fauxchange::feed::DepthDiff>(&message);
    if (diff == nullptr) continue;  // a trade

    const DiffOutcome outcome = book.on_diff(*diff);
    REQUIRE(outcome != DiffOutcome::Gap);
    REQUIRE(outcome != DiffOutcome::Stale);
    if (outcome == DiffOutcome::Applied) {
      ++applied;
      check_not_crossed(book);
      compare_if_reference_exists();
    }
  }

  // 349 diffs were recorded. Two arrived before the snapshot: one is covered by it and is
  // discarded, the other is applied on top of it. The other 347 are applied one by one.
  CHECK(applied == 347);
  // Every one of the eleven reference snapshots happens to fall on an update ID where a diff
  // ends, so each could be compared exactly.
  CHECK(compared == 11);
  CHECK(book.synced());
  CHECK(book.update_id() == 3604888535);
  CHECK(book.level_count(BookSide::Bid) == 499);
  CHECK(book.level_count(BookSide::Ask) == 1400);
  CHECK(book.best_bid()->price == price("47929.18"));
  CHECK(book.best_ask()->price == price("47929.57"));
}
