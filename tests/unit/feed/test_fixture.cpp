// Reading and writing fixture files.

#include "feed/fixture.hpp"
#include "feed/support/tls_test_server.hpp"  // TempFile
#include "support/printers.hpp"              // IWYU pragma: keep

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using fauxchange::Timestamp;
using fauxchange::feed::Fixture;
using fauxchange::feed::FixtureError;
using fauxchange::feed::FixtureKind;
using fauxchange::feed::FixtureMeta;
using fauxchange::feed::FixtureWriter;
using fauxchange::feed::load_fixture;
using fauxchange::feed::parse_fixture;
using fauxchange::feed::test::TempFile;

namespace {

const char* const kMeta =
    R"({"kind":"meta","format":1,"exchange":"example","symbol":"BTCUSDT","synthetic":true,"description":"two records"})";

}  // namespace

TEST_CASE("fixture: records are read in order with their payload untouched", "[fixture]") {
  // The odd spacing and key order inside "data" must survive: the payload is what was on
  // the wire, not a re-serialized copy.
  const std::string text =
      std::string(kMeta) + "\n" + "# a comment line, and a blank line below\n\n" +
      R"({"kind":"stream","t":1000001,"data":{"u": 5,"U":3,  "e":"depthUpdate"}})" + "\n" +
      R"({"kind":"snapshot","t":1000002,"limit":1000,"data":{"lastUpdateId":4,"bids":[],"asks":[]}})" +
      "\n";

  const Fixture fixture = parse_fixture(text, "test");

  CHECK(fixture.meta.exchange == "example");
  CHECK(fixture.meta.symbol == "BTCUSDT");
  CHECK(fixture.meta.synthetic);
  CHECK(fixture.meta.description == "two records");
  REQUIRE(fixture.records.size() == 2);
  CHECK(fixture.records[0].kind == FixtureKind::Stream);
  CHECK(fixture.records[0].received_at == Timestamp::from_micros(1000001));
  CHECK(fixture.records[0].limit == 0);
  CHECK(fixture.records[0].payload == R"({"u": 5,"U":3,  "e":"depthUpdate"})");
  CHECK(fixture.records[1].kind == FixtureKind::Snapshot);
  CHECK(fixture.records[1].received_at == Timestamp::from_micros(1000002));
  CHECK(fixture.records[1].limit == 1000);
  CHECK(fixture.records[1].payload == R"({"lastUpdateId":4,"bids":[],"asks":[]})");
}

TEST_CASE("fixture: what the writer writes, the reader reads back", "[fixture]") {
  const TempFile file("");
  const std::string diff =
      R"({"stream":"btcusdt@depth@100ms","data":{"e":"depthUpdate","U":1,"u":2}})";
  const std::string snapshot = R"({"lastUpdateId":2,"bids":[["1.0","2.0"]],"asks":[]})";
  {
    FixtureWriter writer(file.path(), FixtureMeta{"binance.us", "BTCUSDT", false, "round trip"});
    writer.write_stream(Timestamp::from_micros(1797196460042123), diff);
    writer.write_snapshot(Timestamp::from_micros(1797196460912345), 5000, snapshot);
    CHECK(writer.records_written() == 2);
  }

  const Fixture fixture = load_fixture(file.path());

  CHECK(fixture.meta.exchange == "binance.us");
  CHECK(fixture.meta.symbol == "BTCUSDT");
  CHECK_FALSE(fixture.meta.synthetic);
  CHECK(fixture.meta.description == "round trip");
  REQUIRE(fixture.records.size() == 2);
  CHECK(fixture.records[0].kind == FixtureKind::Stream);
  CHECK(fixture.records[0].received_at == Timestamp::from_micros(1797196460042123));
  CHECK(fixture.records[0].payload == diff);
  CHECK(fixture.records[1].kind == FixtureKind::Snapshot);
  CHECK(fixture.records[1].limit == 5000);
  CHECK(fixture.records[1].payload == snapshot);
}

TEST_CASE("fixture: the writer refuses a payload that spans lines", "[fixture]") {
  const TempFile file("");
  FixtureWriter writer(file.path(), FixtureMeta{"example", "BTCUSDT", true, ""});

  CHECK_THROWS_AS(writer.write_stream(Timestamp{}, "{\n}"), FixtureError);
  CHECK_THROWS_AS(writer.write_stream(Timestamp{}, ""), FixtureError);
  CHECK(writer.records_written() == 0);
}

TEST_CASE("fixture: malformed files are errors that name the line", "[fixture]") {
  const auto fails_with = [](const std::string& text, const std::string& expected) {
    CHECK_THROWS_MATCHES(parse_fixture(text, "bad.jsonl"), FixtureError,
                         MessageMatches(ContainsSubstring(expected)));
  };
  const std::string meta = std::string(kMeta) + "\n";

  fails_with("", "no meta line");
  fails_with(R"({"kind":"stream","t":1,"data":{}})",
             "bad.jsonl:1: the first record must be the meta line");
  fails_with(R"({"kind":"meta","format":2,"symbol":"BTCUSDT"})", "unsupported fixture format");
  fails_with(R"({"kind":"meta","format":1})", "no \"symbol\"");
  fails_with(meta + "not json\n", "bad.jsonl:2: not a JSON object");
  fails_with(meta + R"({"kind":"depth","t":1,"data":{}})", "unknown record kind \"depth\"");
  fails_with(meta + R"({"kind":"stream","t":1})", "\"data\" must be the last key");
  fails_with(meta + R"({"kind":"stream","data":{}})", "\"t\" is missing");
  fails_with(meta + R"({"kind":"snapshot","t":1,"data":{}})", "needs an unsigned \"limit\"");
  fails_with(meta + meta, "a second meta line");
}

TEST_CASE("fixture: a missing file is a FixtureError", "[fixture]") {
  CHECK_THROWS_AS(load_fixture("/nonexistent/fixture.jsonl"), FixtureError);
}
