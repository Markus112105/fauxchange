// Parsing the exchange's JSON into feed types.
//
// The payloads are the examples from https://docs.binance.us ("Order Book Depth Diff
// Stream", "Trade Data Stream", "Get Order Book Depth") and messages received from the live
// service on 2026-12-13.

#include "feed/parse.hpp"
#include "feed/support/feed_printers.hpp"  // IWYU pragma: keep

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>
#include <variant>

using Catch::Matchers::ContainsSubstring;
using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::Timestamp;
using fauxchange::feed::BookLevel;
using fauxchange::feed::DepthDiff;
using fauxchange::feed::DepthSnapshot;
using fauxchange::feed::parse_depth_snapshot;
using fauxchange::feed::parse_stream_message;
using fauxchange::feed::ParseError;
using fauxchange::feed::PublicTrade;
using fauxchange::feed::UnknownMessage;

namespace {

BookLevel level(const char* price, const char* quantity) {
  return BookLevel{*Price::parse(price), *Quantity::parse(quantity)};
}

std::string error_of(const fauxchange::feed::StreamMessage& message) {
  REQUIRE(std::holds_alternative<ParseError>(message));
  return std::get<ParseError>(message).message;
}

}  // namespace

TEST_CASE("parse: a depth diff from the raw stream", "[parse]") {
  const auto message = parse_stream_message(
      R"({"e":"depthUpdate","E":1797196460042,"s":"BTCUSDT","U":3604857718,"u":3604857722,)"
      R"("b":[["47960.36000000","0.00148000"],["47955.10000000","0.00000000"]],)"
      R"("a":[["47968.04000000","0.06256000"]]})");

  REQUIRE(std::holds_alternative<DepthDiff>(message));
  const DepthDiff& diff = std::get<DepthDiff>(message);
  CHECK(diff.symbol == "BTCUSDT");
  CHECK(diff.event_time == Timestamp::from_millis(1797196460042));
  CHECK(diff.first_update_id == 3604857718);
  CHECK(diff.final_update_id == 3604857722);
  REQUIRE(diff.bids.size() == 2);
  CHECK(diff.bids[0] == level("47960.36", "0.00148"));
  CHECK(diff.bids[1] == level("47955.10", "0"));  // zero quantity: the level is to be removed
  REQUIRE(diff.asks.size() == 1);
  CHECK(diff.asks[0] == level("47968.04", "0.06256"));
}

TEST_CASE("parse: a depth diff wrapped by a combined stream", "[parse]") {
  const auto message = parse_stream_message(
      R"({"stream":"btcusdt@depth@100ms","data":{"e":"depthUpdate","E":1797196487517,)"
      R"("s":"BTCUSDT","U":3604858281,"u":3604858285,"b":[],"a":[["47975.83000000","1.5"]]}})");

  REQUIRE(std::holds_alternative<DepthDiff>(message));
  const DepthDiff& diff = std::get<DepthDiff>(message);
  CHECK(diff.first_update_id == 3604858281);
  CHECK(diff.final_update_id == 3604858285);
  CHECK(diff.bids.empty());
  REQUIRE(diff.asks.size() == 1);
  CHECK(diff.asks[0] == level("47975.83", "1.5"));
}

TEST_CASE("parse: a trade", "[parse]") {
  const auto message = parse_stream_message(
      R"({"e":"trade","E":1797196472680,"s":"BTCUSDT","t":35264209,"p":"47972.12000000",)"
      R"("q":"0.00022000","T":1797196472679,"m":true,"M":true})");

  REQUIRE(std::holds_alternative<PublicTrade>(message));
  const PublicTrade& trade = std::get<PublicTrade>(message);
  CHECK(trade.symbol == "BTCUSDT");
  CHECK(trade.event_time == Timestamp::from_millis(1797196472680));
  CHECK(trade.trade_time == Timestamp::from_millis(1797196472679));
  CHECK(trade.trade_id == 35264209);
  CHECK(trade.price == *Price::parse("47972.12"));
  CHECK(trade.quantity == *Quantity::parse("0.00022"));
  CHECK(trade.buyer_is_maker);
}

TEST_CASE("parse: the documentation's short decimals are accepted", "[parse]") {
  // The docs' examples use "0.001" and "100" rather than eight decimals.
  const auto message = parse_stream_message(
      R"({"e":"trade","E":1672515782136,"s":"BNBBTC","t":12345,"p":"0.001","q":"100",)"
      R"("T":1672515782136,"m":false,"M":true})");

  REQUIRE(std::holds_alternative<PublicTrade>(message));
  CHECK(std::get<PublicTrade>(message).price == *Price::parse("0.001"));
  CHECK(std::get<PublicTrade>(message).quantity == *Quantity::parse("100"));
  CHECK_FALSE(std::get<PublicTrade>(message).buyer_is_maker);
}

