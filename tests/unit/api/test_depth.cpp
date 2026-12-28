// GET /api/v3/depth, everything that needs no order book: the query-string rules, the rule
// for `limit`, both response bodies byte for byte, and, through the Router, every error
// response, the order of the checks, and the other methods.
//
// Expected values are those of tickets/0001-depth/design.md: sections 3 (the bodies), 4 (the
// errors and their order) and 5 (the edge cases). Most of them rest on choices the official
// docs do not settle; section 10 of the design lists them as U-1 to U-17.
//
// No test case here calls a method of OrderBook. The routers below are given books that hold
// none: built from a config without `seeded_books`, or from one without symbols. The 200
// response of a server that holds a book is in test_depth_seeded.cpp.

#include "api/books.hpp"
#include "api/rest/depth.hpp"
#include "api/rest/router.hpp"
#include "common/clock.hpp"
#include "common/config.hpp"
#include "common/fixed_point.hpp"
#include "engine/types.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using fauxchange::parse_config;
using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::VirtualClock;
using fauxchange::api::Books;
using fauxchange::api::make_books;
using fauxchange::api::rest::depth_body;
using fauxchange::api::rest::error_body;
using fauxchange::api::rest::LimitParse;
using fauxchange::api::rest::LimitStatus;
using fauxchange::api::rest::parse_limit;
using fauxchange::api::rest::parse_query;
using fauxchange::api::rest::percent_decode;
using fauxchange::api::rest::QueryParameter;
using fauxchange::api::rest::Request;
using fauxchange::api::rest::Response;
using fauxchange::api::rest::Router;
namespace engine = fauxchange::engine;
namespace http = boost::beast::http;

namespace {

// The six error bodies of design 4.1, byte for byte.
constexpr std::string_view kE1 =
    R"({"code":-1101,"msg":"Duplicate values for a parameter detected."})";
constexpr std::string_view kE2 =
    R"({"code":-1102,"msg":"Mandatory parameter 'symbol' was not sent, was empty/null, or malformed."})";
constexpr std::string_view kE3 = R"({"code":-1105,"msg":"Parameter 'limit' was empty."})";
constexpr std::string_view kE4 =
    R"({"code":-1130,"msg":"Data sent for parameter 'limit' is not valid."})";
constexpr std::string_view kE5 = R"({"code":-1121,"msg":"Invalid symbol."})";
constexpr std::string_view kE6 = R"({"code":-1112,"msg":"No orders on book for symbol."})";

// Start-up input N1 of design 6.2: the two symbols, no `seeded_books`. Such a server names
// symbols and holds no book.
constexpr std::string_view kInputN1 = R"({
  "symbols": [
    {"symbol": "BTCUSDT", "base_asset": "BTC", "quote_asset": "USDT",
     "tick_size": "0.01", "step_size": "0.00001"},
    {"symbol": "ETHUSDT", "base_asset": "ETH", "quote_asset": "USDT",
     "tick_size": "0.01", "step_size": "0.0001"}
  ]
})";

Request make_request(http::verb method, const std::string& target, const std::string& body = "") {
  Request request{method, target, /*version=*/11};
  request.set(http::field::host, "localhost");
  request.body() = body;
  request.prepare_payload();
  return request;
}

std::string header(const Response& response, http::field field) {
  const auto value = response[field];
  return std::string{value.data(), value.size()};
}

// GET /api/v3/depth with the given query string. An empty one sends no `?` at all.
Response get_depth(const Router& router, const std::string& query) {
  const std::string target = query.empty() ? "/api/v3/depth" : "/api/v3/depth?" + query;
  return router.handle(make_request(http::verb::get, target));
}

// An error response as design 4.1 and AC-24 describe it: status 400, the JSON content type,
// and a compact body with exactly `code` and `msg`, equal to `expected` byte for byte.
void check_error(const Response& response, std::string_view expected) {
  CHECK(response.result() == http::status::bad_request);
  CHECK(header(response, http::field::content_type) == "application/json;charset=UTF-8");
  CHECK(header(response, http::field::server) == "fauxchange");
  CHECK(response.body() == expected);
  CHECK(header(response, http::field::content_length) == std::to_string(expected.size()));

  const auto json = nlohmann::ordered_json::parse(response.body(), nullptr, /*exceptions=*/false);
  REQUIRE(json.is_object());
  REQUIRE(json.size() == 2);
  auto member = json.begin();
  CHECK(member.key() == "code");
  CHECK(member.value().is_number_integer());
  CHECK(member.value().get<int>() < 0);
  ++member;
  CHECK(member.key() == "msg");
  CHECK(member.value().is_string());
}

// Sends each query string and expects the same error for all of them.
void check_each(const Router& router, const std::vector<std::string>& queries,
                std::string_view expected) {
  for (const std::string& query : queries) {
    CAPTURE(query);
    check_error(get_depth(router, query), expected);
  }
}

std::vector<QueryParameter> params(std::vector<QueryParameter> list) {
  return list;
}

}  // namespace

