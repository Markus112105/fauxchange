#pragma once

// Helpers shared by the engine specification tests: short builders for orders and expected
// events, and Catch2 printers so a failed comparison shows both event lists in full.

#include "engine/events.hpp"
#include "engine/order_book.hpp"  // IWYU pragma: export
#include "engine/types.hpp"
#include "support/printers.hpp"  // IWYU pragma: export

#include <catch2/catch_tostring.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace fauxchange::engine::testing {

using Events = std::vector<Event>;

inline Price px(std::string_view text) {
  const auto parsed = Price::parse(text);
  if (!parsed) throw std::invalid_argument("bad price literal in test: " + std::string(text));
  return *parsed;
}

inline Quantity qty(std::string_view text) {
  const auto parsed = Quantity::parse(text);
  if (!parsed) throw std::invalid_argument("bad quantity literal in test: " + std::string(text));
  return *parsed;
}

// Every test order belongs to its own account (account == order id). No two orders in these
// tests share an owner, so the tests hold whatever self-trade rule Phase 1 chooses.
inline Order limit(OrderId id, Side side, std::string_view price, std::string_view quantity,
                   TimeInForce time_in_force = TimeInForce::GTC) {
  return Order{.id = id,
               .account = static_cast<AccountId>(id),
               .side = side,
               .type = OrderType::Limit,
               .time_in_force = time_in_force,
               .price = px(price),
               .quantity = qty(quantity)};
}

inline Order market(OrderId id, Side side, std::string_view quantity) {
  return Order{.id = id,
               .account = static_cast<AccountId>(id),
               .side = side,
               .type = OrderType::Market,
               .time_in_force = TimeInForce::GTC,
               .price = Price{},
               .quantity = qty(quantity)};
}

// Expected-event builders.

inline Event accepted(OrderId id) {
  return OrderAccepted{id};
}

inline Event trade(OrderId maker, OrderId taker, std::string_view price, std::string_view quantity,
                   Side taker_side) {
  return Trade{.maker_order_id = maker,
               .taker_order_id = taker,
               .price = px(price),
               .quantity = qty(quantity),
               .taker_side = taker_side};
}

inline Event canceled(OrderId id, std::string_view remaining, CancelReason reason) {
  return OrderCanceled{.order_id = id, .remaining = qty(remaining), .reason = reason};
}

inline Event cancel_rejected(OrderId id) {
  return CancelRejected{.order_id = id, .reason = CancelRejectReason::UnknownOrder};
}

inline PriceLevel level(std::string_view price, std::string_view quantity) {
  return PriceLevel{.price = px(price), .quantity = qty(quantity)};
}

inline std::string to_string(Side side) {
  return side == Side::Buy ? "Buy" : "Sell";
}

inline std::string to_string(CancelReason reason) {
  switch (reason) {
    case CancelReason::UserRequested:
      return "UserRequested";
    case CancelReason::ImmediateOrCancel:
      return "ImmediateOrCancel";
    case CancelReason::FillOrKill:
      return "FillOrKill";
    case CancelReason::InsufficientLiquidity:
      return "InsufficientLiquidity";
  }
  return "?";
}

inline std::string to_string(RejectReason reason) {
  switch (reason) {
    case RejectReason::DuplicateOrderId:
      return "DuplicateOrderId";
    case RejectReason::InvalidQuantity:
      return "InvalidQuantity";
    case RejectReason::InvalidPrice:
      return "InvalidPrice";
  }
  return "?";
}

inline std::string to_string(const PriceLevel& level) {
  return level.quantity.to_string() + " @ " + level.price.to_string();
}

struct EventPrinter {
  std::string operator()(const OrderAccepted& e) const {
    return "Accepted{order " + std::to_string(e.order_id) + "}";
  }
  std::string operator()(const OrderRejected& e) const {
    return "Rejected{order " + std::to_string(e.order_id) + ", " + to_string(e.reason) + "}";
  }
  std::string operator()(const Trade& e) const {
    return "Trade{maker " + std::to_string(e.maker_order_id) + ", taker " +
           std::to_string(e.taker_order_id) + ", " + e.quantity.to_string() + " @ " +
           e.price.to_string() + ", taker " + to_string(e.taker_side) + "}";
  }
  std::string operator()(const OrderCanceled& e) const {
    return "Canceled{order " + std::to_string(e.order_id) + ", remaining " +
           e.remaining.to_string() + ", " + to_string(e.reason) + "}";
  }
  std::string operator()(const CancelRejected& e) const {
    return "CancelRejected{order " + std::to_string(e.order_id) + ", UnknownOrder}";
  }
};

}  // namespace fauxchange::engine::testing

namespace Catch {

template <>
struct StringMaker<fauxchange::engine::Event> {
  static std::string convert(const fauxchange::engine::Event& event) {
    return std::visit(fauxchange::engine::testing::EventPrinter{}, event);
  }
};

template <>
struct StringMaker<fauxchange::engine::PriceLevel> {
  static std::string convert(const fauxchange::engine::PriceLevel& level) {
    return fauxchange::engine::testing::to_string(level);
  }
};

template <>
struct StringMaker<std::optional<fauxchange::engine::PriceLevel>> {
  static std::string convert(const std::optional<fauxchange::engine::PriceLevel>& level) {
    return level ? fauxchange::engine::testing::to_string(*level) : "(none)";
  }
};

template <>
struct StringMaker<fauxchange::engine::DepthSnapshot> {
  static std::string convert(const fauxchange::engine::DepthSnapshot& depth) {
    std::string out = "bids[";
    for (const auto& level : depth.bids)
      out += " " + fauxchange::engine::testing::to_string(level);
    out += " ] asks[";
    for (const auto& level : depth.asks)
      out += " " + fauxchange::engine::testing::to_string(level);
    return out + " ]";
  }
};

}  // namespace Catch
