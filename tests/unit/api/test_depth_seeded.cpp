// GET /api/v3/depth on a server that holds seeded books: start-up inputs A, B and C of
// tickets/0001-depth/design.md, section 6.2.
//
// Every test case in this file goes through the engine. The books are filled through
// OrderBook::add() and read through OrderBook::depth(). Until 2026-12-28 neither existed and
// each test case here failed on the engine's NotImplemented, thrown by OrderBook::add inside
// make_books() (design 7.3). On that day both were written at the owner's request, add() for
// resting limit orders only (see the status in src/engine/order_book.hpp), and since then
// the test cases here pass. Do not make them pass by other means, and do not skip or weaken
// them (CLAUDE.md). They still carry the tag [engine], so they run under `ctest -L engine`
// and not with the tests that must pass.
//
// Where the expected levels come from: seed_orders(), the procedure of design 6.4, which
// test_seed_orders.cpp checks against every level the design writes out. Levels the design
// writes out are also compared here as the literal strings of section 6.5. No expected value
// is taken from a book or from a response.

#include "api/books.hpp"
#include "api/rest/router.hpp"
#include "api/seed_orders.hpp"
#include "common/clock.hpp"
#include "common/config.hpp"
#include "common/fixed_point.hpp"
#include "engine/order_book.hpp"
#include "engine/types.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using fauxchange::Config;
using fauxchange::parse_config;
using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::VirtualClock;
using fauxchange::api::Books;
using fauxchange::api::make_books;
using fauxchange::api::seed_orders;
using fauxchange::api::rest::Request;
using fauxchange::api::rest::Response;
using fauxchange::api::rest::Router;
namespace engine = fauxchange::engine;
namespace http = boost::beast::http;

namespace {

constexpr std::uint64_t kSeedA = 42;
constexpr std::uint64_t kSeedB = 271828;
constexpr std::uint64_t kLastUpdateId = 730214;
constexpr std::uint64_t kLargestLastUpdateId = 9007199254740991;  // input C

// A start-up input of design 6.2: the two symbols, and `seeded_books` with the given values.
// Input A is (42, 730214), B is (271828, 730214), C is (42, 9007199254740991).
Config input(std::uint64_t seed, std::uint64_t last_update_id) {
  return parse_config(R"({
    "symbols": [
      {"symbol": "BTCUSDT", "base_asset": "BTC", "quote_asset": "USDT",
       "tick_size": "0.01", "step_size": "0.00001"},
      {"symbol": "ETHUSDT", "base_asset": "ETH", "quote_asset": "USDT",
       "tick_size": "0.01", "step_size": "0.0001"}
    ],
    "seeded_books": {"seed": )" +
                      std::to_string(seed) + R"(, "last_update_id": )" +
                      std::to_string(last_update_id) + "}}");
}

// One level as a response carries it.
struct Level {
  std::string price;
  std::string quantity;

