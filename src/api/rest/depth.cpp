#include "api/rest/depth.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace fauxchange::api::rest {

namespace {

// The value of one hexadecimal digit, or -1.
constexpr int hex_value(char c) noexcept {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

constexpr bool is_ascii_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

// Prices and quantities are digits and one point, so they need no JSON escape.
void append_levels(std::string& out, const std::vector<engine::PriceLevel>& levels) {
  out += '[';
  bool first = true;
  for (const engine::PriceLevel& level : levels) {
    if (!first) out += ',';
    first = false;
    out += "[\"";
    out += level.price.to_string();
    out += "\",\"";
    out += level.quantity.to_string();
    out += "\"]";
  }
  out += ']';
}

}  // namespace

std::string percent_decode(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '%' && i + 2 < text.size()) {
      const int high = hex_value(text[i + 1]);
      const int low = hex_value(text[i + 2]);
      if (high >= 0 && low >= 0) {
        out.push_back(static_cast<char>(high * 16 + low));
        i += 2;
        continue;
      }
    }
    out.push_back(text[i]);
  }
  return out;
}

std::vector<QueryParameter> parse_query(std::string_view request_target) {
  std::vector<QueryParameter> parameters;

  const std::size_t question_mark = request_target.find('?');
  if (question_mark == std::string_view::npos) return parameters;
  std::string_view rest = request_target.substr(question_mark + 1);

  while (!rest.empty()) {
    const std::size_t ampersand = rest.find('&');
    const std::string_view piece = rest.substr(0, ampersand);
    rest = ampersand == std::string_view::npos ? std::string_view{} : rest.substr(ampersand + 1);
    if (piece.empty()) continue;

    const std::size_t equals = piece.find('=');
    const std::string_view name = piece.substr(0, equals);
    const std::string_view value =
        equals == std::string_view::npos ? std::string_view{} : piece.substr(equals + 1);
    parameters.push_back(QueryParameter{percent_decode(name), percent_decode(value)});
  }
  return parameters;
}

LimitParse parse_limit(std::string_view text) noexcept {
  if (text.empty()) return LimitParse{LimitStatus::Empty, 0};
  if (!std::all_of(text.begin(), text.end(), is_ascii_digit)) {
    return LimitParse{LimitStatus::Invalid, 0};
  }

  // UNVERIFIED (U-18): the digits are read in base ten. Leading zeros do not change the
  // value, and nothing but zeros is zero.
  const std::size_t first_significant = text.find_first_not_of('0');
  if (first_significant == std::string_view::npos) return LimitParse{LimitStatus::Invalid, 0};
  const std::string_view digits = text.substr(first_significant);

  // 7500 has four digits, so more than four is above the maximum whatever they are. This is
  // what keeps a value of any length from being read into an integer.
  if (digits.size() > 4) return LimitParse{LimitStatus::Ok, kDepthMaxLimit};

  std::size_t value = 0;
  for (const char digit : digits)
    value = value * 10 + static_cast<std::size_t>(digit - '0');
  return LimitParse{LimitStatus::Ok, std::min(value, kDepthMaxLimit)};
}

std::string depth_body(const engine::DepthSnapshot& snapshot, std::uint64_t last_update_id) {
  // nlohmann::json would sort the members by name and put `asks` first, so the text is
  // written directly. A level is about forty bytes.
  std::string body;
  body.reserve(64 + 40 * (snapshot.bids.size() + snapshot.asks.size()));
  body += "{\"lastUpdateId\":";
  body += std::to_string(last_update_id);
  body += ",\"bids\":";
  append_levels(body, snapshot.bids);
  body += ",\"asks\":";
  append_levels(body, snapshot.asks);
  body += '}';
  return body;
}

std::string error_body(int code, std::string_view message) {
  // ordered_json keeps the members in the order they are added: `code`, then `msg`.
  nlohmann::ordered_json body;
  body["code"] = code;
  body["msg"] = message;
  return body.dump();
}

}  // namespace fauxchange::api::rest
