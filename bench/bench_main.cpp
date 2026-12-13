// bench: throughput and latency of the matching engine, measured by calling it directly.
//
// Nothing on the measured path touches the network, JSON, or logging. This is an edge tool,
// so unlike the engine it is allowed to read a clock (std::chrono::steady_clock).
//
// Method, per trial:
//   1. Throughput pass: a fresh book, all orders submitted in a tight loop, one timer around
//      the whole loop. No per-order clock reads, so they cannot inflate the result.
//   2. Latency pass: a fresh book, the same orders, one timer around every add(). The clock
//      reads cost a few tens of nanoseconds each, which is included in the percentiles.
// The reported figure for each metric is the median across trials.
//
// STATUS: skeleton. The harness is complete, but the engine is not: until Phase 1 is
// implemented it reports that and exits with status 1. The workload (order mix, book depth,
// cancels) is a starting point for the project owner to tune.

#include "engine/not_implemented.hpp"
#include "engine/order_book.hpp"
#include "engine/types.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#if defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(__linux__)
#include <fstream>
#endif

namespace {

using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::engine::AccountId;
using fauxchange::engine::Order;
using fauxchange::engine::OrderBook;
using fauxchange::engine::OrderId;
using fauxchange::engine::OrderType;
using fauxchange::engine::Side;
using fauxchange::engine::TimeInForce;

using SteadyClock = std::chrono::steady_clock;

struct Options {
  std::size_t orders = 100'000;
  std::size_t trials = 5;
  std::uint64_t seed = 1;
};

constexpr std::string_view kUsage =
    "Usage: bench [--orders N] [--trials N] [--seed N]\n"
    "\n"
    "  --orders N  orders submitted per trial (default 100000)\n"
    "  --trials N  number of trials; the median is reported (default 5)\n"
    "  --seed N    seed for the generated order flow (default 1)\n";

// Parses a whole non-negative number. Returns false, leaving `out` untouched, on anything else.
bool parse_number(std::string_view text, std::uint64_t& out) {
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || end != text.data() + text.size()) return false;
  out = value;
  return true;
}

// A fixed linear congruential generator, so the order flow for a given seed is identical on
// every platform. The <random> distributions do not give that guarantee.
class Lcg {
 public:
  explicit Lcg(std::uint64_t seed) : state_(seed) {}

  std::uint64_t below(std::uint64_t bound) {
    state_ = state_ * 6364136223846793005ULL + 1442695040888963407ULL;
    return (state_ >> 33) % bound;
  }

 private:
  std::uint64_t state_;
};

// GTC limit orders on both sides, priced 99.80 to 100.20 in 0.01 steps, sized 0.1 to 5.0.
// Buys and sells overlap, so a large share of orders match on arrival.
std::vector<Order> generate_orders(std::size_t count, std::uint64_t seed) {
  Lcg rng{seed};
  std::vector<Order> orders;
  orders.reserve(count);

  for (std::size_t i = 0; i < count; ++i) {
    Order order;
    order.id = static_cast<OrderId>(i + 1);
    order.account = static_cast<AccountId>(1 + rng.below(100));
    order.side = rng.below(2) == 0 ? Side::Buy : Side::Sell;
    order.type = OrderType::Limit;
    order.time_in_force = TimeInForce::GTC;
    order.price =
        Price::from_raw(9'980'000'000 + static_cast<std::int64_t>(rng.below(41)) * 1'000'000);
    order.quantity = Quantity::from_raw(static_cast<std::int64_t>(1 + rng.below(50)) * 10'000'000);
    orders.push_back(order);
  }
  return orders;
}

struct TrialResult {
  double orders_per_second = 0;
  double p50_ns = 0;
  double p99_ns = 0;
  std::size_t events = 0;  // also keeps the engine's output observable to the optimizer
};

// Nearest-rank percentile of a sorted sample.
double percentile(const std::vector<std::uint64_t>& sorted, unsigned percent) {
  const std::size_t rank = (sorted.size() * percent + 99) / 100;  // ceil(n * p / 100)
  return static_cast<double>(sorted[rank == 0 ? 0 : rank - 1]);
}

TrialResult run_trial(const std::vector<Order>& orders) {
  TrialResult result;

  {
    OrderBook book;
    const auto start = SteadyClock::now();
    for (const Order& order : orders) {
      result.events += book.add(order).size();
    }
    const std::chrono::duration<double> elapsed = SteadyClock::now() - start;
    result.orders_per_second = static_cast<double>(orders.size()) / elapsed.count();
  }

  {
    OrderBook book;
    std::vector<std::uint64_t> latencies;
    latencies.reserve(orders.size());
    std::size_t events = 0;
    for (const Order& order : orders) {
      const auto start = SteadyClock::now();
      events += book.add(order).size();
      const auto elapsed = SteadyClock::now() - start;
      latencies.push_back(static_cast<std::uint64_t>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()));
    }
    // A deterministic engine produces the same events in both passes.
    if (events != result.events) {
      std::fprintf(stderr, "bench: warning: the two passes produced different event counts\n");
    }
    std::sort(latencies.begin(), latencies.end());
    result.p50_ns = percentile(latencies, 50);
    result.p99_ns = percentile(latencies, 99);
  }

  return result;
}

