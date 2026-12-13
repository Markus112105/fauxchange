#pragma once

// Fixture files: recorded (or hand-written) market data that tests and the viewer's DEMO
// mode replay.
//
// A fixture is a JSON Lines text file. Blank lines and lines starting with '#' are ignored,
// so a hand-written fixture can explain itself. The first record is the meta line; every
// other record carries one message exactly as the exchange sent it:
//
//   {"kind":"meta","format":1,"exchange":"binance.us","symbol":"BTCUSDT","synthetic":false,
//    "description":"..."}
//   {"kind":"stream","t":1797196460042123,"data":{...one WebSocket text frame...}}
//   {"kind":"snapshot","t":1797196460912345,"limit":1000,"data":{...one REST depth body...}}
//
// "t" is the receive time in microseconds since the Unix epoch. "data" is always the last
// key, and the reader returns its text byte for byte, so a fixture replays what was on the
// wire rather than a re-serialized copy. Records are in the order they were received.
// tests/fixtures/README.md describes the files that exist.

#include "common/clock.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange::feed {

inline constexpr int kFixtureFormat = 1;

struct FixtureMeta {
  std::string exchange;
  std::string symbol;
  /// True for fixtures written by hand or generated, false for ones recorded by tools/capture.
  bool synthetic = false;
  std::string description;
};

enum class FixtureKind { Stream, Snapshot };

struct FixtureRecord {
  FixtureKind kind = FixtureKind::Stream;
  Timestamp received_at;
  /// For snapshots: the `limit` the snapshot was requested with. Zero for stream records.
  std::size_t limit = 0;
  /// The message text exactly as received.
  std::string payload;
};

struct Fixture {
  FixtureMeta meta;
  std::vector<FixtureRecord> records;
};

/// Thrown for a fixture that cannot be read. The message carries the file and line number.
class FixtureError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/// Reads a whole fixture file. Throws FixtureError.
[[nodiscard]] Fixture load_fixture(const std::filesystem::path& path);

/// Parses fixture text. `name` is used in error messages. Throws FixtureError.
[[nodiscard]] Fixture parse_fixture(std::string_view text, std::string_view name);

/// Writes a fixture file one record at a time. Each record is flushed as it is written, so a
/// capture that is interrupted still leaves a readable file.
class FixtureWriter {
 public:
  /// Creates or truncates `path` and writes the meta line. Throws FixtureError.
  FixtureWriter(const std::filesystem::path& path, const FixtureMeta& meta);

  /// `payload` must be one JSON value on a single line, which is what the exchange sends.
  /// Throws FixtureError if it contains a line break or the file cannot be written.
  void write_stream(Timestamp received_at, std::string_view payload);
  void write_snapshot(Timestamp received_at, std::size_t limit, std::string_view payload);

  [[nodiscard]] std::size_t records_written() const noexcept { return records_; }

 private:
  void write_line(const std::string& head, std::string_view payload);

  std::ofstream file_;
  std::string path_;
  std::size_t records_ = 0;
};

}  // namespace fauxchange::feed