TEST_CASE("parse: messages that are not market data are reported as unknown", "[parse]") {
  SECTION("a subscription response") {
    const auto message = parse_stream_message(R"({"result":null,"id":1})");
    REQUIRE(std::holds_alternative<UnknownMessage>(message));
    CHECK(std::get<UnknownMessage>(message).event_type.empty());
  }
  SECTION("an event type the feed does not handle") {
    const auto message = parse_stream_message(R"({"e":"aggTrade","E":1672515782136,"s":"BNBBTC"})");
    REQUIRE(std::holds_alternative<UnknownMessage>(message));
    CHECK(std::get<UnknownMessage>(message).event_type == "aggTrade");
  }
}

TEST_CASE("parse: malformed stream messages are errors that say what is wrong", "[parse]") {
  CHECK_THAT(error_of(parse_stream_message("not json")), ContainsSubstring("not valid JSON"));
  CHECK_THAT(error_of(parse_stream_message("[1,2]")), ContainsSubstring("not a JSON object"));
  CHECK_THAT(error_of(parse_stream_message(
                 R"({"e":"depthUpdate","E":1,"s":"BTCUSDT","u":5,"b":[],"a":[]})")),
             ContainsSubstring("\"U\""));
  CHECK_THAT(error_of(parse_stream_message(
                 R"({"e":"depthUpdate","E":1,"s":"BTCUSDT","U":9,"u":5,"b":[],"a":[]})")),
             ContainsSubstring("greater than"));
  CHECK_THAT(error_of(parse_stream_message(
                 R"({"e":"depthUpdate","E":1,"s":"BTCUSDT","U":1,"u":5,"b":[["1.0"]],"a":[]})")),
             ContainsSubstring("[price, quantity]"));
  // A JSON number where a decimal string belongs would have gone through a double.
  CHECK_THAT(error_of(parse_stream_message(
                 R"({"e":"depthUpdate","E":1,"s":"BTCUSDT","U":1,"u":5,"b":[[1.5,"2"]],"a":[]})")),
             ContainsSubstring("[price, quantity]"));
  CHECK_THAT(
      error_of(parse_stream_message(
          R"({"e":"depthUpdate","E":1,"s":"BTCUSDT","U":1,"u":5,"b":[["abc","2"]],"a":[]})")),
      ContainsSubstring("not a valid decimal"));
  // Nine decimals cannot be held exactly, and must not be rounded.
  CHECK_THAT(
      error_of(parse_stream_message(
          R"({"e":"trade","E":1,"s":"BTCUSDT","t":1,"p":"1.000000001","q":"1","T":1,"m":true})")),
      ContainsSubstring("\"p\""));
  CHECK_THAT(error_of(parse_stream_message(
                 R"({"e":"trade","E":1,"s":"BTCUSDT","t":1,"p":"1","q":"1","T":1})")),
             ContainsSubstring("\"m\""));
}

TEST_CASE("parse: a depth snapshot", "[parse]") {
  const auto parsed = parse_depth_snapshot(
      R"({"lastUpdateId":3604857083,)"
      R"("bids":[["47981.94000000","0.00022000"],["47981.86000000","0.00148000"]],)"
      R"("asks":[["47982.26000000","0.06256000"]]})");

  REQUIRE(std::holds_alternative<DepthSnapshot>(parsed));
  const DepthSnapshot& snapshot = std::get<DepthSnapshot>(parsed);
  CHECK(snapshot.last_update_id == 3604857083);
  REQUIRE(snapshot.bids.size() == 2);
  CHECK(snapshot.bids[0] == level("47981.94", "0.00022"));
  CHECK(snapshot.bids[1] == level("47981.86", "0.00148"));
  REQUIRE(snapshot.asks.size() == 1);
  CHECK(snapshot.asks[0] == level("47982.26", "0.06256"));
}

TEST_CASE("parse: snapshot errors", "[parse]") {
  SECTION("an error body from the exchange carries its message") {
    const auto parsed = parse_depth_snapshot(R"({"code":-1121,"msg":"Invalid symbol."})");
    REQUIRE(std::holds_alternative<ParseError>(parsed));
    CHECK_THAT(std::get<ParseError>(parsed).message, ContainsSubstring("Invalid symbol."));
  }
  SECTION("a missing lastUpdateId") {
    const auto parsed = parse_depth_snapshot(R"({"bids":[],"asks":[]})");
    REQUIRE(std::holds_alternative<ParseError>(parsed));
    CHECK_THAT(std::get<ParseError>(parsed).message, ContainsSubstring("lastUpdateId"));
  }
  SECTION("a missing side") {
    const auto parsed = parse_depth_snapshot(R"({"lastUpdateId":7,"bids":[]})");
    REQUIRE(std::holds_alternative<ParseError>(parsed));
    CHECK_THAT(std::get<ParseError>(parsed).message, ContainsSubstring("\"asks\""));
  }
  SECTION("an HTML error page") {
    const auto parsed = parse_depth_snapshot("<html><body>451</body></html>");
    REQUIRE(std::holds_alternative<ParseError>(parsed));
  }
}
