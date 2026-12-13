// Engine specification, part 6: determinism.
//
// The same command sequence, applied to a fresh book, must always produce the same events
// and the same final state. This is the property record-and-replay is built on.
//
// These tests can only compare runs inside one process. Agreement across runs and across
// Linux and macOS additionally needs state_hash() to avoid everything listed on its
// declaration (pointers, unordered iteration order, std::hash).

#include "engine/support.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

using namespace fauxchange::engine;
using namespace fauxchange::engine::testing;
using fauxchange::Price;
using fauxchange::Quantity;

namespace {

struct Cancel {
  OrderId order_id = 0;
};

using Command = std::variant<Order, Cancel>;

Events apply(OrderBook& book, const Command& command) {
  if (const Order* order = std::get_if<Order>(&command)) return book.add(*order);
  return book.cancel(std::get<Cancel>(command).order_id);
}

struct RunResult {
  std::vector<Events> events;         // one entry per command
  std::vector<std::uint64_t> hashes;  // state hash after each command
  DepthSnapshot final_depth;

  friend bool operator==(const RunResult&, const RunResult&) = default;
};

RunResult run(const std::vector<Command>& commands) {
  OrderBook book;
  RunResult result;
  for (const Command& command : commands) {
    result.events.push_back(apply(book, command));
    result.hashes.push_back(book.state_hash());
  }
  result.final_depth = book.depth(1000);
  return result;
}

// A small script that touches every code path: resting, crossing, partial fills, market
// orders, IOC, FOK, cancels that succeed and cancels that are rejected.
std::vector<Command> scripted_commands() {
  return {
      limit(1, Side::Sell, "100.10", "2"),
      limit(2, Side::Sell, "100.10", "3"),
      limit(3, Side::Sell, "100.20", "5"),
      limit(4, Side::Buy, "99.90", "4"),
      limit(5, Side::Buy, "99.80", "6"),
      limit(6, Side::Buy, "100.10", "3"),  // fills order 1 and part of order 2
      Cancel{2},                           // partially filled
      market(7, Side::Sell, "5"),          // walks 99.90 and into 99.80
      limit(8, Side::Buy, "100.20", "9", TimeInForce::IOC),
      limit(9, Side::Sell, "99.00", "50", TimeInForce::FOK),  // cannot fill: killed
      Cancel{9},                                              // rejected: not on the book
      Cancel{12345},                                          // rejected: never existed
      limit(10, Side::Sell, "99.80", "1", TimeInForce::FOK),  // fills
      market(11, Side::Buy, "1"),                             // no asks left: canceled in full
      limit(12, Side::Sell, "101.00", "7"),
      Cancel{5},
  };
}

// A fixed linear congruential generator. Unlike the <random> distributions, its output is
// the same on every standard library, so the generated command stream is too.
class Lcg {
 public:
  explicit Lcg(std::uint64_t seed) : state_(seed) {}

  /// A value in [0, bound).
  std::uint64_t below(std::uint64_t bound) {
    state_ = state_ * 6364136223846793005ULL + 1442695040888963407ULL;
    return (state_ >> 33) % bound;
  }

 private:
  std::uint64_t state_;
};

std::vector<Command> generated_commands(std::uint64_t seed, std::size_t count) {
  Lcg rng{seed};
  std::vector<Command> commands;
  commands.reserve(count);

  OrderId next_id = 1;
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint64_t kind = rng.below(100);

    if (kind < 15 && next_id > 1) {
      // Cancel some earlier order; many of these are already gone, which is the point.
      commands.emplace_back(Cancel{1 + rng.below(next_id - 1)});
      continue;
    }

    Order order;
    order.id = next_id++;
    order.account = static_cast<AccountId>(order.id);
    order.side = rng.below(2) == 0 ? Side::Buy : Side::Sell;
    // 0.1 to 5.0 in steps of 0.1.
    order.quantity = Quantity::from_raw(static_cast<std::int64_t>(1 + rng.below(50)) * 10'000'000);

    if (kind < 22) {
      order.type = OrderType::Market;
    } else {
      order.type = OrderType::Limit;
      // 99.80 to 100.20 in steps of 0.01, so buys and sells overlap and trade often.
      order.price =
          Price::from_raw(9'980'000'000 + static_cast<std::int64_t>(rng.below(41)) * 1'000'000);
      if (kind < 32) {
        order.time_in_force = TimeInForce::IOC;
      } else if (kind < 40) {
        order.time_in_force = TimeInForce::FOK;
      } else {
        order.time_in_force = TimeInForce::GTC;
      }
    }
    commands.emplace_back(order);
  }
  return commands;
}

std::size_t count_trades(const RunResult& result) {
  std::size_t trades = 0;
  for (const Events& events : result.events) {
    for (const Event& event : events) {
      if (std::holds_alternative<Trade>(event)) ++trades;
    }
  }
  return trades;
}

}  // namespace