// ---------------------------------------------------------------------------------------
// The pure functions
// ---------------------------------------------------------------------------------------

TEST_CASE("depth: percent-decoding turns %XX into a byte and leaves everything else",
          "[rest][depth]") {
  CHECK(percent_decode("") == "");
  CHECK(percent_decode("BTCUSDT") == "BTCUSDT");
  CHECK(percent_decode("%42TCUSDT") == "BTCUSDT");
  CHECK(percent_decode("%73ymbol") == "symbol");
  CHECK(percent_decode("%35") == "5");
  CHECK(percent_decode("BTC%2FUSDT") == "BTC/USDT");

  SECTION("hexadecimal digits in either case") {
    CHECK(percent_decode("%2f") == "/");
    CHECK(percent_decode("%2F") == "/");
    CHECK(percent_decode("%4a%4A") == "JJ");
  }

  SECTION("a % that is not followed by two hexadecimal digits stays as it is") {
    CHECK(percent_decode("BTCUSDT%") == "BTCUSDT%");
    CHECK(percent_decode("BTC%2") == "BTC%2");
    CHECK(percent_decode("%") == "%");
    CHECK(percent_decode("%%") == "%%");
    CHECK(percent_decode("%zz") == "%zz");
    CHECK(percent_decode("%4g") == "%4g");
    CHECK(percent_decode("%g4") == "%g4");
    // The % stays, and the two characters after it are read on their own.
    CHECK(percent_decode("%%41") == "%A");
  }

  SECTION("the decoded byte is not decoded again") {
    CHECK(percent_decode("%2541") == "%41");
  }

  SECTION("any byte can be written, a NUL byte and bytes that are not ASCII included") {
    CHECK(percent_decode("A%00B") == std::string("A\0B", 3));
    CHECK(percent_decode("%D9%A1") == "\xD9\xA1");
    CHECK(percent_decode("%20BTCUSDT%20") == " BTCUSDT ");
  }

  SECTION("a + stays a +") {
    CHECK(percent_decode("BTC+USDT") == "BTC+USDT");
    CHECK(percent_decode("%2B5") == "+5");
  }
}

TEST_CASE("depth: the query string is split at & and at the first =, then decoded",
          "[rest][depth]") {
  SECTION("without a ?, or with nothing after it, there are no parameters") {
    CHECK(parse_query("/api/v3/depth").empty());
    CHECK(parse_query("/api/v3/depth?").empty());
    CHECK(parse_query("").empty());
  }

  SECTION("name and value") {
    CHECK(parse_query("/api/v3/depth?symbol=BTCUSDT") == params({{"symbol", "BTCUSDT"}}));
    CHECK(parse_query("/api/v3/depth?symbol=BTCUSDT&limit=5") ==
          params({{"symbol", "BTCUSDT"}, {"limit", "5"}}));
  }

  SECTION("the pieces come in the order they were sent, repeats included") {
    CHECK(parse_query("/api/v3/depth?limit=5&symbol=BTCUSDT") ==
          params({{"limit", "5"}, {"symbol", "BTCUSDT"}}));
    CHECK(parse_query("/api/v3/depth?symbol=BTCUSDT&symbol=ETHUSDT") ==
          params({{"symbol", "BTCUSDT"}, {"symbol", "ETHUSDT"}}));
  }

  SECTION("empty pieces are dropped") {
    CHECK(parse_query("/api/v3/depth?&&symbol=BTCUSDT&") == params({{"symbol", "BTCUSDT"}}));
    CHECK(parse_query("/api/v3/depth?&").empty());
    CHECK(parse_query("/api/v3/depth?&&&").empty());
  }

  SECTION("a piece without = is a name with an empty value") {
    CHECK(parse_query("/api/v3/depth?symbol") == params({{"symbol", ""}}));
    CHECK(parse_query("/api/v3/depth?symbol=") == params({{"symbol", ""}}));
    CHECK(parse_query("/api/v3/depth?symbol=BTCUSDT&limit") ==
          params({{"symbol", "BTCUSDT"}, {"limit", ""}}));
  }

  SECTION("only the first = divides a piece") {
    CHECK(parse_query("/api/v3/depth?symbol=BTCUSDT=X") == params({{"symbol", "BTCUSDT=X"}}));
    CHECK(parse_query("/api/v3/depth?=BTCUSDT") == params({{"", "BTCUSDT"}}));
  }

  SECTION("names and values are both decoded") {
    CHECK(parse_query("/api/v3/depth?symbol=%42TCUSDT") == params({{"symbol", "BTCUSDT"}}));
    CHECK(parse_query("/api/v3/depth?%73ymbol=BTCUSDT") == params({{"symbol", "BTCUSDT"}}));
    CHECK(parse_query("/api/v3/depth?symbol=BTCUSDT&limit=%35") ==
          params({{"symbol", "BTCUSDT"}, {"limit", "5"}}));
  }

  SECTION("the split comes before the decoding") {
    // No = before decoding, so the whole piece is a name; the %3D becomes part of it.
    CHECK(parse_query("/api/v3/depth?symbol%3DBTCUSDT") == params({{"symbol=BTCUSDT", ""}}));
    // An encoded & does not divide two pieces.
    CHECK(parse_query("/api/v3/depth?symbol=BTC%26limit=5") == params({{"symbol", "BTC&limit=5"}}));
  }

  SECTION("the query string begins after the first ?") {
    CHECK(parse_query("/api/v3/depth?symbol=BTC?USDT") == params({{"symbol", "BTC?USDT"}}));
    CHECK(parse_query("/api/v3/depth??symbol=BTCUSDT") == params({{"?symbol", "BTCUSDT"}}));
  }

  SECTION("names keep their case") {
    CHECK(parse_query("/api/v3/depth?Symbol=BTCUSDT&LIMIT=0") ==
          params({{"Symbol", "BTCUSDT"}, {"LIMIT", "0"}}));
  }
}

