#include "feed/live_feed.hpp"

#include "feed/book_sync/book_sync.hpp"
#include "feed/endpoints.hpp"
#include "feed/feed_driver.hpp"
#include "feed/message_queue.hpp"
#include "feed/not_implemented.hpp"
#include "feed/parse.hpp"
#include "feed/published.hpp"
#include "feed/rest_client/rest_client.hpp"
#include "feed/verifier/history.hpp"
#include "feed/verifier/invariants.hpp"
#include "feed/verifier/reconcile.hpp"
#include "feed/verifier/sync_state_machine.hpp"
#include "feed/ws_client/ws_client.hpp"

#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/io_context.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <utility>
#include <variant>

namespace fauxchange::feed {

namespace asio = boost::asio;

namespace {

// How long the feed thread waits for a message before doing its periodic work anyway.
constexpr std::chrono::milliseconds kTick{100};
// Messages handled between two published views when the queue is busy.
constexpr std::size_t kBatch = 256;
// Book levels per side in a published view. The viewer shows at most this many.
constexpr std::size_t kPublishedLevels = 50;
// The least time between two changes of symbol. Each one opens a new connection and costs a
// full sync snapshot (request weight 250). One every five seconds is 3000 a minute for the
// snapshots the switches themselves cause, half of what the exchange allows, however long
// the key is held down. Retries and requested resyncs are paced by the driver, and that
// pacing is handed from each driver to the next.
constexpr std::chrono::seconds kMinSwitchInterval{5};

// What the network thread puts on the queue.
struct StreamIn {
  Timestamp received_at;
  StreamMessage message;
};
struct SnapshotIn {
  std::uint64_t epoch = 0;
  std::uint64_t request_id = 0;
  Timestamp at;
  std::optional<DepthSnapshot> snapshot;
  std::string error;
  bool rate_limited = false;
  Duration retry_after{0};
};
struct ConnectionIn {
  WsEvent event;
};
// What the UI thread puts on the queue.
struct ResyncIn {};
struct SwitchIn {
  std::string symbol;
};

using Inbound = std::variant<StreamIn, SnapshotIn, ConnectionIn, ResyncIn, SwitchIn>;

}  // namespace

class LiveFeed::Impl {
 public:
  Impl(FeedConfig config, const Clock& clock)
      : config_(std::move(config)),
        clock_(clock),
        rest_(io_, clock_, rest_config()),
        ws_(io_, clock_, ws_config(), ws_handlers()) {}

  ~Impl() { stop(); }

  void start(const std::string& symbol) {
    driver_ = std::make_unique<FeedDriver>(config_, symbol);
    publish(clock_.now());
    network_thread_ = std::thread([this] {
      const auto keep_running = asio::make_work_guard(io_);
      io_.run();
    });
    feed_thread_ = std::thread([this] { run(); });
    ws_.start(stream_target(symbol));
  }

  void stop() {
    if (stopping_.exchange(true)) return;
    ws_.stop();
    queue_.close();
    if (feed_thread_.joinable()) feed_thread_.join();
    io_.stop();
    if (network_thread_.joinable()) network_thread_.join();
  }

  void request_resync() { queue_.push(ResyncIn{}); }
  void switch_symbol(const std::string& symbol) { queue_.push(SwitchIn{symbol}); }
  [[nodiscard]] std::shared_ptr<const FeedView> view() const { return published_.get(); }

 private:
  [[nodiscard]] RestClientConfig rest_config() const {
    RestClientConfig config;
    config.host = config_.exchange.rest_base_url.host;
    config.port = config_.exchange.rest_base_url.port;
    config.ca_file = config_.exchange.ca_file;
    return config;
  }

  [[nodiscard]] WsClientConfig ws_config() const {
    WsClientConfig config;
    config.host = config_.exchange.ws_base_url.host;
    config.port = config_.exchange.ws_base_url.port;
    config.ca_file = config_.exchange.ca_file;
    return config;
  }

