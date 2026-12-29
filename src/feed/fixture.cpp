#include "feed/fixture.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <sstream>
#include <string>

namespace fauxchange::feed {

namespace {

using Json = nlohmann::json;

constexpr std::string_view kDataKey = ",\"data\":";

[[noreturn]] void fail(std::string_view name, std::size_t line, const std::string& problem) {
  throw FixtureError(std::string(name) + ":" + std::to_string(line) + ": " + problem);
}

FixtureMeta read_meta(const Json& json, std::string_view name, std::size_t line) {
  const auto format = json.find("format");
  if (format == json.end() || !format->is_number_integer() ||
      format->get<int>() != kFixtureFormat) {
    fail(name, line,
         "unsupported fixture format (expected " + std::to_string(kFixtureFormat) + ")");
  }
  FixtureMeta meta;
  meta.exchange = json.value("exchange", std::string());
  meta.symbol = json.value("symbol", std::string());
  meta.synthetic = json.value("synthetic", false);
  meta.description = json.value("description", std::string());
  if (meta.symbol.empty()) fail(name, line, "the meta line has no \"symbol\"");
  return meta;
}

}  // namespace

Fixture parse_fixture(std::string_view text, std::string_view name) {
  Fixture fixture;
  bool have_meta = false;
  std::size_t line_number = 0;

  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    ++line_number;

    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line.front() == '#') continue;

    // Everything before "data" is small and in this project's own format; "data" is the raw
    // payload. Parse the head on its own so the payload is never re-serialized.
    const std::size_t data_at = line.find(kDataKey);
    const std::string head = data_at == std::string_view::npos
                                 ? std::string(line)
                                 : std::string(line.substr(0, data_at)) + "}";
    const Json json = Json::parse(head, nullptr, /*allow_exceptions=*/false);
    if (json.is_discarded() || !json.is_object()) fail(name, line_number, "not a JSON object");

    const std::string kind = json.value("kind", std::string());
    if (kind == "meta") {
      if (have_meta) fail(name, line_number, "a second meta line");
      fixture.meta = read_meta(json, name, line_number);
      have_meta = true;
      continue;
    }
    if (!have_meta) fail(name, line_number, "the first record must be the meta line");
    if (kind != "stream" && kind != "snapshot") {
      fail(name, line_number, "unknown record kind \"" + kind + "\"");
    }
    if (data_at == std::string_view::npos || line.back() != '}') {
      fail(name, line_number, "\"data\" must be the last key of the record");
    }

    FixtureRecord record;
    record.kind = kind == "stream" ? FixtureKind::Stream : FixtureKind::Snapshot;
    const auto received_at = json.find("t");
    if (received_at == json.end() || !received_at->is_number_integer()) {
      fail(name, line_number, "\"t\" is missing or not an integer");
    }
    record.received_at = Timestamp::from_micros(received_at->get<std::int64_t>());
    if (record.kind == FixtureKind::Snapshot) {
      const auto limit = json.find("limit");
      if (limit == json.end() || !limit->is_number_unsigned()) {
        fail(name, line_number, "a snapshot record needs an unsigned \"limit\"");
      }
      record.limit = limit->get<std::size_t>();
    }
    const std::size_t payload_start = data_at + kDataKey.size();
    record.payload = std::string(line.substr(payload_start, line.size() - payload_start - 1));
    if (record.payload.empty()) fail(name, line_number, "\"data\" is empty");
    fixture.records.push_back(std::move(record));
  }

  if (!have_meta) fail(name, line_number, "the file has no meta line");
  return fixture;
}

Fixture load_fixture(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw FixtureError("cannot open fixture file: " + path.string());
  std::ostringstream text;
  text << file.rdbuf();
  return parse_fixture(text.str(), path.string());
}

FixtureWriter::FixtureWriter(const std::filesystem::path& path, const FixtureMeta& meta)
    : file_(path, std::ios::binary | std::ios::trunc), path_(path.string()) {
  if (!file_) throw FixtureError("cannot create fixture file: " + path_);
  Json head = {
      {"kind", "meta"},        {"format", kFixtureFormat},    {"exchange", meta.exchange},
      {"symbol", meta.symbol}, {"synthetic", meta.synthetic}, {"description", meta.description}};
  file_ << head.dump() << '\n';
  file_.flush();
  if (!file_) throw FixtureError("cannot write fixture file: " + path_);
}

void FixtureWriter::write_stream(Timestamp received_at, std::string_view payload) {
  write_line("{\"kind\":\"stream\",\"t\":" + std::to_string(received_at.micros), payload);
}

void FixtureWriter::write_snapshot(Timestamp received_at, std::size_t limit,
                                   std::string_view payload) {
  write_line("{\"kind\":\"snapshot\",\"t\":" + std::to_string(received_at.micros) +
                 ",\"limit\":" + std::to_string(limit),
             payload);
}

void FixtureWriter::write_line(const std::string& head, std::string_view payload) {
  if (payload.empty() || payload.find_first_of("\r\n") != std::string_view::npos) {
    throw FixtureError("a fixture payload must be one non-empty line: " + path_);
  }
  file_ << head << kDataKey << payload << "}\n";
  file_.flush();
  if (!file_) throw FixtureError("cannot write fixture file: " + path_);
  ++records_;
}

}  // namespace fauxchange::feed