TEST_CASE("depth: the limit rule of design 5.2", "[rest][depth]") {
  const auto ok = [](std::size_t value) { return LimitParse{LimitStatus::Ok, value}; };
  const LimitParse empty{LimitStatus::Empty, 0};
  const LimitParse invalid{LimitStatus::Invalid, 0};

  SECTION("the documented default and maximum") {
    CHECK(fauxchange::api::rest::kDepthDefaultLimit == 100);
    CHECK(fauxchange::api::rest::kDepthMaxLimit == 7500);
  }

  SECTION("1 to 7500 is used as it is") {
    CHECK(parse_limit("1") == ok(1));
    CHECK(parse_limit("5") == ok(5));
    CHECK(parse_limit("99") == ok(99));
    CHECK(parse_limit("100") == ok(100));
    CHECK(parse_limit("101") == ok(101));
    CHECK(parse_limit("1000") == ok(1000));
    CHECK(parse_limit("5000") == ok(5000));
    CHECK(parse_limit("7499") == ok(7499));
    CHECK(parse_limit("7500") == ok(7500));
  }

  SECTION("a larger value, however long, is answered as 7500") {
    CHECK(parse_limit("7501") == ok(7500));
    CHECK(parse_limit("9999") == ok(7500));
    CHECK(parse_limit("10000") == ok(7500));
    CHECK(parse_limit("18446744073709551615") == ok(7500));            // 2^64 - 1
    CHECK(parse_limit("18446744073709551616") == ok(7500));            // 2^64
    CHECK(parse_limit("100000000000000000000000000000") == ok(7500));  // 1 and 29 zeros
    CHECK(parse_limit(std::string(1000, '9')) == ok(7500));
    CHECK(parse_limit("1" + std::string(999, '0')) == ok(7500));
  }

  SECTION("leading zeros do not change the value") {
    CHECK(parse_limit("007") == ok(7));
    CHECK(parse_limit("0100") == ok(100));
    CHECK(parse_limit("00007500") == ok(7500));
    CHECK(parse_limit("00007501") == ok(7500));
    CHECK(parse_limit(std::string(1000, '0') + "1") == ok(1));
  }

  SECTION("zero is not valid, however it is written") {
    CHECK(parse_limit("0") == invalid);
    CHECK(parse_limit("00") == invalid);
    CHECK(parse_limit("000") == invalid);
    CHECK(parse_limit(std::string(1000, '0')) == invalid);
  }

  SECTION("a sign is not a digit") {
    CHECK(parse_limit("-1") == invalid);
    CHECK(parse_limit("-0") == invalid);
    CHECK(parse_limit("+5") == invalid);
    CHECK(parse_limit("-") == invalid);
  }

  SECTION("anything that is not all ASCII digits is not valid") {
    CHECK(parse_limit("abc") == invalid);
    CHECK(parse_limit("1.5") == invalid);
    CHECK(parse_limit("1e3") == invalid);
    CHECK(parse_limit("0x10") == invalid);
    CHECK(parse_limit("5a") == invalid);
    CHECK(parse_limit("a5") == invalid);
    CHECK(parse_limit("1,000") == invalid);
    CHECK(parse_limit(" 5") == invalid);
    CHECK(parse_limit("5 ") == invalid);
    CHECK(parse_limit(" ") == invalid);
    CHECK(parse_limit("\xD9\xA1\xD9\xA2") == invalid);          // Arabic-Indic digits one, two
    CHECK(parse_limit(std::string_view("5\0", 2)) == invalid);  // a NUL byte after the digit
  }

  SECTION("an empty value is its own case") {
    CHECK(parse_limit("") == empty);
  }
}