  // These run on the network thread. They parse and enqueue, and nothing else.
  [[nodiscard]] WsHandlers ws_handlers() {
    WsHandlers handlers;
    handlers.on_event = [this](const WsEvent& event) { queue_.push(ConnectionIn{event}); };
    handlers.on_text = [this](std::uint64_t, Timestamp received_at, std::string_view text) {
      queue_.push(StreamIn{received_at, parse_stream_message(text)});
    };
    return handlers;
  }

  [[nodiscard]] std::string stream_target(const std::string& symbol) const {
    return combined_stream_target(
        config_.exchange.ws_base_url,
        {depth_stream_name(symbol, config_.depth_update_ms), trade_stream_name(symbol)});
  }

  // --- Everything below runs on the feed thread. ---------------------------------------

  void run() {
    try {
      while (!stopping_) {
        std::optional<Inbound> item = queue_.pop(kTick);
        for (std::size_t handled = 0; item && handled < kBatch; ++handled) {
          std::visit([this](auto& in) { handle(in); }, *item);
          item = queue_.try_pop();
        }
        if (item) std::visit([this](auto& in) { handle(in); }, *item);

        const Timestamp now = clock_.now();
        perform(driver_->on_tick(now));
        publish(now);
      }
    } catch (const std::exception& error) {
      // Most likely NotImplemented from owner code that is not written yet. The feed cannot
      // go on, and says so instead of showing a book nobody is maintaining.
      FeedView last = *published_.get();
      last.trustworthy = false;
      last.stopped = true;
      last.notice = error.what();
      published_.set(std::move(last));
      // Nobody reads the queue from here on, so stop filling it.
      ws_.stop();
      queue_.close();
    }
  }

  void handle(StreamIn& in) {
    if (const auto* diff = std::get_if<DepthDiff>(&in.message)) {
      perform(driver_->on_diff(*diff, in.received_at));
    } else if (const auto* trade = std::get_if<PublicTrade>(&in.message)) {
      driver_->on_trade(*trade, in.received_at);
    } else if (std::holds_alternative<ParseError>(in.message)) {
      ++parse_errors_;
    }
    // Anything else (a message this feed does not read) is not a sign of a live stream.
  }

  void handle(SnapshotIn& in) {
    if (in.epoch != epoch_) {
      // Asked for on behalf of a symbol we have since left, so the answer itself is of no
      // use. A rate-limit answer still counts: it is addressed to this machine, whichever
      // symbol the request was about.
      if (in.rate_limited) {
        driver_->block_rest_until(in.at + (in.retry_after > Duration::zero()
                                               ? in.retry_after
                                               : FeedDriver::kRateLimitPause));
      }
      return;
    }
    if (in.snapshot) {
      perform(driver_->on_snapshot(in.request_id, *in.snapshot, in.at));
    } else {
      perform(driver_->on_snapshot_failed(in.request_id, in.error, in.rate_limited, in.retry_after,
                                          in.at));
    }
  }

  void handle(ConnectionIn& in) {
    if (in.event.kind == WsEventKind::Connected) {
      perform(driver_->on_connected(in.event.at));
    } else {
      perform(driver_->on_disconnected(in.event.at, in.event.detail));
    }
  }

  void handle(ResyncIn&) { perform(driver_->request_resync(clock_.now())); }

  void handle(SwitchIn& in) {
    if (in.symbol == driver_->symbol()) return;
    // A held-down key must not open a connection to the exchange per key repeat.
    const Timestamp now = clock_.now();
    if (last_switch_at_ && now - *last_switch_at_ < kMinSwitchInterval) return;
    last_switch_at_ = now;
    ++epoch_;
    // The new driver starts with an empty book and keeps what the old one had learned about
    // pacing: a rate-limit pause, a retry wait or the spacing of requested resyncs does not
    // end because the symbol changed.
    const FeedDriver::Pacing pacing = driver_->pacing();
    driver_ = std::make_unique<FeedDriver>(config_, in.symbol);
    driver_->inherit(pacing);
    ws_.switch_target(stream_target(in.symbol));
  }