  friend bool operator==(const Level&, const Level&) = default;
};

struct SeededBook {
  std::vector<Level> bids;  // best first
  std::vector<Level> asks;  // best first
};

// The seeded book of the symbol at `position` of design 6.2 (0 is BTCUSDT, 1 is ETHUSDT),
// from the procedure of design 6.4.
SeededBook seeded_book(std::uint64_t seed, std::size_t position) {
  const Price tick = *Price::parse("0.01");
  const Quantity step = *Quantity::parse(position == 0 ? "0.00001" : "0.0001");
  SeededBook book;
  for (const engine::Order& order : seed_orders(seed, position, tick, step)) {
    auto& side = order.side == engine::Side::Buy ? book.bids : book.asks;
    side.push_back(Level{order.price.to_string(), order.quantity.to_string()});
  }
  return book;
}

std::vector<Level> first(const std::vector<Level>& levels, std::size_t count) {
  return {levels.begin(),
          levels.begin() + static_cast<std::ptrdiff_t>(std::min(count, levels.size()))};
}

std::vector<Level> strings(const std::vector<engine::PriceLevel>& levels) {
  std::vector<Level> out;
  out.reserve(levels.size());
  for (const engine::PriceLevel& level : levels) {
    out.push_back(Level{level.price.to_string(), level.quantity.to_string()});
  }
  return out;
}

// Empty if the two lists are equal; otherwise says where they first differ. A failed
// comparison then prints one line and not thousands of levels.
std::string difference(const std::vector<Level>& actual, const std::vector<Level>& expected) {
  const std::size_t common = std::min(actual.size(), expected.size());
  for (std::size_t k = 0; k < common; ++k) {
    if (!(actual[k] == expected[k])) {
      return "level " + std::to_string(k) + " is [" + actual[k].price + ", " + actual[k].quantity +
             "], expected [" + expected[k].price + ", " + expected[k].quantity + "]";
    }
  }
  if (actual.size() != expected.size()) {
    return std::to_string(actual.size()) + " levels, expected " + std::to_string(expected.size());
  }
  return "";
}

Request make_request(http::verb method, const std::string& target) {
  Request request{method, target, /*version=*/11};
  request.set(http::field::host, "localhost");
  request.prepare_payload();
  return request;
}

Response get_depth(const Router& router, const std::string& query) {
  return router.handle(make_request(http::verb::get, "/api/v3/depth?" + query));
}

std::string header(const Response& response, http::field field) {
  const auto value = response[field];
  return std::string{value.data(), value.size()};
}

struct Snapshot {
  std::uint64_t last_update_id = 0;
  std::vector<Level> bids;
  std::vector<Level> asks;
};

std::vector<Level> levels_of(const nlohmann::ordered_json& side) {
  REQUIRE(side.is_array());
  std::vector<Level> levels;
  levels.reserve(side.size());
  std::size_t malformed = 0;
  for (const auto& entry : side) {
    // AC-4: an array of exactly two strings, the price first.
    if (!entry.is_array() || entry.size() != 2 || !entry[0].is_string() || !entry[1].is_string()) {
      ++malformed;
      continue;
    }
    levels.push_back(Level{entry[0].get<std::string>(), entry[1].get<std::string>()});
  }
  CHECK(malformed == 0);
  return levels;
}

// A 200 response as AC-1 to AC-4 describe it, taken apart.
Snapshot read_snapshot(const Response& response) {
  REQUIRE(response.result() == http::status::ok);
  CHECK(header(response, http::field::content_type) == "application/json;charset=UTF-8");
  CHECK(header(response, http::field::server) == "fauxchange");
  CHECK(header(response, http::field::content_length) == std::to_string(response.body().size()));

  const auto json = nlohmann::ordered_json::parse(response.body(), nullptr, /*exceptions=*/false);
  REQUIRE(json.is_object());
  // AC-2: exactly the three members, in this order.
  REQUIRE(json.size() == 3);
  auto member = json.begin();
  CHECK(member.key() == "lastUpdateId");
  REQUIRE(member.value().is_number_unsigned());
  Snapshot snapshot;
  snapshot.last_update_id = member.value().get<std::uint64_t>();
  ++member;
  CHECK(member.key() == "bids");
  snapshot.bids = levels_of(member.value());
  ++member;
  CHECK(member.key() == "asks");
  snapshot.asks = levels_of(member.value());
  return snapshot;
}

// AC-5: plain decimal notation with exactly eight digits after the point and no leading zero
// unless the integer part is the single digit 0. AC-6: greater than zero.
bool is_positive_decimal_string(const std::string& text) {
  const std::size_t point = text.find('.');
  if (point == std::string::npos || point == 0 || text.size() - point - 1 != 8) return false;
  if (point > 1 && text[0] == '0') return false;
  bool nonzero = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (i == point) continue;
    if (text[i] < '0' || text[i] > '9') return false;
    if (text[i] != '0') nonzero = true;
  }
  return nonzero;
}

}  // namespace