TEST_CASE("depth: the 200 body is compact JSON, lastUpdateId first, levels as given",
          "[rest][depth]") {
  const auto level = [](const char* price, const char* quantity) {
    return engine::PriceLevel{*Price::parse(price), *Quantity::parse(quantity)};
  };

  SECTION("the example of design section 3, byte for byte") {
    const engine::DepthSnapshot snapshot{.bids = {level("10000.42", "0.00295")},
                                         .asks = {level("10000.59", "0.05295")}};
    CHECK(depth_body(snapshot, 730214) ==
          R"({"lastUpdateId":730214,"bids":[["10000.42000000","0.00295000"]],)"
          R"("asks":[["10000.59000000","0.05295000"]]})");
  }

  SECTION("several levels, written in the order the snapshot holds them") {
    // The levels are deliberately not in price order: the function writes what it is given
    // and sorts nothing.
    const engine::DepthSnapshot snapshot{
        .bids = {level("9999.96", "0.0089"), level("10000.41", "0.1304"), level("10000", "1")},
        .asks = {level("10001.02", "0.0582"), level("10000.46", "0.6304")}};
    CHECK(depth_body(snapshot, 730214) ==
          R"({"lastUpdateId":730214,)"
          R"("bids":[["9999.96000000","0.00890000"],["10000.41000000","0.13040000"],)"
          R"(["10000.00000000","1.00000000"]],)"
          R"("asks":[["10001.02000000","0.05820000"],["10000.46000000","0.63040000"]]})");
  }

  SECTION("sides of different lengths, and empty sides") {
    const engine::DepthSnapshot no_asks{.bids = {level("1", "2")}, .asks = {}};
    CHECK(depth_body(no_asks, 1) ==
          R"({"lastUpdateId":1,"bids":[["1.00000000","2.00000000"]],"asks":[]})");

    const engine::DepthSnapshot no_bids{.bids = {}, .asks = {level("1", "2")}};
    CHECK(depth_body(no_bids, 1) ==
          R"({"lastUpdateId":1,"bids":[],"asks":[["1.00000000","2.00000000"]]})");

    CHECK(depth_body(engine::DepthSnapshot{}, 1) == R"({"lastUpdateId":1,"bids":[],"asks":[]})");
  }

  SECTION("always eight digits after the point, and a single 0 before it when there is none") {
    const engine::DepthSnapshot snapshot{.bids = {level("0.00000001", "0.5")},
                                         .asks = {level("92233720368.54775807", "10000")}};
    CHECK(depth_body(snapshot, 1) == R"({"lastUpdateId":1,"bids":[["0.00000001","0.50000000"]],)"
                                     R"("asks":[["92233720368.54775807","10000.00000000"]]})");
  }

  SECTION("lastUpdateId is written in digits, up to the largest value the config admits") {
    CHECK(depth_body(engine::DepthSnapshot{}, 9007199254740991) ==
          R"({"lastUpdateId":9007199254740991,"bids":[],"asks":[]})");
  }

  SECTION("it parses as one object with exactly the three members, of the documented types") {
    const engine::DepthSnapshot snapshot{
        .bids = {level("10000.42", "0.00295"), level("10000.37", "0.08214")},
        .asks = {level("10000.59", "0.05295")}};
    const std::string body = depth_body(snapshot, 730214);

    const auto json = nlohmann::ordered_json::parse(body);
    REQUIRE(json.is_object());
    REQUIRE(json.size() == 3);
    auto member = json.begin();
    CHECK(member.key() == "lastUpdateId");
    CHECK(member.value().is_number_integer());
    CHECK(member.value().get<std::uint64_t>() == 730214);
    ++member;
    CHECK(member.key() == "bids");
    REQUIRE(member.value().is_array());
    CHECK(member.value().size() == 2);
    ++member;
    CHECK(member.key() == "asks");
    REQUIRE(member.value().is_array());
    CHECK(member.value().size() == 1);

    // Every level is an array of exactly two strings: the price, then the quantity.
    for (const char* side : {"bids", "asks"}) {
      for (const auto& entry : json[side]) {
        REQUIRE(entry.is_array());
        REQUIRE(entry.size() == 2);
        CHECK(entry[0].is_string());
        CHECK(entry[1].is_string());
      }
    }
    CHECK(json["bids"][1][0].get<std::string>() == "10000.37000000");
    CHECK(json["bids"][1][1].get<std::string>() == "0.08214000");

    // Compact: no space, tab or line break anywhere.
    CHECK(body.find_first_of(" \t\r\n") == std::string::npos);
  }
}

TEST_CASE("depth: the error body is compact JSON with code and msg, in that order",
          "[rest][depth]") {
  // The six rows of design 4.1, character for character. The apostrophes are U+0027 and the
  // slash in "empty/null" is written as it is.
  CHECK(error_body(-1101, "Duplicate values for a parameter detected.") == kE1);
  CHECK(error_body(-1102,
                   "Mandatory parameter 'symbol' was not sent, was empty/null, or malformed.") ==
        kE2);
  CHECK(error_body(-1105, "Parameter 'limit' was empty.") == kE3);
  CHECK(error_body(-1130, "Data sent for parameter 'limit' is not valid.") == kE4);
  CHECK(error_body(-1121, "Invalid symbol.") == kE5);
  CHECK(error_body(-1112, "No orders on book for symbol.") == kE6);

  CHECK(error_body(-1121, "Invalid symbol.") == R"({"code":-1121,"msg":"Invalid symbol."})");
}

