#include "feed/feed_driver.hpp"

#include <algorithm>
#include <utility>

namespace fauxchange::feed {

namespace {

DesyncCause cause_of(InvariantViolation violation) {
  switch (violation) {
    case InvariantViolation::CrossedBook:
      return DesyncCause::CrossedBook;
    case InvariantViolation::StalledStream:
      return DesyncCause::StalledStream;
    case InvariantViolation::TooManyLevels:
      return DesyncCause::TooManyLevels;
  }
  return DesyncCause::CrossedBook;
}

// Whether `levels` has an entry for `price`, whatever its quantity.
bool names_price(const std::vector<BookLevel>& levels, Price price) {
  return std::any_of(levels.begin(), levels.end(),
                     [price](const BookLevel& level) { return level.price == price; });
}

}  // namespace

FeedDriver::FeedDriver(const FeedConfig& config, std::string symbol)
    : config_(config),
      symbol_(std::move(symbol)),
      reconcile_options_{config.reconcile.compare_levels, config.reconcile.min_match_percent},
      invariant_limits_{config.invariants.stall_after, config.invariants.max_levels_per_side},
      history_(kHistoryCapacity) {}

// Tells the state machine that something went wrong, and records a desync event if that is
// what ended a trusted book. Trouble while the book was already untrusted is not a second
// desync.
void FeedDriver::lose_trust(SyncEvent event, DesyncCause cause, Timestamp at) {
  const bool was_trusted = machine_.trustworthy();
  machine_.on(event);
  if (was_trusted) history_.record_desync(cause, at);
  notice_ = std::string(to_string(cause));
}

// Drops what belonged to a book that is gone: its past states, and the requests made for it.
// Update IDs from before a break must not be matched with what comes after it.
void FeedDriver::forget_old_book() {
  recent_books_.clear();
  sync_request_.reset();
  reference_request_.reset();
  waiting_reference_.reset();
}

// Stops trusting the book because of the stream it is built from. The caller asks for a new
// connection, and the resync starts when that is up and any wait is over. References held or on
// their way are dropped: a comparison of a book already given up on would only confuse the
// screen.
void FeedDriver::distrust_stream(DesyncCause cause, Timestamp at) {
  lose_trust(SyncEvent::VerificationFailed, cause, at);
  forget_old_book();
  resync_later(at);
}

// Whether the book has stood still for as long as a stalled stream may, with no way to tell a
// quiet market from depth updates that have stopped. A reference snapshot would tell; here the
// latest one never came, or it is due and may not be asked for because the exchange wants a
// pause in requests.
bool FeedDriver::frozen_and_unproven(Timestamp now) const {
  const bool check_held_back = now >= next_reconcile_at_ && now < rest_blocked_until_;
  return (check_unanswered_ || check_held_back) &&
         is_stalled(last_applied_at_, now, invariant_limits_);
}

// Throws the book away and begins the documented procedure again from step 2. When the next
// snapshot may be asked for is the caller's to say.
void FeedDriver::start_over() {
  book_.reset();
  forget_old_book();
  machine_.on(SyncEvent::ResyncStarted);
}

// Keeps the top of the book for display. Unlike recent_books_, this outlives the book.
void FeedDriver::remember_book() {
  shown_book_ = book_.view(kDisplayLevels);
}

// Keeps the whole book as it is now, so that a reference which arrives late can still be
// compared with it. `diff` is what the book has just been changed by.
void FeedDriver::record_state(const DepthDiff& diff) {
  recent_books_.push_back(PastBook{book_.view(), diff});
  if (recent_books_.size() > kRecentBooks) recent_books_.pop_front();
}

void FeedDriver::maybe_request_sync(Timestamp at, DriverActions& actions) {
  if (!connected_ || sync_request_.has_value()) return;
  if (at < next_sync_request_at_ || at < rest_blocked_until_) return;
  if (!book_.wants_snapshot()) return;
  sync_request_ = next_request_id_++;
  actions.snapshot_requests.push_back(
      SnapshotRequest{*sync_request_, SnapshotPurpose::Sync, config_.sync_snapshot_limit});
}

void FeedDriver::inherit(const Pacing& previous) noexcept {
  block_rest_until(previous.rest_blocked_until);
  hold_sync_until(previous.next_sync_request_at);
  retry_delay_ = std::max(retry_delay_, previous.retry_delay);
  resync_delay_ = std::max(resync_delay_, previous.resync_delay);
  if (previous.last_requested_resync_at &&
      (!last_requested_resync_at_ ||
       *last_requested_resync_at_ < *previous.last_requested_resync_at)) {
    last_requested_resync_at_ = previous.last_requested_resync_at;
  }
}

void FeedDriver::block_rest_until(Timestamp until) noexcept {
  if (rest_blocked_until_ < until) rest_blocked_until_ = until;
}

// Asks for no sync snapshot before `until`. Never shortens a wait already in progress.
void FeedDriver::hold_sync_until(Timestamp until) {
  if (next_sync_request_at_ < until) next_sync_request_at_ = until;
}

// Schedules the next sync snapshot request after one that did not produce a book. The wait
// doubles each time this happens in a row.
void FeedDriver::retry_sync_later(Timestamp at) {
  hold_sync_until(at + retry_delay_);
  retry_delay_ = std::min(retry_delay_ * 2, kSnapshotRetryMax);
}

// Schedules the sync snapshot request after a book has turned out wrong or unproven. The wait
// is 0, 1, 2, 4, ... seconds, counted from the last check that passed.
void FeedDriver::resync_later(Timestamp at) {
  hold_sync_until(at + resync_delay_);
  resync_delay_ = std::clamp(resync_delay_ * 2, kResyncDelay, kResyncMax);
}

// Checks the book as it is now. If it breaks an invariant, it is given up on and the answer is
// true; the caller schedules the next snapshot.
bool FeedDriver::breaks_invariant(Timestamp at) {
  BookFacts facts;
  if (const auto bid = book_.best_bid()) facts.best_bid = bid->price;
  if (const auto ask = book_.best_ask()) facts.best_ask = ask->price;
  facts.bid_levels = book_.level_count(BookSide::Bid);
  facts.ask_levels = book_.level_count(BookSide::Ask);

  const auto violation = check_book(facts, invariant_limits_);
  if (!violation) return false;
  lose_trust(SyncEvent::VerificationFailed, cause_of(*violation), at);
  start_over();
  return true;
}

void FeedDriver::count_misaligned(std::uint64_t reference_update_id, Timestamp at) {
  ReconcileReport report;
  report.status = ReconcileStatus::Misaligned;
  report.local_update_id = book_.update_id();
  report.reference_update_id = reference_update_id;
  history_.record_reconcile(report, at);
  ++misaligned_in_a_row_;  // on_tick() acts on it
}

void FeedDriver::consider_reference(const DepthSnapshot& reference, Timestamp at) {
  const auto state = std::find_if(
      recent_books_.begin(), recent_books_.end(),
      [&](const PastBook& past) { return past.book.update_id == reference.last_update_id; });
  if (state != recent_books_.end()) {
    waiting_reference_.reset();
    compare(state, reference, at);
    return;
  }

  // Not a state the book has been in lately. It may be one the book has yet to reach.
  if (align(book_.update_id(), reference.last_update_id) == AlignmentDecision::Wait) {
    if (!waiting_reference_) {
      waiting_reference_ = reference;
      next_reconcile_at_ = at + config_.reconcile.interval;
    }
    return;
  }
  waiting_reference_.reset();
  count_misaligned(reference.last_update_id, at);
}

// Compares `state` with a reference at the same update ID. The verdict is on the current book
// too: it was made from this state by applying diffs, and nothing shows that they repaired
// what was wrong with it.
void FeedDriver::compare(PastBooks::iterator state, const DepthSnapshot& reference, Timestamp at) {
  const ReconcileReport report = reconcile(state->book, reference, reconcile_options_);
  history_.record_reconcile(report, at);
  if (report.status != ReconcileStatus::Compared) return;
  match_is_current_ = true;
  misaligned_in_a_row_ = 0;

  if (!report.passed) {
    lose_trust(SyncEvent::VerificationFailed, DesyncCause::ReconcileFailed, at);
    start_over();
    resync_later(at);
    return;
  }
  resync_delay_ = Duration::zero();
  notice_.clear();  // an earlier check that failed to get an answer is history now
  // The retention rule: a level the exchange no longer reports is dropped here.
  for (const GhostLevel& ghost : report.ghosts)
    prune_ghost(state, ghost);
  if (!report.ghosts.empty()) remember_book();
}

// Removes a ghost found in `state` from that state and from the ones after it, up to the first
// diff that names its price. That diff is newer than the reference, so from there on the level
// is what the exchange last said it is, even if the quantity is the same. If no diff has named
// it, the ghost is still in the current book and is removed from there as well.
void FeedDriver::prune_ghost(PastBooks::iterator state, const GhostLevel& ghost) {
  const bool is_bid = ghost.side == BookSide::Bid;
  const auto erase_from = [&](BookView& book) {
    std::erase_if(is_bid ? book.bids : book.asks,
                  [&](const BookLevel& level) { return level.price == ghost.price; });
  };

  erase_from(state->book);
  for (++state; state != recent_books_.end(); ++state) {
    if (names_price(is_bid ? state->diff.bids : state->diff.asks, ghost.price)) return;
    erase_from(state->book);
  }
  static_cast<void>(book_.erase_level(ghost.side, ghost.price));
}

DriverActions FeedDriver::on_connected(Timestamp at) {
  connected_ = true;
  last_message_at_ = at;
  stall_reported_ = false;
  notice_.clear();
  // A book lost to a dropped connection can be rebuilt now that there is a stream again. A
  // wait in progress goes on: a new connection does not make the next snapshot any cheaper.
  if (machine_.state() == SyncState::OutOfSync) start_over();
  return {};
}

DriverActions FeedDriver::on_disconnected(Timestamp at, std::string_view reason) {
  connected_ = false;
  lose_trust(SyncEvent::ConnectionLost, DesyncCause::ConnectionLost, at);
  if (!reason.empty()) notice_ = "no connection: " + std::string(reason);
  // Diffs buffered before the break cannot be joined to what comes after it.
  book_.reset();
  forget_old_book();
  return {};
}

DriverActions FeedDriver::on_diff(const DepthDiff& diff, Timestamp received_at) {
  DriverActions actions;
  last_message_at_ = received_at;
  stall_reported_ = false;
  rate_.record(received_at);
  if (diff.symbol != symbol_) return actions;  // left over from before a symbol switch

  switch (book_.on_diff(diff)) {
    case DiffOutcome::Buffered:
    case DiffOutcome::Stale:
      break;
    case DiffOutcome::Applied:
      last_applied_at_ = received_at;
      remember_book();
      record_state(diff);
      if (breaks_invariant(received_at)) resync_later(received_at);
      if (waiting_reference_ && book_.synced()) {
        const DepthSnapshot reference = *waiting_reference_;
        consider_reference(reference, received_at);
      }
      break;
    case DiffOutcome::Gap:
      // BookSync has already discarded the book and kept this diff as the first buffered
      // event of the resync, so the book must not be reset here.
      lose_trust(SyncEvent::GapDetected, DesyncCause::Gap, received_at);
      forget_old_book();
      resync_later(received_at);
      machine_.on(SyncEvent::ResyncStarted);
      break;
  }
  maybe_request_sync(received_at, actions);
  return actions;
}

void FeedDriver::on_trade(const PublicTrade& trade, Timestamp received_at) {
  last_message_at_ = received_at;
  stall_reported_ = false;
  rate_.record(received_at);
  if (trade.symbol != symbol_) return;
  trades_.push_front(trade);
  while (trades_.size() > config_.viewer.trade_tape_size)
    trades_.pop_back();
}

DriverActions FeedDriver::on_snapshot(std::uint64_t request_id, const DepthSnapshot& snapshot,
                                      Timestamp at) {
  DriverActions actions;
  if (sync_request_ == request_id) {
    sync_request_.reset();
    if (!book_.wants_snapshot()) return actions;
    switch (book_.on_snapshot(snapshot)) {
      case SnapshotOutcome::Synced:
        machine_.on(SyncEvent::BookSynced);
        notice_.clear();
        match_is_current_ = false;  // a new book: the last comparison was of the old one
        misaligned_in_a_row_ = 0;
        check_unanswered_ = false;
        last_applied_at_ = at;
        next_reconcile_at_ = at + config_.reconcile.interval;
        remember_book();
        record_state(DepthDiff{});
        if (breaks_invariant(at)) {
          // The new book is already gone. The next snapshot may well be no better, so this
          // counts as a snapshot that could not be used.
          retry_sync_later(at);
        } else {
          retry_delay_ = kSnapshotRetryDelay;
        }
        break;
      case SnapshotOutcome::TooOld:
        retry_sync_later(at);
        break;
    }
  } else if (reference_request_ == request_id) {
    reference_request_.reset();
    check_unanswered_ = false;
    if (book_.synced()) consider_reference(snapshot, at);
  }
  // Anything else answers a request that was given up on.
  maybe_request_sync(at, actions);
  return actions;
}

DriverActions FeedDriver::on_snapshot_failed(std::uint64_t request_id, std::string_view error,
                                             bool rate_limited, Duration retry_after,
                                             Timestamp at) {
  if (rate_limited) {
    // The exchange said to stay away. Nothing is asked of the REST API until then.
    block_rest_until(at + (retry_after > Duration::zero() ? retry_after : kRateLimitPause));
  }
  if (sync_request_ == request_id) {
    sync_request_.reset();
    retry_sync_later(at);
    notice_ = "snapshot request failed: " + std::string(error);
  } else if (reference_request_ == request_id) {
    reference_request_.reset();
    check_unanswered_ = true;
    notice_ = "reconcile request failed: " + std::string(error);
  }
  return {};
}

DriverActions FeedDriver::on_tick(Timestamp now) {
  DriverActions actions;

  if (connected_ && !stall_reported_ && is_stalled(last_message_at_, now, invariant_limits_)) {
    stall_reported_ = true;
    // A silent stream cannot be told apart from a dead one, so the connection is replaced.
    // The disconnect that follows is what moves an untrusted state on; the event below is
    // only for a book that was trusted until now.
    if (machine_.trustworthy()) distrust_stream(DesyncCause::StalledStream, now);
    actions.reconnect_reason = "stream stalled";
    return actions;
  }

  if (machine_.trustworthy() && waiting_reference_ && now >= next_reconcile_at_) {
    // The exchange had these updates a whole interval ago and the stream has still not
    // delivered them. Trades may keep the stall check quiet; the depth updates have stopped.
    count_misaligned(waiting_reference_->last_update_id, now);
    distrust_stream(DesyncCause::StalledStream, now);
    actions.reconnect_reason = "depth updates stopped";
    return actions;
  }
  if (machine_.trustworthy() && misaligned_in_a_row_ >= kMaxMisalignedInARow) {
    distrust_stream(DesyncCause::ChecksMisaligned, now);
    actions.reconnect_reason = "checks not aligned with the book";
    return actions;
  }
  if (machine_.trustworthy() && frozen_and_unproven(now)) {
    distrust_stream(DesyncCause::StalledStream, now);
    actions.reconnect_reason = "no depth updates and no answer to checks";
    return actions;
  }

  maybe_request_sync(now, actions);

  if (machine_.trustworthy() && !reference_request_ && now >= next_reconcile_at_ &&
      now >= rest_blocked_until_) {
    next_reconcile_at_ = now + config_.reconcile.interval;
    reference_request_ = next_request_id_++;
    actions.snapshot_requests.push_back(SnapshotRequest{
        *reference_request_, SnapshotPurpose::Reference, config_.reconcile.snapshot_limit});
  }
  return actions;
}

DriverActions FeedDriver::request_resync(Timestamp now) {
  DriverActions actions;
  if (last_requested_resync_at_ && now - *last_requested_resync_at_ < kRequestedResyncSpacing) {
    return actions;
  }
  last_requested_resync_at_ = now;
  const bool was_trusted = machine_.trustworthy();
  start_over();
  next_sync_request_at_ = now;  // the user does not wait; the delays keep their lengths
  if (was_trusted) history_.record_desync(DesyncCause::Requested, now);
  notice_ = std::string(to_string(DesyncCause::Requested));
  maybe_request_sync(now, actions);
  return actions;
}

FeedView FeedDriver::view(std::size_t max_levels, Timestamp now) {
  FeedView view;
  view.exchange = config_.exchange.name;
  view.symbol = symbol_;
  view.state = machine_.state();
  view.trustworthy = machine_.trustworthy();

  view.book.update_id = shown_book_.update_id;
  const auto take = [max_levels](const std::vector<BookLevel>& levels) {
    const auto count = static_cast<std::ptrdiff_t>(std::min(max_levels, levels.size()));
    return std::vector<BookLevel>(levels.begin(), levels.begin() + count);
  };
  view.book.bids = take(shown_book_.bids);
  view.book.asks = take(shown_book_.asks);

  view.trades.assign(trades_.begin(), trades_.end());

  if (const auto sample = history_.latest()) {
    MatchRate rate;
    rate.bid_percent = match_percent(sample->bids);
    rate.ask_percent = match_percent(sample->asks);
    rate.compare_levels = reconcile_options_.compare_levels;
    rate.update_id = sample->update_id;
    rate.at = sample->at;
    rate.passed = sample->passed;
    rate.of_current_book = match_is_current_;
    view.match = rate;
  }
  view.reconciles_compared = history_.compared_total();
  view.reconciles_misaligned = history_.misaligned_total();
  view.desync_total = history_.desync_total();
  if (const auto desyncs = history_.desyncs(); !desyncs.empty()) {
    view.last_desync = desyncs.back();
  }

  view.connected = connected_;
  view.messages_per_second = rate_.per_second(now);
  view.notice = notice_;
  if (view.notice.empty() && connected_ && !view.trustworthy) {
    // Nothing is wrong with the stream; the feed is holding back a snapshot request. Say
    // so, or the screen sits at INITIALIZING with no reason given. This is what a pause
    // inherited across a symbol switch looks like.
    if (now < rest_blocked_until_) {
      view.notice = "waiting: the exchange asked for a pause in requests";
    } else if (now < next_sync_request_at_) {
      view.notice = "waiting before asking for a snapshot again";
    }
  }
  view.as_of = now;
  return view;
}

}  // namespace fauxchange::feed
