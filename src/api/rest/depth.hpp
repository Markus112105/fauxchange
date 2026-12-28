#pragma once

// The pure parts of GET /api/v3/depth: reading the query string, the rule for `limit`, and
// the two response bodies. No sockets, no book, no state. The handler that puts them together
// is Router::depth.
//
// Source for the endpoint: Binance's rest-api.md, "Order book", read on 2026-12-27 at commit
// 0bdd70b. What the docs settle and what they leave open is recorded in
// tickets/0001-depth/design.md, sections 1.3 and 10; every open point is marked UNVERIFIED
// below with its number there and listed in docs/COMPATIBILITY.md, "Unverified".

#include "engine/types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fauxchange::api::rest {

/// The `limit` used when the request sends none. Documented: "Default: 100; Maximum: 7500."
inline constexpr std::size_t kDepthDefaultLimit = 100;
/// The largest `limit`. Documented: "If limit > 7500, only 7500 entries will be returned."
inline constexpr std::size_t kDepthMaxLimit = 7500;

/// One `name=value` piece of a query string, percent-decoded.
struct QueryParameter {
  std::string name;
  std::string value;

  friend bool operator==(const QueryParameter&, const QueryParameter&) = default;
};

/// Turns `%` followed by two hexadecimal digits, in either case, into that byte. A `%` not
/// followed by two hexadecimal digits stays as it is. A `+` stays a `+`.
[[nodiscard]] std::string percent_decode(std::string_view text);

/// Reads the query string of a request target, in the order the pieces were sent.
///
/// The query string is what follows the first `?`; without one it is empty. It is split at
/// every `&`, and empty pieces are dropped. In a piece, the name is the text before the first
/// `=` and the value the text after it; a piece without `=` is a name with an empty value.
/// The split comes first, then the name and the value are percent-decoded.
///
/// UNVERIFIED (U-14): Binance's docs say only that parameters of a GET request are sent as a
/// query string, in any order. How it is decoded is fauxchange's rule.
[[nodiscard]] std::vector<QueryParameter> parse_query(std::string_view request_target);

enum class LimitStatus {
  Ok,       // use `value`
  Empty,    // the parameter was sent with no value
  Invalid,  // not a string of ASCII digits, or the value is zero
};

struct LimitParse {
  LimitStatus status = LimitStatus::Ok;
  /// From 1 to kDepthMaxLimit when status is Ok. Zero otherwise.
  std::size_t value = 0;

  friend bool operator==(const LimitParse&, const LimitParse&) = default;
};

/// The value of a `limit` parameter that was sent. One or more ASCII digits; leading zeros do
/// not change the value. 1 to 7500 is used as it is. Anything larger, however many digits it
/// has, is answered as 7500. The text is never converted through a type that can overflow.
///
/// UNVERIFIED (U-4): 1 as the smallest `limit`. The docs' weight table begins at 1; no
/// sentence states a minimum.
/// UNVERIFIED (U-5): a value too large for an integer type is treated like any other value
/// above 7500. The docs' sentence about values above 7500 names no upper end, and they also
/// define -1018 PARAM_OVERFLOW without saying which request returns it.
/// UNVERIFIED (U-18): a `limit` written with leading zeros is read in base ten, so the zeros
/// do not change the value: `007` is 7, `0100` is 100, and `00` is zero. The docs give the
/// type of `limit` as INT; the sections read for this ticket say nothing about the written
/// form of an INT parameter.
[[nodiscard]] LimitParse parse_limit(std::string_view text) noexcept;

/// The body of a 200 response: compact JSON with the members `lastUpdateId`, `bids`, `asks`,
/// in that order. Each level is `["<price>","<quantity>"]`, written in the order the snapshot
/// holds them. Nothing is sorted, cut, summed, dropped or added here.
///
/// UNVERIFIED (U-1): that the body has no member besides these three. The docs' example
/// shows these three.
/// UNVERIFIED (U-2): exactly eight digits after the point. The docs' examples of this
/// endpoint show eight; no rule is stated.
/// UNVERIFIED (U-16): `lastUpdateId` as a JSON integer of up to 2^53 - 1. The docs show bare
/// numbers and give no type or range.
[[nodiscard]] std::string depth_body(const engine::DepthSnapshot& snapshot,
                                     std::uint64_t last_update_id);

/// The body of an error response: compact JSON with the members `code` and `msg`, in that
/// order, and no other.
///
/// UNVERIFIED (U-12): that an error body of this endpoint has no member besides these two.
/// They are what the docs' sample error shows.
[[nodiscard]] std::string error_body(int code, std::string_view message);

}  // namespace fauxchange::api::rest