// ---------------------------------------------------------------------------------------
// Through the Router, with books that hold none
// ---------------------------------------------------------------------------------------

TEST_CASE("depth: books built from a config without seeded_books name symbols and hold no book",
          "[rest][depth]") {
  SECTION("input N1: the two symbols, in the order of the config") {
    const Books books = make_books(parse_config(kInputN1));
    CHECK(books.symbols == std::vector<std::string>{"BTCUSDT", "ETHUSDT"});
    CHECK(books.books.empty());
    CHECK_FALSE(books.last_update_id.has_value());
  }

  SECTION("input N0: no symbol, no book") {
    const Books books = make_books(parse_config("{}"));
    CHECK(books.symbols.empty());
    CHECK(books.books.empty());
    CHECK_FALSE(books.last_update_id.has_value());
  }

  SECTION("seeded_books without symbols: there is nothing to fill") {
    for (const char* config : {R"({"seeded_books": {"seed": 42, "last_update_id": 730214}})",
                               R"({"symbols": [],
                                   "seeded_books": {"seed": 42, "last_update_id": 730214}})"}) {
      CAPTURE(config);
      const Books books = make_books(parse_config(config));
      CHECK(books.symbols.empty());
      CHECK(books.books.empty());
      CHECK(books.last_update_id == std::uint64_t{730214});
    }
  }
}

TEST_CASE("depth: E-6, a configured symbol without a book gets -1112 (AC-42)", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  check_error(get_depth(router, "symbol=BTCUSDT"), kE6);
  check_error(get_depth(router, "symbol=ETHUSDT"), kE6);

  // The body carries no level, and it is not the answer for an unknown symbol.
  const Response response = get_depth(router, "symbol=BTCUSDT");
  CHECK(response.body() == R"({"code":-1112,"msg":"No orders on book for symbol."})");
  CHECK(response.body().find("bids") == std::string::npos);
  CHECK(response.body().find("asks") == std::string::npos);
  CHECK(response.body() != get_depth(router, "symbol=NOSUCHPAIR").body());
}

TEST_CASE("depth: E-2, no symbol or an empty symbol gets -1102 (AC-18, AC-19)", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  // AC-18: GET /api/v3/depth and GET /api/v3/depth?limit=5.
  check_error(router.handle(make_request(http::verb::get, "/api/v3/depth")), kE2);
  check_error(router.handle(make_request(http::verb::get, "/api/v3/depth?")), kE2);
  check_error(get_depth(router, "limit=5"), kE2);

  // AC-19: symbol= with an empty value, and a name without a value.
  check_error(get_depth(router, "symbol="), kE2);
  check_error(get_depth(router, "symbol"), kE2);
  check_error(get_depth(router, "symbol=&limit=5"), kE2);

  // Names are compared byte for byte, so these are other names and no symbol was sent.
  check_each(router,
             {"Symbol=BTCUSDT", "SYMBOL=BTCUSDT", "symbol%3DBTCUSDT", "symbols=BTCUSDT", "=BTCUSDT",
              "%20symbol=BTCUSDT"},
             kE2);
}

TEST_CASE("depth: E-5, a symbol the server does not list gets -1121 (AC-20, AC-21, AC-22)",
          "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  SECTION("AC-20: an unknown symbol") {
    check_each(router, {"symbol=NOSUCHPAIR", "symbol=BTC", "symbol=BTCUSDTX", "symbol=USDTBTC"},
               kE5);
  }

  SECTION("AC-21: a configured symbol in lower or mixed case is not that symbol") {
    check_each(router, {"symbol=btcusdt", "symbol=Btcusdt", "symbol=BTCusdt", "symbol=ethusdt"},
               kE5);
  }

  SECTION("AC-22: characters that are neither letters nor digits; never -1100") {
    check_each(router,
               {"symbol=BTC-USDT", "symbol=BTC%2FUSDT", "symbol=BTC/USDT", "symbol=BTC_USDT",
                "symbol=BTC.USDT"},
               kE5);
  }

  SECTION("nothing is trimmed, and a + is not the symbol either") {
    check_each(router,
               {"symbol=%20BTCUSDT", "symbol=BTCUSDT%20", "symbol=BTC%20USDT", "symbol=BTC+USDT",
                "symbol=BTCUSDT%00", "symbol=%00BTCUSDT", "symbol=BTCUSDT%0A"},
               kE5);
  }

  SECTION("a % that decodes to nothing stays, and the value is then no symbol") {
    check_each(router, {"symbol=BTCUSDT%", "symbol=BTC%2", "symbol=BTCUSDT=X"}, kE5);
  }

  SECTION("bytes that are not ASCII, and a value of several thousand characters") {
    check_each(router, {"symbol=BTC%C3%9CSDT", "symbol=%E2%82%BFUSDT"}, kE5);
    check_error(get_depth(router, "symbol=" + std::string(5000, 'A')), kE5);
    check_error(get_depth(router, "symbol=BTCUSDT" + std::string(5000, 'T')), kE5);
  }
}

