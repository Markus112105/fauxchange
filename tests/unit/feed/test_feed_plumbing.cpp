// The small pieces between the network and the book: the message queue, the rate meter and
// the reconnect backoff.

#include "common/clock.hpp"
#include "feed/message_queue.hpp"
#include "feed/rate_meter.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

using Catch::Approx;
using fauxchange::Timestamp;
using fauxchange::feed::Backoff;
using fauxchange::feed::BackoffPolicy;
using fauxchange::feed::MessageQueue;
using fauxchange::feed::RateMeter;
using std::chrono::milliseconds;
using std::chrono::seconds;

TEST_CASE("message queue: messages come out in the order they went in", "[queue]") {
  MessageQueue<std::string> queue;
  queue.push("one");
  queue.push("two");
  queue.push("three");

  CHECK(queue.size() == 3);
  CHECK(queue.try_pop() == "one");
  CHECK(queue.pop(milliseconds(0)) == "two");
  CHECK(queue.try_pop() == "three");
  CHECK_FALSE(queue.try_pop().has_value());
  CHECK(queue.high_water_mark() == 3);
}

TEST_CASE("message queue: pop gives up after the timeout", "[queue]") {
  MessageQueue<int> queue;
  const auto began = std::chrono::steady_clock::now();

  CHECK_FALSE(queue.pop(milliseconds(30)).has_value());

  CHECK(std::chrono::steady_clock::now() - began >= milliseconds(25));
}

TEST_CASE("message queue: a waiting consumer is woken by a push from another thread", "[queue]") {
  MessageQueue<int> queue;
  std::thread producer([&] {
    std::this_thread::sleep_for(milliseconds(20));
    queue.push(42);
  });

  const auto value = queue.pop(seconds(5));
  producer.join();

  CHECK(value == 42);
}

TEST_CASE("message queue: nothing is lost or reordered across threads", "[queue]") {
  constexpr int kProducers = 4;
  constexpr int kPerProducer = 5000;
  MessageQueue<std::pair<int, int>> queue;  // (producer, sequence number)

  std::vector<std::thread> producers;
  for (int producer = 0; producer < kProducers; ++producer) {
    producers.emplace_back([&queue, producer] {
      for (int n = 0; n < kPerProducer; ++n)
        queue.push({producer, n});
    });
  }

  std::vector<int> next(kProducers, 0);
  int received = 0;
  bool in_order = true;
  while (received < kProducers * kPerProducer) {
    const auto item = queue.pop(seconds(5));
    REQUIRE(item.has_value());
    in_order = in_order && item->second == next[static_cast<std::size_t>(item->first)];
    next[static_cast<std::size_t>(item->first)] = item->second + 1;
    ++received;
  }
  for (std::thread& producer : producers)
    producer.join();

  CHECK(in_order);  // each producer's messages kept their order
  CHECK(queue.size() == 0);
}

TEST_CASE("message queue: close wakes the consumer and keeps what was queued", "[queue]") {
  MessageQueue<int> queue;
  queue.push(1);
  queue.close();
  queue.push(2);  // dropped: the queue is closed

  CHECK(queue.closed());
  CHECK(queue.pop(seconds(5)) == 1);
  const auto began = std::chrono::steady_clock::now();
  CHECK_FALSE(queue.pop(seconds(5)).has_value());  // returns at once, not after 5 s
  CHECK(std::chrono::steady_clock::now() - began < seconds(1));
}

TEST_CASE("rate meter: averages over its window", "[rate]") {
  RateMeter meter(seconds(5));
  const Timestamp start = Timestamp::from_millis(1'000'000);

  CHECK(meter.per_second(start) == Approx(0.0));

  for (int i = 0; i < 50; ++i)
    meter.record(start + milliseconds(i * 100));  // 10 per second

  // The window is the five seconds up to and including `now`; all 50 arrivals are inside it.
  CHECK(meter.per_second(start + milliseconds(4950)) == Approx(10.0));
}

TEST_CASE("rate meter: forgets arrivals that have left the window", "[rate]") {
  RateMeter meter(seconds(5));
  const Timestamp start = Timestamp::from_millis(1'000'000);
  for (int i = 0; i < 10; ++i)
    meter.record(start);

  CHECK(meter.per_second(start + seconds(4)) == Approx(2.0));
  CHECK(meter.per_second(start + seconds(5)) == Approx(0.0));
  CHECK(meter.in_window() == 0);
}

TEST_CASE("backoff: doubles from the initial delay up to the cap", "[backoff]") {
  Backoff backoff(BackoffPolicy{milliseconds(500), milliseconds(3000), milliseconds(10000)});

  CHECK(backoff.next() == milliseconds(500));
  CHECK(backoff.next() == milliseconds(1000));
  CHECK(backoff.next() == milliseconds(2000));
  CHECK(backoff.next() == milliseconds(3000));
  CHECK(backoff.next() == milliseconds(3000));
}

TEST_CASE("backoff: only a connection that lasted resets the delay", "[backoff]") {
  Backoff backoff(BackoffPolicy{milliseconds(500), milliseconds(30000), milliseconds(10000)});
  CHECK(backoff.next() == milliseconds(500));
  CHECK(backoff.next() == milliseconds(1000));

  SECTION("a connection that died quickly keeps the delay growing") {
    backoff.connection_ended(milliseconds(200));
    CHECK(backoff.next() == milliseconds(2000));
  }
  SECTION("a connection that was stable starts over") {
    backoff.connection_ended(milliseconds(10000));
    CHECK(backoff.next() == milliseconds(500));
  }
}
