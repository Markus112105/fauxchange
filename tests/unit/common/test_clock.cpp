#include "common/clock.hpp"

#include "support/printers.hpp"  // IWYU pragma: keep

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <stdexcept>

using fauxchange::Clock;
using fauxchange::Duration;
using fauxchange::SystemClock;
using fauxchange::Timestamp;
using fauxchange::VirtualClock;

using namespace std::chrono_literals;

namespace {

// Code under test only ever sees the interface.
Timestamp read(const Clock& clock) {
  return clock.now();
}

}  // namespace

TEST_CASE("Timestamp converts between milliseconds and microseconds", "[common][clock]") {
  CHECK(Timestamp::from_millis(1'499'827'319'559).micros == 1'499'827'319'559'000);
  CHECK(Timestamp::from_millis(1'499'827'319'559).to_millis() == 1'499'827'319'559);

  // to_millis truncates: 559.999 ms is still millisecond 559.
  CHECK(Timestamp::from_micros(1'499'827'319'559'999).to_millis() == 1'499'827'319'559);
}

TEST_CASE("Timestamp arithmetic", "[common][clock]") {
  const Timestamp start = Timestamp::from_millis(1'000);

  CHECK(start + 250ms == Timestamp::from_millis(1'250));
  CHECK(start + Duration{1} == Timestamp::from_micros(1'000'001));
  CHECK(Timestamp::from_millis(1'250) - start == 250ms);
  CHECK(start < start + 1us);
}

TEST_CASE("VirtualClock stands still until it is moved", "[common][clock]") {
  const Timestamp start = Timestamp::from_millis(1'499'827'319'559);
  VirtualClock clock{start};

  CHECK(read(clock) == start);
  CHECK(read(clock) == start);

  clock.advance(1500ms);
  CHECK(read(clock) == Timestamp::from_millis(1'499'827'321'059));

  clock.advance(Duration::zero());
  CHECK(read(clock) == Timestamp::from_millis(1'499'827'321'059));

  clock.set(Timestamp::from_millis(1'499'827'400'000));
  CHECK(read(clock) == Timestamp::from_millis(1'499'827'400'000));
}

TEST_CASE("VirtualClock starts at the epoch by default", "[common][clock]") {
  const VirtualClock clock;
  CHECK(clock.now() == Timestamp{});
}

TEST_CASE("VirtualClock never goes backwards", "[common][clock]") {
  const Timestamp start = Timestamp::from_millis(5'000);
  VirtualClock clock{start};

  CHECK_THROWS_AS(clock.advance(-1us), std::invalid_argument);
  CHECK_THROWS_AS(clock.set(Timestamp::from_millis(4'999)), std::invalid_argument);
  // A rejected move leaves the clock where it was.
  CHECK(clock.now() == start);

  // Setting the current time again is allowed; several replayed events can share a timestamp.
  CHECK_NOTHROW(clock.set(start));
  CHECK(clock.now() == start);
}

TEST_CASE("SystemClock reports the wall clock in microseconds", "[common][clock]") {
  const SystemClock clock;

  const auto wall =
      std::chrono::duration_cast<Duration>(std::chrono::system_clock::now().time_since_epoch());
  const Timestamp now = read(clock);

  // Loose bounds: this proves the unit and the epoch are right without being flaky.
  const Duration difference = now - Timestamp::from_micros(wall.count());
  CHECK(difference > -5s);
  CHECK(difference < 5s);
  CHECK(now > Timestamp::from_millis(1'735'689'600'000));  // 2025-01-01T00:00:00Z
}