  void perform(const DriverActions& actions) {
    for (const SnapshotRequest& request : actions.snapshot_requests) {
      rest_.async_get(
          depth_snapshot_target(config_.exchange.rest_base_url, driver_->symbol(), request.limit),
          // Runs on the network thread: parse and enqueue.
          [this, epoch = epoch_, id = request.id](HttpResult result) {
            SnapshotIn in;
            in.epoch = epoch;
            in.request_id = id;
            in.at = result.received_at;
            if (result.ok()) {
              SnapshotParse parsed = parse_depth_snapshot(result.body);
              if (auto* snapshot = std::get_if<DepthSnapshot>(&parsed)) {
                in.snapshot = std::move(*snapshot);
              } else {
                in.error = std::get<ParseError>(parsed).message;
              }
            } else {
              in.error =
                  result.error.empty() ? "HTTP " + std::to_string(result.status) : result.error;
              in.rate_limited = result.status == 429 || result.status == 418;
              if (result.retry_after) in.retry_after = *result.retry_after;
            }
            queue_.push(std::move(in));
          });
    }
    if (!actions.reconnect_reason.empty()) ws_.reconnect(actions.reconnect_reason);
  }

  void publish(Timestamp now) {
    FeedView view = driver_->view(kPublishedLevels, now);
    view.reconnects = ws_.reconnects();
    view.parse_errors = parse_errors_;
    published_.set(std::move(view));
  }

  const FeedConfig config_;
  const Clock& clock_;

  asio::io_context io_{1};
  RestClient rest_;
  WsClient ws_;
  MessageQueue<Inbound> queue_;
  Published<FeedView> published_;
  std::atomic<bool> stopping_{false};

  // Feed thread only.
  std::unique_ptr<FeedDriver> driver_;
  std::uint64_t epoch_ = 0;
  std::uint64_t parse_errors_ = 0;
  std::optional<Timestamp> last_switch_at_;

  std::thread network_thread_;
  std::thread feed_thread_;
};

LiveFeed::LiveFeed(FeedConfig config, const Clock& clock)
    : impl_(std::make_unique<Impl>(std::move(config), clock)) {}

LiveFeed::~LiveFeed() = default;

void LiveFeed::start(const std::string& symbol) {
  impl_->start(symbol);
}

void LiveFeed::stop() {
  impl_->stop();
}

void LiveFeed::request_resync() {
  impl_->request_resync();
}

void LiveFeed::switch_symbol(const std::string& symbol) {
  impl_->switch_symbol(symbol);
}

std::shared_ptr<const FeedView> LiveFeed::view() const {
  return impl_->view();
}

std::string LiveFeed::missing_owner_code() {
  // Calls one cheap function from each owner-written piece. They are pure, so calling them
  // with empty arguments has no effect beyond finding out whether they exist yet.
  try {
    const BookSync book;
    static_cast<void>(book.synced());
    static_cast<void>(book.wants_snapshot());
    static_cast<void>(book.view(1));
    const SyncStateMachine machine;
    static_cast<void>(machine.state());
    static_cast<void>(machine.trustworthy());
    static_cast<void>(check_book(BookFacts{}, InvariantLimits{}));
    static_cast<void>(is_stalled(Timestamp{}, Timestamp{}, InvariantLimits{}));
    static_cast<void>(reconcile(BookView{}, DepthSnapshot{}, ReconcileOptions{}));
    static_cast<void>(match_percent(SideMatch{}));
    static_cast<void>(align(0, 0));
    const VerifierHistory history(1);
    static_cast<void>(history.latest());
    static_cast<void>(history.desyncs());
  } catch (const NotImplemented& error) {
    return error.what();
  }
  return {};
}

}  // namespace fauxchange::feed
