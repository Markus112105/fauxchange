#include "api/seed_orders.hpp"

namespace fauxchange::api {

namespace {

// Every draw is taken modulo this, so a side of at most 10000 levels never repeats one.
constexpr std::uint64_t kDrawRange = 10'000;

}  // namespace

SeedSymbolValues seed_symbol_values(std::uint64_t seed, std::size_t symbol_index) noexcept {
  // 1009 * i is reduced before it is multiplied: the result modulo 10000 is the same, and no
  // position, however large, can overflow.
  const std::uint64_t i = static_cast<std::uint64_t>(symbol_index) % kDrawRange;

  SeedSymbolValues values;
  values.c = (7 * seed + 1009 * i) % kDrawRange;
  values.pb = 1'000'000 + seed;
  values.g = 1 + values.c % 20;
  values.pa = values.pb + values.g;
  values.nb = symbol_index == 0 ? 7700 : 40;
  values.na = symbol_index == 0 ? 7600 : 25;
  return values;
}

SeedLevel seed_bid_level(const SeedSymbolValues& values, std::size_t k) noexcept {
  const auto index = static_cast<std::uint64_t>(k);
  const std::uint64_t v = (values.c + 7919 * index) % kDrawRange;
  return SeedLevel{
      .draw = v, .price_ticks = values.pb - 3 * index - v % 3, .quantity_steps = v + 1};
}

SeedLevel seed_ask_level(const SeedSymbolValues& values, std::size_t k) noexcept {
  const auto index = static_cast<std::uint64_t>(k);
  const std::uint64_t w = (values.c + 5000 + 3571 * index) % kDrawRange;
  return SeedLevel{
      .draw = w, .price_ticks = values.pa + 3 * index + w % 3, .quantity_steps = w + 1};
}

std::vector<engine::Order> seed_orders(std::uint64_t seed, std::size_t symbol_index,
                                       Price tick_size, Quantity step_size) {
  const SeedSymbolValues values = seed_symbol_values(seed, symbol_index);
  const auto tick = static_cast<std::uint64_t>(tick_size.raw());
  const auto step = static_cast<std::uint64_t>(step_size.raw());

  std::vector<engine::Order> orders;
  orders.reserve(values.nb + values.na);

  // Orders are numbered 1, 2, ... in the sequence they are added, separately for each book.
  // Every order has an account of its own (the owner's decision: design, section 9, OQ-3).
  engine::OrderId n = 0;
  const auto append = [&](engine::Side side, const SeedLevel& level) {
    ++n;
    orders.push_back(engine::Order{
        .id = n,
        .account = static_cast<engine::AccountId>(n),
        .side = side,
        .type = engine::OrderType::Limit,
        .time_in_force = engine::TimeInForce::GTC,
        .price = Price::from_raw(static_cast<std::int64_t>(level.price_ticks * tick)),
        .quantity = Quantity::from_raw(static_cast<std::int64_t>(level.quantity_steps * step))});
  };

  for (std::size_t k = 0; k < values.nb; ++k)
    append(engine::Side::Buy, seed_bid_level(values, k));
  for (std::size_t k = 0; k < values.na; ++k)
    append(engine::Side::Sell, seed_ask_level(values, k));
  return orders;
}

}  // namespace fauxchange::api