double median(std::vector<double> values) {
  std::sort(values.begin(), values.end());
  const std::size_t middle = values.size() / 2;
  return values.size() % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2;
}

std::string cpu_model() {
#if defined(__APPLE__)
  char buffer[256] = {};
  std::size_t size = sizeof(buffer) - 1;
  if (sysctlbyname("machdep.cpu.brand_string", buffer, &size, nullptr, 0) == 0) return buffer;
#elif defined(__linux__)
  std::ifstream cpuinfo("/proc/cpuinfo");
  for (std::string line; std::getline(cpuinfo, line);) {
    if (line.rfind("model name", 0) == 0) {
      const std::size_t colon = line.find(':');
      if (colon != std::string::npos) return line.substr(line.find_first_not_of(" \t", colon + 1));
    }
  }
#endif
  return "unknown";
}

void print_header(const Options& options) {
  std::printf("fauxchange engine benchmark\n");
  std::printf("  cpu:       %s\n", cpu_model().c_str());
  std::printf("  compiler:  %s\n", FAUXCHANGE_COMPILER);
  std::printf("  build:     %s (flags: %s)\n", FAUXCHANGE_BUILD_TYPE, FAUXCHANGE_CXX_FLAGS);
  std::printf("  workload:  %zu GTC limit orders per trial, seed %llu, %zu trials\n",
              options.orders, static_cast<unsigned long long>(options.seed), options.trials);
  if (std::string_view{FAUXCHANGE_BUILD_TYPE} != "Release") {
    std::printf("  WARNING:   not a Release build; these numbers are not meaningful\n");
  }
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  // Every option takes one value, so arguments are consumed in pairs.
  int i = 1;
  while (i < argc) {
    const std::string_view arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      std::fputs(kUsage.data(), stdout);
      return 0;
    }

    std::uint64_t value = 0;
    const bool has_value = i + 1 < argc && parse_number(argv[i + 1], value);
    if (arg == "--orders" && has_value && value > 0) {
      options.orders = static_cast<std::size_t>(value);
    } else if (arg == "--trials" && has_value && value > 0) {
      options.trials = static_cast<std::size_t>(value);
    } else if (arg == "--seed" && has_value) {
      options.seed = value;
    } else {
      std::fprintf(stderr, "bench: bad argument: %s\n\n%s", argv[i], kUsage.data());
      return 2;
    }
    i += 2;
  }

  print_header(options);
  const std::vector<Order> orders = generate_orders(options.orders, options.seed);

  try {
    std::vector<double> throughput;
    std::vector<double> p50;
    std::vector<double> p99;

    std::printf("  %-7s %14s %10s %10s %10s\n", "trial", "orders/sec", "p50 ns", "p99 ns",
                "events");
    for (std::size_t trial = 1; trial <= options.trials; ++trial) {
      const TrialResult result = run_trial(orders);
      std::printf("  %-7zu %14.0f %10.0f %10.0f %10zu\n", trial, result.orders_per_second,
                  result.p50_ns, result.p99_ns, result.events);
      throughput.push_back(result.orders_per_second);
      p50.push_back(result.p50_ns);
      p99.push_back(result.p99_ns);
    }
    std::printf("  %-7s %14.0f %10.0f %10.0f\n", "median", median(throughput), median(p50),
                median(p99));
    return 0;
  } catch (const fauxchange::engine::NotImplemented& error) {
    std::printf("  No results: the matching engine is not implemented yet.\n");
    std::printf("  %s\n", error.what());
    return 1;
  }
}