TEST_CASE("depth: E-3 and E-4, the form of limit is checked before the symbol is looked up",
          "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  // Each bad limit gets the same answer with a configured symbol and with an unknown one
  // (design 6.7: extra evidence for AC-14 to AC-17 that can be seen without a book).
  for (const char* symbol : {"BTCUSDT", "NOSUCHPAIR"}) {
    const std::string with_symbol = std::string("symbol=") + symbol + "&limit=";
    CAPTURE(symbol);

    SECTION(std::string("AC-17: an empty limit gets -1105, symbol ") + symbol) {
      check_error(get_depth(router, with_symbol), kE3);
      check_error(get_depth(router, std::string("symbol=") + symbol + "&limit"), kE3);
      check_error(get_depth(router, std::string("limit=&symbol=") + symbol), kE3);
    }

    SECTION(std::string("AC-14: limit=0 gets -1130, symbol ") + symbol) {
      check_each(router, {with_symbol + "0", with_symbol + "00", with_symbol + "000"}, kE4);
    }

    SECTION(std::string("AC-15: a negative limit gets -1130, symbol ") + symbol) {
      check_each(router, {with_symbol + "-1", with_symbol + "-0", with_symbol + "-7500"}, kE4);
    }

    SECTION(std::string("AC-16: a limit that is not a whole number gets -1130, symbol ") + symbol) {
      check_each(router,
                 {with_symbol + "abc", with_symbol + "1.5", with_symbol + "1e3",
                  with_symbol + "0x10", with_symbol + "5a", with_symbol + "1,000"},
                 kE4);
    }

    SECTION(std::string("signs, spaces and digits that are not ASCII get -1130, symbol ") +
            symbol) {
      check_each(
          router,
          {with_symbol + "+5", with_symbol + "%2B5", with_symbol + "%205", with_symbol + "5%20",
           with_symbol + "%D9%A1%D9%A2", with_symbol + "%30", with_symbol + "5%00"},
          kE4);
    }
  }
}

TEST_CASE("depth: an accepted limit, and a limit above the maximum, is not refused as a limit",
          "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  // Without a book these requests end at the check after the limit: -1112 for a configured
  // symbol, -1121 for an unknown one. That shows only that the limit passed (design 6.7); what
  // such a request returns from a book is in test_depth_seeded.cpp.
  const std::vector<std::string> limits{"1",
                                        "5",
                                        "100",
                                        "5000",
                                        "7500",
                                        "7501",
                                        "10000",
                                        "18446744073709551616",
                                        "100000000000000000000000000000",
                                        "007",
                                        "0100",
                                        "%35",
                                        std::string(1000, '9')};
  for (const std::string& limit : limits) {
    CAPTURE(limit);
    check_error(get_depth(router, "symbol=BTCUSDT&limit=" + limit), kE6);
    check_error(get_depth(router, "limit=" + limit + "&symbol=BTCUSDT"), kE6);
    check_error(get_depth(router, "symbol=NOSUCHPAIR&limit=" + limit), kE5);
  }
}

TEST_CASE("depth: E-1, symbol or limit sent more than once gets -1101", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  check_each(router,
             {"symbol=BTCUSDT&symbol=ETHUSDT", "symbol=BTCUSDT&symbol=BTCUSDT",
              "symbol=BTCUSDT&symbol=", "symbol=&symbol=", "symbol&symbol",
              "symbol=BTCUSDT&limit=5&limit=5", "symbol=BTCUSDT&limit=5&limit=6", "limit=1&limit=2",
              "symbol=BTCUSDT&limit=&limit=", "symbol=BTCUSDT&symbol=ETHUSDT&limit=5&limit=6",
              "symbol=BTCUSDT&symbol=BTCUSDT&symbol=BTCUSDT"},
             kE1);

  SECTION("the count is taken on the decoded names") {
    check_each(router,
               {"symbol=BTCUSDT&%73ymbol=ETHUSDT", "%73ymbol=BTCUSDT&symbo%6C=BTCUSDT",
                "symbol=BTCUSDT&limit=5&%6Cimit=5"},
               kE1);
  }

  SECTION("a name in another case is another name, so nothing was sent twice") {
    check_error(get_depth(router, "symbol=BTCUSDT&Symbol=ETHUSDT"), kE6);
    check_error(get_depth(router, "symbol=BTCUSDT&limit=5&LIMIT=5"), kE6);
  }
}

