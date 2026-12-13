// TEMPORARY. DEMO MODE ONLY. See demo_replay.hpp.

#include "viewer/demo/demo_replay.hpp"

#include "feed/parse.hpp"
#include "feed/sync_state.hpp"

#include <string>
#include <utility>
#include <variant>

namespace fauxchange::viewer::demo {

namespace {

const feed::Fixture& require_records(const feed::Fixture& fixture) {
  if (fixture.records.empty()) throw feed::FixtureError("the fixture has no records to replay");
  return fixture;
}

}  // namespace

DemoReplay::DemoReplay(feed::Fixture fixture, std::size_t trade_tape_size)
    : fixture_(std::move(fixture)),
      trade_tape_size_(trade_tape_size),
      first_record_at_(require_records(fixture_).records.front().received_at),
      length_(fixture_.records.back().received_at - first_record_at_) {}

// Where the replay is in the recording's own time.
Timestamp DemoReplay::recording_time() const {
  const Duration into_loop = now_ - loop_started_at_;
  return first_record_at_ + (into_loop < length_ ? into_loop : length_);
}

void DemoReplay::begin_loop(Duration at) {
  phase_ = Phase::Playing;
  loop_started_at_ = at;
  next_record_ = 0;
  have_book_ = false;
  book_.clear();
  trades_.clear();
  rate_ = feed::RateMeter{};
  ++loops_;
}

void DemoReplay::play(const feed::FixtureRecord& record) {
  if (record.kind == feed::FixtureKind::Snapshot) {
    // Only the first snapshot is used. The later ones are what a verifier would compare
    // against, and the placeholder has no verifier.
    if (have_book_) return;
    feed::SnapshotParse parsed = feed::parse_depth_snapshot(record.payload);
    if (const auto* snapshot = std::get_if<feed::DepthSnapshot>(&parsed)) {
      book_.load(*snapshot);
      have_book_ = true;
    }
    return;
  }

  rate_.record(record.received_at);
  feed::StreamMessage message = feed::parse_stream_message(record.payload);
  if (const auto* diff = std::get_if<feed::DepthDiff>(&message)) {
    // No update-ID logic at all: diffs before the snapshot are dropped, diffs after it are
    // written straight in.
    if (have_book_) book_.apply(*diff);
  } else if (const auto* trade = std::get_if<feed::PublicTrade>(&message)) {
    trades_.push_front(*trade);
    while (trades_.size() > trade_tape_size_)
      trades_.pop_back();
  }
}

void DemoReplay::advance_to(Duration elapsed) {
  if (elapsed > now_) now_ = elapsed;

  for (;;) {
    if (phase_ != Phase::Playing) {
      if (now_ < pause_until_) return;
      begin_loop(pause_until_);
    }
    const Duration into_loop = now_ - loop_started_at_;
    while (next_record_ < fixture_.records.size() &&
           fixture_.records[next_record_].received_at - first_record_at_ <= into_loop) {
      play(fixture_.records[next_record_]);
      ++next_record_;
    }
    if (next_record_ < fixture_.records.size()) return;

    phase_ = Phase::Ended;
    pause_until_ = loop_started_at_ + length_ + kEndPause;
  }
}

void DemoReplay::request_resync() {
  phase_ = Phase::Resyncing;
  pause_until_ = now_ + kResyncPause;
}

feed::FeedView DemoReplay::view(std::size_t max_levels) {
  feed::FeedView view;
  view.exchange = fixture_.meta.exchange;
  view.symbol = fixture_.meta.symbol;
  switch (phase_) {
    case Phase::Playing:
      view.state = have_book_ ? feed::SyncState::Synced : feed::SyncState::Initializing;
      view.notice = "demo: replay " + std::to_string(loops_ + 1);
      break;
    case Phase::Ended:
      view.state = feed::SyncState::OutOfSync;
      view.notice = "demo: the recording has ended and will start over";
      break;
    case Phase::Resyncing:
      view.state = feed::SyncState::Resyncing;
      view.notice = "demo: resync requested, the recording will start over";
      break;
  }
  // "Trustworthy" here only means "draw it undimmed". The DEMO banner on every frame is what
  // tells the reader that none of this is live.
  view.trustworthy = view.state == feed::SyncState::Synced;
  view.book = book_.top(max_levels);
  view.trades.assign(trades_.begin(), trades_.end());
  view.connected = true;
  view.as_of = recording_time();
  view.messages_per_second = rate_.per_second(view.as_of);
  return view;
}

}  // namespace fauxchange::viewer::demo