TEST_CASE("the same scripted commands give the same events and state hash",
          "[engine][determinism]") {
  const std::vector<Command> commands = scripted_commands();

  const RunResult first = run(commands);
  const RunResult second = run(commands);

  REQUIRE(first.events.size() == commands.size());
  // The script is only a useful check if it actually trades.
  REQUIRE(count_trades(first) > 0);

  CHECK(first.events == second.events);
  CHECK(first.hashes == second.hashes);
  CHECK(first.final_depth == second.final_depth);
}

TEST_CASE("a long generated command stream replays identically", "[engine][determinism]") {
  const std::vector<Command> commands = generated_commands(/*seed=*/20261213, /*count=*/5000);

  const RunResult first = run(commands);
  const RunResult second = run(commands);
  const RunResult third = run(commands);

  REQUIRE(count_trades(first) > 100);

  // Compare the whole history, not only the end: the hash after every single command.
  CHECK(first == second);
  CHECK(first == third);
}

TEST_CASE("different command streams end in different states", "[engine][determinism]") {
  const RunResult a = run(generated_commands(/*seed=*/1, /*count=*/500));
  const RunResult b = run(generated_commands(/*seed=*/2, /*count=*/500));

  // Guards against a state hash that is constant or ignores most of the state.
  CHECK(a.final_depth != b.final_depth);
  CHECK(a.hashes.back() != b.hashes.back());
}

TEST_CASE("the state hash depends on every part of a resting order", "[engine][determinism]") {
  const auto hash_of = [](const Order& order) {
    OrderBook book;
    (void)book.add(order);
    return book.state_hash();
  };

  const std::uint64_t empty = OrderBook{}.state_hash();
  const std::uint64_t base = hash_of(limit(1, Side::Buy, "100.00", "5"));

  CHECK(base != empty);
  CHECK(base != hash_of(limit(1, Side::Buy, "100.01", "5")));   // price
  CHECK(base != hash_of(limit(1, Side::Buy, "100.00", "6")));   // quantity
  CHECK(base != hash_of(limit(1, Side::Sell, "100.00", "5")));  // side
  CHECK(base != hash_of(limit(2, Side::Buy, "100.00", "5")));   // order id

  // And it is a function of the state: asking twice gives the same answer.
  CHECK(base == hash_of(limit(1, Side::Buy, "100.00", "5")));
}

TEST_CASE("the state hash depends on queue order within a price level", "[engine][determinism]") {
  OrderBook first_then_second;
  (void)first_then_second.add(limit(1, Side::Buy, "100.00", "5"));
  (void)first_then_second.add(limit(2, Side::Buy, "100.00", "5"));

  OrderBook second_then_first;
  (void)second_then_first.add(limit(2, Side::Buy, "100.00", "5"));
  (void)second_then_first.add(limit(1, Side::Buy, "100.00", "5"));

  // Same depth, different time priority: these books will trade differently, so they are
  // different states.
  CHECK(first_then_second.depth(10) == second_then_first.depth(10));
  CHECK(first_then_second.state_hash() != second_then_first.state_hash());
}

TEST_CASE("reading the book does not change its state", "[engine][determinism]") {
  OrderBook book;
  (void)book.add(limit(1, Side::Buy, "99.00", "5"));
  (void)book.add(limit(2, Side::Sell, "101.00", "5"));
  const std::uint64_t before = book.state_hash();

  (void)book.best_bid();
  (void)book.best_ask();
  (void)book.depth(10);

  CHECK(book.state_hash() == before);
}