TEST_CASE("depth: every other parameter is ignored, however often it occurs", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  // Each of these is answered as symbol=BTCUSDT alone, which on this server is -1112.
  check_each(router,
             {"symbol=BTCUSDT&foo=bar", "symbol=BTCUSDT&foo=1&foo=2", "foo=1&symbol=BTCUSDT&foo=2",
              "symbol=BTCUSDT&symbolStatus=TRADING", "symbol=BTCUSDT&symbolStatus=HALT",
              "symbol=BTCUSDT&symbolStatus=nonsense",
              "symbol=BTCUSDT&symbolStatus=TRADING&symbolStatus=HALT",
              "symbol=BTCUSDT&timestamp=1&signature=x", "symbol=BTCUSDT&LIMIT=0",
              "symbol=BTCUSDT&Limit=abc", "symbol=BTCUSDT&recvWindow=5000", "symbol=BTCUSDT&=5",
              "symbol=BTCUSDT&limits=0"},
             kE6);

  SECTION("empty pieces, any order, and encoded names and values") {
    check_each(router,
               {"&&symbol=BTCUSDT&", "limit=5&symbol=BTCUSDT", "symbol=%42TCUSDT",
                "%73ymbol=BTCUSDT", "symbol=BTCUSDT&limit=%35", "symbol=%42%54%43%55%53%44%54"},
               kE6);
  }
}

TEST_CASE("depth: the order of checks of design 4.2, one error per request", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  SECTION("the table of design 4.2") {
    check_error(get_depth(router, "limit=0"), kE2);  // AC-25
    check_error(get_depth(router, "symbol=&limit=abc"), kE2);
    check_error(get_depth(router, "symbol=NOSUCHPAIR&limit=0"), kE4);
    check_error(get_depth(router, "symbol=NOSUCHPAIR&limit="), kE3);
    check_error(get_depth(router, "symbol=NOSUCHPAIR&limit=7501"), kE5);
    check_error(get_depth(router, "symbol=BTCUSDT&symbol=ETHUSDT&limit=0"), kE1);
    check_error(get_depth(router, "limit=1&limit=2"), kE1);
    check_error(get_depth(router, "symbol=BTCUSDT&limit=0"), kE4);     // on N1
    check_error(get_depth(router, "symbol=BTCUSDT&limit=7501"), kE6);  // on N1
    check_error(get_depth(router, "symbol=btcusdt&limit=5"), kE5);     // on N1
  }

  SECTION("step 1, a repeated parameter, comes before everything else") {
    check_error(get_depth(router, "limit=0&limit=0"), kE1);         // also no symbol
    check_error(get_depth(router, "symbol=&symbol="), kE1);         // also an empty symbol
    check_error(get_depth(router, "symbol=X&limit=&limit="), kE1);  // also an empty limit
    check_error(get_depth(router, "symbol=NOSUCHPAIR&symbol=NOSUCHPAIR"), kE1);
  }

  SECTION("step 2, the symbol's presence, comes before the form of limit") {
    check_error(get_depth(router, "limit="), kE2);
    check_error(get_depth(router, "limit=abc"), kE2);
    check_error(get_depth(router, "limit=0&symbol="), kE2);
    check_error(get_depth(router, "limit=7501"), kE2);
  }

  SECTION("steps 3 and 4, the form of limit, come before the symbol is looked up") {
    check_error(get_depth(router, "symbol=btcusdt&limit="), kE3);
    check_error(get_depth(router, "symbol=btcusdt&limit=-1"), kE4);
    check_error(get_depth(router, "symbol=BTCUSDT&limit="), kE3);
    check_error(get_depth(router, "symbol=BTC-USDT&limit=1.5"), kE4);
  }

  SECTION("step 5, an unknown symbol, comes before the missing book") {
    check_error(get_depth(router, "symbol=NOSUCHPAIR"), kE5);
    check_error(get_depth(router, "symbol=BTCUSDT"), kE6);
  }

  SECTION("AC-25: exactly one error object in the body") {
    const Response response = get_depth(router, "limit=0");
    CHECK(response.body() == kE2);
    const auto json = nlohmann::json::parse(response.body());
    CHECK(json.is_object());
    CHECK(json.size() == 2);
    CHECK(json["code"].get<int>() == -1102);
  }
}

TEST_CASE("depth: a server that knows no symbol answers every symbol with -1121", "[rest][depth]") {
  const VirtualClock clock;

  SECTION("the one-argument router: no symbol, no book") {
    const Router router{clock};
    check_error(get_depth(router, "symbol=BTCUSDT"), kE5);
    check_error(get_depth(router, "symbol=ETHUSDT&limit=5"), kE5);
    check_error(get_depth(router, "symbol=NOSUCHPAIR"), kE5);
    // The checks that need no symbol list are the same.
    check_error(get_depth(router, ""), kE2);
    check_error(get_depth(router, "limit=0"), kE2);
    check_error(get_depth(router, "symbol=BTCUSDT&limit=0"), kE4);
    check_error(get_depth(router, "symbol=BTCUSDT&limit="), kE3);
    check_error(get_depth(router, "symbol=BTCUSDT&symbol=BTCUSDT"), kE1);
  }

  SECTION("input N0: a config without symbols") {
    const Books books = make_books(parse_config("{}"));
    const Router router{clock, books};
    check_error(get_depth(router, "symbol=BTCUSDT"), kE5);
    check_error(get_depth(router, "symbol=NOSUCHPAIR"), kE5);
    check_error(get_depth(router, ""), kE2);
  }

  SECTION("seeded_books without symbols: nothing was filled, so every symbol is unknown") {
    const Books books =
        make_books(parse_config(R"({"seeded_books": {"seed": 42, "last_update_id": 730214}})"));
    const Router router{clock, books};
    check_error(get_depth(router, "symbol=BTCUSDT"), kE5);
    check_error(get_depth(router, "symbol=ETHUSDT&limit=7500"), kE5);
    check_error(get_depth(router, ""), kE2);
  }
}