TEST_CASE("seeded depth: make_books for input A fills one book per symbol with its seed orders",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));

  CHECK(books.symbols == std::vector<std::string>{"BTCUSDT", "ETHUSDT"});
  CHECK(books.last_update_id == kLastUpdateId);
  REQUIRE(books.books.size() == 2);
  REQUIRE(books.books.count("BTCUSDT") == 1);
  REQUIRE(books.books.count("ETHUSDT") == 1);

  SECTION("BTCUSDT holds 7700 bids and 7600 asks: every level of the procedure, best first") {
    const SeededBook expected = seeded_book(kSeedA, 0);
    const engine::DepthSnapshot whole = books.books.at("BTCUSDT").depth(10'000);
    CHECK(whole.bids.size() == 7700);
    CHECK(whole.asks.size() == 7600);
    CHECK(difference(strings(whole.bids), expected.bids) == "");
    CHECK(difference(strings(whole.asks), expected.asks) == "");

    // One level is one order, so the quantity at a price is that order's quantity. The best
    // and the last level of each side, as design 6.5.2 writes them out.
    REQUIRE(whole.bids.size() == 7700);
    REQUIRE(whole.asks.size() == 7600);
    CHECK(strings(whole.bids).front() == Level{"10000.42000000", "0.00295000"});
    CHECK(strings(whole.bids).back() == Level{"9769.43000000", "0.08676000"});
    CHECK(strings(whole.asks).front() == Level{"10000.59000000", "0.05295000"});
    CHECK(strings(whole.asks).back() == Level{"10228.54000000", "0.01324000"});
  }

  SECTION("ETHUSDT holds 40 bids and 25 asks") {
    const SeededBook expected = seeded_book(kSeedA, 1);
    const engine::DepthSnapshot whole = books.books.at("ETHUSDT").depth(10'000);
    CHECK(difference(strings(whole.bids), expected.bids) == "");
    CHECK(difference(strings(whole.asks), expected.asks) == "");

    REQUIRE(whole.bids.size() == 40);
    REQUIRE(whole.asks.size() == 25);
    CHECK(strings(whole.bids).front() == Level{"10000.41000000", "0.13040000"});
    CHECK(strings(whole.bids).back() == Level{"9999.25000000", "0.01450000"});
    CHECK(strings(whole.asks).front() == Level{"10000.46000000", "0.63040000"});
    CHECK(strings(whole.asks).back() == Level{"10001.18000000", "0.20080000"});
  }
}

TEST_CASE("seeded depth: make_books for input B gives the books of the other seed (AC-41)",
          "[rest][depth][engine]") {
  const Books b = make_books(input(kSeedB, kLastUpdateId));
  const Books a = make_books(input(kSeedA, kLastUpdateId));

  CHECK(b.symbols == std::vector<std::string>{"BTCUSDT", "ETHUSDT"});
  CHECK(b.last_update_id == kLastUpdateId);
  REQUIRE(b.books.size() == 2);

  const engine::DepthSnapshot b_btc = b.books.at("BTCUSDT").depth(10'000);
  const engine::DepthSnapshot b_eth = b.books.at("ETHUSDT").depth(10'000);
  CHECK(difference(strings(b_btc.bids), seeded_book(kSeedB, 0).bids) == "");
  CHECK(difference(strings(b_btc.asks), seeded_book(kSeedB, 0).asks) == "");
  CHECK(difference(strings(b_eth.bids), seeded_book(kSeedB, 1).bids) == "");
  CHECK(difference(strings(b_eth.asks), seeded_book(kSeedB, 1).asks) == "");

  // The best and the last level of each side, as design 6.5.4 and 6.5.5 write them out.
  REQUIRE(b_btc.bids.size() == 7700);
  REQUIRE(b_btc.asks.size() == 7600);
  CHECK(strings(b_btc.bids).front() == Level{"12718.28000000", "0.02797000"});
  CHECK(strings(b_btc.bids).back() == Level{"12487.30000000", "0.01178000"});
  CHECK(strings(b_btc.asks).front() == Level{"12718.47000000", "0.07797000"});
  CHECK(strings(b_btc.asks).back() == Level{"12946.42000000", "0.03826000"});
  REQUIRE(b_eth.bids.size() == 40);
  REQUIRE(b_eth.asks.size() == 25);
  CHECK(strings(b_eth.bids).front() == Level{"12718.27000000", "0.38060000"});
  CHECK(strings(b_eth.bids).back() == Level{"12717.11000000", "0.26470000"});
  CHECK(strings(b_eth.asks).front() == Level{"12718.34000000", "0.88060000"});
  CHECK(strings(b_eth.asks).back() == Level{"12719.06000000", "0.45100000"});

  // Two inputs that differ in the seed only: the two responses differ.
  const VirtualClock clock;
  const Router router_a{clock, a};
  const Router router_b{clock, b};
  const Snapshot from_a = read_snapshot(get_depth(router_a, "symbol=BTCUSDT"));
  const Snapshot from_b = read_snapshot(get_depth(router_b, "symbol=BTCUSDT"));
  CHECK(difference(from_a.bids, first(seeded_book(kSeedA, 0).bids, 100)) == "");
  CHECK(difference(from_b.bids, first(seeded_book(kSeedB, 0).bids, 100)) == "");
  CHECK(difference(from_a.asks, first(seeded_book(kSeedA, 0).asks, 100)) == "");
  CHECK(difference(from_b.asks, first(seeded_book(kSeedB, 0).asks, 100)) == "");
  CHECK(difference(from_a.bids, from_b.bids) != "");
  CHECK(difference(from_a.asks, from_b.asks) != "");
  CHECK(get_depth(router_a, "symbol=BTCUSDT").body() !=
        get_depth(router_b, "symbol=BTCUSDT").body());
}

TEST_CASE("seeded depth: a second make_books from the same config gives the same depth()",
          "[rest][depth][engine]") {
  const Config config = input(kSeedA, kLastUpdateId);
  const Books one = make_books(config);
  const Books two = make_books(config);

  for (const char* symbol : {"BTCUSDT", "ETHUSDT"}) {
    CAPTURE(symbol);
    for (const std::size_t levels :
         {std::size_t{1}, std::size_t{100}, std::size_t{7500}, std::size_t{10'000}}) {
      CAPTURE(levels);
      const engine::DepthSnapshot first_snapshot = one.books.at(symbol).depth(levels);
      const engine::DepthSnapshot second_snapshot = two.books.at(symbol).depth(levels);
      CHECK(difference(strings(first_snapshot.bids), strings(second_snapshot.bids)) == "");
      CHECK(difference(strings(first_snapshot.asks), strings(second_snapshot.asks)) == "");
    }
  }

  // And so the same request gets the same bytes from both (what AC-28 asks of a restart).
  const VirtualClock clock;
  const Router router_one{clock, one};
  const Router router_two{clock, two};
  for (const char* query : {"symbol=BTCUSDT", "symbol=BTCUSDT&limit=7500", "symbol=ETHUSDT"}) {
    CAPTURE(query);
    CHECK(get_depth(router_one, query).body() == get_depth(router_two, query).body());
  }
}

TEST_CASE("seeded depth: the 200 response has the documented shape (AC-1 to AC-6)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  const Response response = get_depth(router, "symbol=BTCUSDT&limit=1");
  // The body of design section 3, byte for byte: compact, lastUpdateId first.
  CHECK(response.body() == R"({"lastUpdateId":730214,"bids":[["10000.42000000","0.00295000"]],)"
                           R"("asks":[["10000.59000000","0.05295000"]]})");

  const Snapshot snapshot = read_snapshot(response);
  CHECK(snapshot.last_update_id == 730214);

  SECTION("AC-3: lastUpdateId is the config's constant, written in digits") {
    const Response by_default = get_depth(router, "symbol=BTCUSDT");
    CHECK(by_default.body().rfind(R"({"lastUpdateId":730214,"bids":[)", 0) == 0);
    CHECK(read_snapshot(get_depth(router, "symbol=ETHUSDT")).last_update_id == 730214);

    // Input C differs from A in that value only.
    const Books books_c = make_books(input(kSeedA, kLargestLastUpdateId));
    const Router router_c{clock, books_c};
    const Response from_c = get_depth(router_c, "symbol=BTCUSDT");
    CHECK(from_c.body().rfind(R"({"lastUpdateId":9007199254740991,"bids":[)", 0) == 0);
    const Snapshot snapshot_c = read_snapshot(from_c);
    CHECK(snapshot_c.last_update_id == kLargestLastUpdateId);
    CHECK(difference(snapshot_c.bids, first(seeded_book(kSeedA, 0).bids, 100)) == "");
    CHECK(difference(snapshot_c.asks, first(seeded_book(kSeedA, 0).asks, 100)) == "");
  }

  SECTION("AC-5 to AC-9 over the largest response: form, sign and order of every level") {
    const Snapshot largest = read_snapshot(get_depth(router, "symbol=BTCUSDT&limit=7500"));
    std::size_t malformed = 0;
    for (const std::vector<Level>* side : {&largest.bids, &largest.asks}) {
      for (const Level& level : *side) {
        if (!is_positive_decimal_string(level.price)) ++malformed;
        if (!is_positive_decimal_string(level.quantity)) ++malformed;
      }
    }
    CHECK(malformed == 0);

    // Bids strictly descending, asks strictly ascending, and the best bid below the best ask.
    std::size_t out_of_order = 0;
    for (std::size_t k = 1; k < largest.bids.size(); ++k) {
      if (!(*Price::parse(largest.bids[k].price) < *Price::parse(largest.bids[k - 1].price))) {
        ++out_of_order;
      }
    }
    for (std::size_t k = 1; k < largest.asks.size(); ++k) {
      if (!(*Price::parse(largest.asks[k].price) > *Price::parse(largest.asks[k - 1].price))) {
        ++out_of_order;
      }
    }
    CHECK(out_of_order == 0);
    REQUIRE_FALSE(largest.bids.empty());
    REQUIRE_FALSE(largest.asks.empty());
    CHECK(*Price::parse(largest.bids.front().price) < *Price::parse(largest.asks.front().price));
  }
}

TEST_CASE("seeded depth: without limit, the first 100 levels of each side (AC-10)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};
  const SeededBook expected = seeded_book(kSeedA, 0);

  const Response response =
      router.handle(make_request(http::verb::get, "/api/v3/depth?symbol=BTCUSDT"));
  const Snapshot snapshot = read_snapshot(response);
  CHECK(snapshot.bids.size() == 100);
  CHECK(snapshot.asks.size() == 100);
  CHECK(difference(snapshot.bids, first(expected.bids, 100)) == "");
  CHECK(difference(snapshot.asks, first(expected.asks, 100)) == "");

  // Levels 0 and 99 of each side, as design 6.5.2 writes them out.
  REQUIRE(snapshot.bids.size() == 100);
  REQUIRE(snapshot.asks.size() == 100);
  CHECK(snapshot.bids[0] == Level{"10000.42000000", "0.00295000"});
  CHECK(snapshot.bids[9] == Level{"10000.13000000", "0.01566000"});
  CHECK(snapshot.bids[99] == Level{"9997.45000000", "0.04276000"});
  CHECK(snapshot.asks[0] == Level{"10000.59000000", "0.05295000"});
  CHECK(snapshot.asks[9] == Level{"10000.86000000", "0.07434000"});
  CHECK(snapshot.asks[99] == Level{"10003.54000000", "0.08824000"});

  // limit=100 is the default written out: the same body.
  CHECK(get_depth(router, "symbol=BTCUSDT&limit=100").body() == response.body());
}

TEST_CASE("seeded depth: an accepted limit N returns the first N levels of each side (AC-11)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};
  const SeededBook expected = seeded_book(kSeedA, 0);

  // The smallest accepted limit, values below and above the default, the default, the maximum.
  for (const std::size_t limit : {std::size_t{1}, std::size_t{2}, std::size_t{5}, std::size_t{99},
                                  std::size_t{100}, std::size_t{101}, std::size_t{1000},
                                  std::size_t{5000}, std::size_t{7499}, std::size_t{7500}}) {
    CAPTURE(limit);
    const Snapshot snapshot =
        read_snapshot(get_depth(router, "symbol=BTCUSDT&limit=" + std::to_string(limit)));
    CHECK(snapshot.last_update_id == kLastUpdateId);
    CHECK(snapshot.bids.size() == limit);
    CHECK(snapshot.asks.size() == limit);
    CHECK(difference(snapshot.bids, first(expected.bids, limit)) == "");
    CHECK(difference(snapshot.asks, first(expected.asks, limit)) == "");
  }

  SECTION("limit=5, byte for byte: the example of openapi.yaml") {
    CHECK(get_depth(router, "symbol=BTCUSDT&limit=5").body() ==
          R"({"lastUpdateId":730214,"bids":[["10000.42000000","0.00295000"],)"
          R"(["10000.37000000","0.08214000"],["10000.36000000","0.06133000"],)"
          R"(["10000.32000000","0.04052000"],["10000.28000000","0.01971000"]],)"
          R"("asks":[["10000.59000000","0.05295000"],["10000.60000000","0.08866000"],)"
          R"(["10000.63000000","0.02437000"],["10000.67000000","0.06008000"],)"
          R"(["10000.71000000","0.09579000"]]})");
  }

  SECTION("levels 4999 of a limit=5000 response, as design 6.5.2 writes them out") {
    const Snapshot snapshot = read_snapshot(get_depth(router, "symbol=BTCUSDT&limit=5000"));
    REQUIRE(snapshot.bids.size() == 5000);
    REQUIRE(snapshot.asks.size() == 5000);
    CHECK(snapshot.bids[4999] == Level{"9850.44000000", "0.07376000"});
    CHECK(snapshot.asks[4999] == Level{"10150.54000000", "0.06724000"});
  }

  SECTION("leading zeros and an encoded digit do not change the value") {
    CHECK(get_depth(router, "symbol=BTCUSDT&limit=007").body() ==
          get_depth(router, "symbol=BTCUSDT&limit=7").body());
    CHECK(get_depth(router, "symbol=BTCUSDT&limit=0100").body() ==
          get_depth(router, "symbol=BTCUSDT&limit=100").body());
    CHECK(get_depth(router, "symbol=BTCUSDT&limit=%35").body() ==
          get_depth(router, "symbol=BTCUSDT&limit=5").body());
  }
}

TEST_CASE("seeded depth: a limit larger than the book returns every level once (AC-12)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};
  const SeededBook expected = seeded_book(kSeedA, 1);  // ETHUSDT: 40 bids, 25 asks

  for (const char* query :
       {"symbol=ETHUSDT", "symbol=ETHUSDT&limit=100", "symbol=ETHUSDT&limit=5000",
        "symbol=ETHUSDT&limit=7500", "symbol=ETHUSDT&limit=40", "symbol=ETHUSDT&limit=41"}) {
    CAPTURE(query);
    const Snapshot snapshot = read_snapshot(get_depth(router, query));
    CHECK(snapshot.bids.size() == 40);
    CHECK(snapshot.asks.size() == 25);
    CHECK(difference(snapshot.bids, expected.bids) == "");
    CHECK(difference(snapshot.asks, expected.asks) == "");
  }

  SECTION("the whole book of design 6.5.3: its first and last level on each side") {
    const Snapshot snapshot = read_snapshot(get_depth(router, "symbol=ETHUSDT"));
    REQUIRE(snapshot.bids.size() == 40);
    REQUIRE(snapshot.asks.size() == 25);
    CHECK(snapshot.bids.front() == Level{"10000.41000000", "0.13040000"});
    CHECK(snapshot.bids.back() == Level{"9999.25000000", "0.01450000"});
    CHECK(snapshot.asks.front() == Level{"10000.46000000", "0.63040000"});
    CHECK(snapshot.asks.back() == Level{"10001.18000000", "0.20080000"});
  }

  SECTION("limit=30: the first 30 bids and all 25 asks") {
    const Snapshot snapshot = read_snapshot(get_depth(router, "symbol=ETHUSDT&limit=30"));
    CHECK(difference(snapshot.bids, first(expected.bids, 30)) == "");
    CHECK(difference(snapshot.asks, expected.asks) == "");
  }

  SECTION("limit=25: 25 and 25") {
    const Snapshot snapshot = read_snapshot(get_depth(router, "symbol=ETHUSDT&limit=25"));
    CHECK(difference(snapshot.bids, first(expected.bids, 25)) == "");
    CHECK(difference(snapshot.asks, expected.asks) == "");
  }
}

TEST_CASE("seeded depth: limit=7500 returns exactly 7500 levels a side of a deeper book (AC-43)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};
  const SeededBook expected = seeded_book(kSeedA, 0);  // BTCUSDT: 7700 bids, 7600 asks

  const Snapshot snapshot = read_snapshot(get_depth(router, "symbol=BTCUSDT&limit=7500"));
  CHECK(snapshot.bids.size() == 7500);
  CHECK(snapshot.asks.size() == 7500);
  CHECK(difference(snapshot.bids, first(expected.bids, 7500)) == "");
  CHECK(difference(snapshot.asks, first(expected.asks, 7500)) == "");

  // Level 7499 of each side, as design 6.5.2 writes it out. Level 7500 is in the book and in
  // no response.
  REQUIRE(snapshot.bids.size() == 7500);
  REQUIRE(snapshot.asks.size() == 7500);
  CHECK(snapshot.bids.back() == Level{"9775.45000000", "0.04876000"});
  CHECK(snapshot.asks.back() == Level{"10225.56000000", "0.04224000"});
}

TEST_CASE("seeded depth: a limit above 7500 is answered as limit=7500 (AC-13, AC-44)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  const Response at_maximum = get_depth(router, "symbol=BTCUSDT&limit=7500");
  REQUIRE(at_maximum.result() == http::status::ok);

  const std::vector<std::string> above{"7501", "10000", "18446744073709551616",
                                       "100000000000000000000000000000",  // 30 digits
                                       std::string(1000, '9')};
  for (const std::string& limit : above) {
    CAPTURE(limit);
    const Response response = get_depth(router, "symbol=BTCUSDT&limit=" + limit);
    // Status 200, not an error, and the same body byte for byte.
    CHECK(response.result() == http::status::ok);
    CHECK(response.body() == at_maximum.body());
  }

  // Each side then holds exactly 7500 levels.
  const Snapshot snapshot = read_snapshot(get_depth(router, "symbol=BTCUSDT&limit=7501"));
  CHECK(snapshot.bids.size() == 7500);
  CHECK(snapshot.asks.size() == 7500);

  // On the small book a limit above the maximum returns the whole book.
  const Snapshot small = read_snapshot(get_depth(router, "symbol=ETHUSDT&limit=7501"));
  CHECK(small.bids.size() == 40);
  CHECK(small.asks.size() == 25);
}

TEST_CASE("seeded depth: each symbol gets its own book (AC-23)", "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  const Snapshot btc = read_snapshot(get_depth(router, "symbol=BTCUSDT"));
  const Snapshot eth = read_snapshot(get_depth(router, "symbol=ETHUSDT"));

  CHECK(difference(btc.bids, first(seeded_book(kSeedA, 0).bids, 100)) == "");
  CHECK(difference(btc.asks, first(seeded_book(kSeedA, 0).asks, 100)) == "");
  CHECK(difference(eth.bids, seeded_book(kSeedA, 1).bids) == "");
  CHECK(difference(eth.asks, seeded_book(kSeedA, 1).asks) == "");

  // The two differ in every way that can be seen: number of levels, best prices, quantities.
  CHECK(btc.bids.size() != eth.bids.size());
  CHECK(btc.asks.size() != eth.asks.size());
  REQUIRE_FALSE(btc.bids.empty());
  REQUIRE_FALSE(eth.bids.empty());
  REQUIRE_FALSE(btc.asks.empty());
  REQUIRE_FALSE(eth.asks.empty());
  CHECK(btc.bids.front() == Level{"10000.42000000", "0.00295000"});
  CHECK(eth.bids.front() == Level{"10000.41000000", "0.13040000"});
  CHECK(btc.asks.front() == Level{"10000.59000000", "0.05295000"});
  CHECK(eth.asks.front() == Level{"10000.46000000", "0.63040000"});
}

TEST_CASE("seeded depth: no request changes a book (AC-26)", "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  const std::string before = get_depth(router, "symbol=BTCUSDT").body();
  REQUIRE(get_depth(router, "symbol=BTCUSDT").result() == http::status::ok);

  // The requests of AC-13 to AC-22 and AC-25, and after each of them the request of AC-10.
  for (const char* target :
       {"/api/v3/depth?symbol=BTCUSDT&limit=7501",
        "/api/v3/depth?symbol=BTCUSDT&limit=100000000000000000000000000000",
        "/api/v3/depth?symbol=BTCUSDT&limit=0", "/api/v3/depth?symbol=BTCUSDT&limit=-1",
        "/api/v3/depth?symbol=BTCUSDT&limit=abc", "/api/v3/depth?symbol=BTCUSDT&limit=1.5",
        "/api/v3/depth?symbol=BTCUSDT&limit=", "/api/v3/depth", "/api/v3/depth?limit=5",
        "/api/v3/depth?symbol=", "/api/v3/depth?symbol=NOSUCHPAIR", "/api/v3/depth?symbol=btcusdt",
        "/api/v3/depth?symbol=BTC-USDT", "/api/v3/depth?symbol=BTC%2FUSDT",
        "/api/v3/depth?limit=0"}) {
    CAPTURE(target);
    static_cast<void>(router.handle(make_request(http::verb::get, target)));
    CHECK(get_depth(router, "symbol=BTCUSDT").body() == before);
  }

  // Nor does another method.
  for (const http::verb method : {http::verb::post, http::verb::put, http::verb::delete_}) {
    CHECK(router.handle(make_request(method, "/api/v3/depth?symbol=BTCUSDT")).result() ==
          http::status::method_not_allowed);
    CHECK(get_depth(router, "symbol=BTCUSDT").body() == before);
  }
}

TEST_CASE("seeded depth: the same request twice gets the same bytes (AC-27)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  for (const char* query : {"symbol=BTCUSDT", "symbol=BTCUSDT&limit=1", "symbol=BTCUSDT&limit=5000",
                            "symbol=BTCUSDT&limit=7500", "symbol=BTCUSDT&limit=7501",
                            "symbol=ETHUSDT", "symbol=ETHUSDT&limit=30"}) {
    CAPTURE(query);
    const Response first_response = get_depth(router, query);
    const Response second_response = get_depth(router, query);
    CHECK(first_response.result() == http::status::ok);
    CHECK(second_response.result() == http::status::ok);
    CHECK(first_response.body() == second_response.body());
  }
}

TEST_CASE("seeded depth: the query-string rules of design 5.1 on a symbol that has a book",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  const std::string plain = get_depth(router, "symbol=BTCUSDT").body();
  const std::string five = get_depth(router, "symbol=BTCUSDT&limit=5").body();
  REQUIRE(get_depth(router, "symbol=BTCUSDT").result() == http::status::ok);
  REQUIRE(get_depth(router, "symbol=BTCUSDT&limit=5").result() == http::status::ok);

  // Each is answered as symbol=BTCUSDT.
  for (const char* query :
       {"&&symbol=BTCUSDT&", "symbol=%42TCUSDT", "%73ymbol=BTCUSDT", "symbol=BTCUSDT&LIMIT=0",
        "symbol=BTCUSDT&foo=bar", "symbol=BTCUSDT&foo=1&foo=2",
        "symbol=BTCUSDT&symbolStatus=TRADING", "symbol=BTCUSDT&symbolStatus=HALT",
        "symbol=BTCUSDT&symbolStatus=nonsense", "symbol=BTCUSDT&timestamp=1&signature=x"}) {
    CAPTURE(query);
    const Response response = get_depth(router, query);
    CHECK(response.result() == http::status::ok);
    CHECK(response.body() == plain);
  }

  // Each is answered as symbol=BTCUSDT&limit=5.
  for (const char* query : {"limit=5&symbol=BTCUSDT", "symbol=BTCUSDT&limit=%35",
                            "symbol=BTCUSDT&limit=5&foo=bar", "symbol=BTCUSDT&limit=005"}) {
    CAPTURE(query);
    const Response response = get_depth(router, query);
    CHECK(response.result() == http::status::ok);
    CHECK(response.body() == five);
  }
}

TEST_CASE("seeded depth: the errors that are sent with a seeded symbol (AC-14 to AC-17, AC-21)",
          "[rest][depth][engine]") {
  const Books books = make_books(input(kSeedA, kLastUpdateId));
  const VirtualClock clock;
  const Router router{clock, books};

  const auto check_error = [&](const std::string& query, std::string_view expected) {
    CAPTURE(query);
    const Response response = get_depth(router, query);
    CHECK(response.result() == http::status::bad_request);
    CHECK(header(response, http::field::content_type) == "application/json;charset=UTF-8");
    CHECK(response.body() == expected);
  };
  const std::string_view limit_invalid =
      R"({"code":-1130,"msg":"Data sent for parameter 'limit' is not valid."})";
  const std::string_view limit_empty = R"({"code":-1105,"msg":"Parameter 'limit' was empty."})";
  const std::string_view symbol_unknown = R"({"code":-1121,"msg":"Invalid symbol."})";
  const std::string_view duplicate =
      R"({"code":-1101,"msg":"Duplicate values for a parameter detected."})";

  check_error("symbol=BTCUSDT&limit=0", limit_invalid);    // AC-14
  check_error("symbol=BTCUSDT&limit=-1", limit_invalid);   // AC-15
  check_error("symbol=BTCUSDT&limit=abc", limit_invalid);  // AC-16
  check_error("symbol=BTCUSDT&limit=1.5", limit_invalid);  // AC-16
  check_error("symbol=BTCUSDT&limit=", limit_empty);       // AC-17

  // AC-21: a seeded symbol in lower case is an error, not the response of the upper-case
  // spelling.
  check_error("symbol=btcusdt", symbol_unknown);
  check_error("symbol=Btcusdt", symbol_unknown);
  check_error("symbol=ethusdt&limit=5", symbol_unknown);

  // A parameter sent twice, even with equal values.
  check_error("symbol=BTCUSDT&symbol=BTCUSDT", duplicate);
  check_error("symbol=BTCUSDT&limit=5&limit=5", duplicate);
}