TEST_CASE("depth: E-7, every other method gets 405 with Allow: GET (AC-30)", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  // The page the router already sends for a known path with another method.
  const std::string page =
      "<html>\n<head><title>405 Method Not Allowed</title></head>\n<body>\n"
      "<center><h1>405 Method Not Allowed</h1></center>\n</body>\n</html>\n";

  for (const http::verb method : {http::verb::post, http::verb::put, http::verb::delete_,
                                  http::verb::head, http::verb::patch, http::verb::options}) {
    // The method is checked before any parameter: with no symbol this is 405, not -1102, and
    // a query string or a body changes nothing.
    for (const char* target :
         {"/api/v3/depth", "/api/v3/depth?", "/api/v3/depth?symbol=BTCUSDT",
          "/api/v3/depth?symbol=BTCUSDT&limit=5", "/api/v3/depth?limit=0",
          "/api/v3/depth?symbol=NOSUCHPAIR", "/api/v3/depth?symbol=BTCUSDT&symbol=BTCUSDT"}) {
      for (const char* body : {"", "symbol=BTCUSDT"}) {
        CAPTURE(http::to_string(method), target, body);
        const Response response = router.handle(make_request(method, target, body));
        CHECK(response.result() == http::status::method_not_allowed);
        CHECK(header(response, http::field::allow) == "GET");
        CHECK(header(response, http::field::content_type) == "text/html; charset=utf-8");
        CHECK(response.body() == page);
      }
    }
  }

  SECTION("the one-argument router answers the same") {
    const Router plain{clock};
    const Response response = plain.handle(make_request(http::verb::post, "/api/v3/depth"));
    CHECK(response.result() == http::status::method_not_allowed);
    CHECK(header(response, http::field::allow) == "GET");
  }
}

TEST_CASE("depth: paths that are not exactly /api/v3/depth stay unknown", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  for (const char* target :
       {"/api/v3/depth/", "/api/v3/Depth", "/api/v1/depth", "/api/v3/depthx", "/api/v3/dept",
        "/api/v3/depth/?symbol=BTCUSDT", "/api/v3/Depth?symbol=BTCUSDT", "/depth"}) {
    CAPTURE(target);
    const Response response = router.handle(make_request(http::verb::get, target));
    CHECK(response.result() == http::status::not_found);
    CHECK(header(response, http::field::content_type) == "text/html; charset=utf-8");
  }
}

TEST_CASE("depth: a request body on GET is ignored", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  // Parameters are read from the query string only.
  check_error(router.handle(make_request(http::verb::get, "/api/v3/depth", "symbol=BTCUSDT")), kE2);
  check_error(router.handle(make_request(http::verb::get, "/api/v3/depth?symbol=NOSUCHPAIR",
                                         "symbol=BTCUSDT")),
              kE5);
  check_error(router.handle(make_request(http::verb::get, "/api/v3/depth?symbol=BTCUSDT",
                                         "limit=0&symbol=ETHUSDT")),
              kE6);
}

TEST_CASE("depth: an error response follows the request's keep-alive choice", "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  Request request = make_request(http::verb::get, "/api/v3/depth?symbol=NOSUCHPAIR");

  request.keep_alive(true);
  const Response kept = router.handle(request);
  CHECK(kept.keep_alive());
  check_error(kept, kE5);

  request.keep_alive(false);
  CHECK_FALSE(router.handle(request).keep_alive());
}

TEST_CASE("depth: errors leave the server as it was, and equal requests get equal bytes",
          "[rest][depth]") {
  const VirtualClock clock;
  const Books books = make_books(parse_config(kInputN1));
  const Router router{clock, books};

  const std::string before = get_depth(router, "symbol=BTCUSDT").body();
  for (const char* query :
       {"", "limit=0", "symbol=", "symbol=NOSUCHPAIR", "symbol=btcusdt", "symbol=BTC-USDT",
        "symbol=BTCUSDT&limit=0", "symbol=BTCUSDT&limit=-1", "symbol=BTCUSDT&limit=abc",
        "symbol=BTCUSDT&limit=", "symbol=BTCUSDT&limit=7501", "symbol=BTCUSDT&symbol=ETHUSDT"}) {
    CAPTURE(query);
    const std::string first = get_depth(router, query).body();
    CHECK(get_depth(router, query).body() == first);
    CHECK(get_depth(router, "symbol=BTCUSDT").body() == before);
  }

  // ping and time on the same router are as before.
  CHECK(router.handle(make_request(http::verb::get, "/api/v3/ping")).body() == "{}");
  CHECK(router.handle(make_request(http::verb::get, "/api/v3/time")).result() == http::status::ok);
}
