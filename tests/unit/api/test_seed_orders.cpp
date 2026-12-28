// The seed orders of GET /api/v3/depth: the generating procedure of
// tickets/0001-depth/design.md, section 6.4, checked against every level that section 6.5
// writes out, and against the properties of section 6.6.
//
// Every expected value in this file is copied from the design. None was taken from the
// implementation. Nothing here calls a method of OrderBook: seed_orders() only builds the list
// of orders, and the event lists handed to is_accepted_alone() are literals.

#include "api/books.hpp"
#include "api/seed_orders.hpp"
#include "common/fixed_point.hpp"
#include "engine/events.hpp"
#include "engine/types.hpp"
#include "support/printers.hpp"  // IWYU pragma: keep

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

using fauxchange::Price;
using fauxchange::Quantity;
using fauxchange::api::is_accepted_alone;
using fauxchange::api::seed_ask_level;
using fauxchange::api::seed_bid_level;
using fauxchange::api::seed_orders;
using fauxchange::api::seed_symbol_values;
using fauxchange::api::SeedLevel;
using fauxchange::api::SeedSymbolValues;
namespace engine = fauxchange::engine;

namespace {

// The two symbols of section 6.2, in raw units of 1e-8.
constexpr std::int64_t kTick = 1'000'000;  // "0.01", both symbols
constexpr std::int64_t kBtcStep = 1'000;   // "0.00001", BTCUSDT
constexpr std::int64_t kEthStep = 10'000;  // "0.0001", ETHUSDT
constexpr std::uint64_t kSeedA = 42;
constexpr std::uint64_t kSeedB = 271828;

// One row of a table in section 6.5: k; v or w; price_ticks; quantity_steps; then the two
// strings as a response carries them.
struct Row {
  std::size_t k;
  std::uint64_t draw;
  std::uint64_t price_ticks;
  std::uint64_t quantity_steps;
  const char* price;
  const char* quantity;
};

// 6.5.2, bids: 17 rows
const std::vector<Row> kInputA_Btcusdt_Bids{
    {0, 294, 1000042, 295, "10000.42000000", "0.00295000"},
    {1, 8213, 1000037, 8214, "10000.37000000", "0.08214000"},
    {2, 6132, 1000036, 6133, "10000.36000000", "0.06133000"},
    {3, 4051, 1000032, 4052, "10000.32000000", "0.04052000"},
    {4, 1970, 1000028, 1971, "10000.28000000", "0.01971000"},
    {5, 9889, 1000026, 9890, "10000.26000000", "0.09890000"},
    {6, 7808, 1000022, 7809, "10000.22000000", "0.07809000"},
    {7, 5727, 1000021, 5728, "10000.21000000", "0.05728000"},
    {8, 3646, 1000017, 3647, "10000.17000000", "0.03647000"},
    {9, 1565, 1000013, 1566, "10000.13000000", "0.01566000"},
    {99, 4275, 999745, 4276, "9997.45000000", "0.04276000"},
    {100, 2194, 999741, 2195, "9997.41000000", "0.02195000"},
    {4999, 7375, 985044, 7376, "9850.44000000", "0.07376000"},
    {5000, 5294, 985040, 5295, "9850.40000000", "0.05295000"},
    {7499, 4875, 977545, 4876, "9775.45000000", "0.04876000"},
    {7500, 2794, 977541, 2795, "9775.41000000", "0.02795000"},
    {7699, 8675, 976943, 8676, "9769.43000000", "0.08676000"},
};

// 6.5.2, asks: 17 rows
const std::vector<Row> kInputA_Btcusdt_Asks{
    {0, 5294, 1000059, 5295, "10000.59000000", "0.05295000"},
    {1, 8865, 1000060, 8866, "10000.60000000", "0.08866000"},
    {2, 2436, 1000063, 2437, "10000.63000000", "0.02437000"},
    {3, 6007, 1000067, 6008, "10000.67000000", "0.06008000"},
    {4, 9578, 1000071, 9579, "10000.71000000", "0.09579000"},
    {5, 3149, 1000074, 3150, "10000.74000000", "0.03150000"},
    {6, 6720, 1000075, 6721, "10000.75000000", "0.06721000"},
    {7, 291, 1000078, 292, "10000.78000000", "0.00292000"},
    {8, 3862, 1000082, 3863, "10000.82000000", "0.03863000"},
    {9, 7433, 1000086, 7434, "10000.86000000", "0.07434000"},
    {99, 8823, 1000354, 8824, "10003.54000000", "0.08824000"},
    {100, 2394, 1000357, 2395, "10003.57000000", "0.02395000"},
    {4999, 6723, 1015054, 6724, "10150.54000000", "0.06724000"},
    {5000, 294, 1015057, 295, "10150.57000000", "0.00295000"},
    {7499, 4223, 1022556, 4224, "10225.56000000", "0.04224000"},
    {7500, 7794, 1022557, 7795, "10225.57000000", "0.07795000"},
    {7599, 1323, 1022854, 1324, "10228.54000000", "0.01324000"},
};

// 6.5.3, bids: 40 rows
const std::vector<Row> kInputA_Ethusdt_Bids{
    {0, 1303, 1000041, 1304, "10000.41000000", "0.13040000"},
    {1, 9222, 1000039, 9223, "10000.39000000", "0.92230000"},
    {2, 7141, 1000035, 7142, "10000.35000000", "0.71420000"},
    {3, 5060, 1000031, 5061, "10000.31000000", "0.50610000"},
    {4, 2979, 1000030, 2980, "10000.30000000", "0.29800000"},
    {5, 898, 1000026, 899, "10000.26000000", "0.08990000"},
    {6, 8817, 1000024, 8818, "10000.24000000", "0.88180000"},
    {7, 6736, 1000020, 6737, "10000.20000000", "0.67370000"},
    {8, 4655, 1000016, 4656, "10000.16000000", "0.46560000"},
    {9, 2574, 1000015, 2575, "10000.15000000", "0.25750000"},
    {10, 493, 1000011, 494, "10000.11000000", "0.04940000"},
    {11, 8412, 1000009, 8413, "10000.09000000", "0.84130000"},
    {12, 6331, 1000005, 6332, "10000.05000000", "0.63320000"},
    {13, 4250, 1000001, 4251, "10000.01000000", "0.42510000"},
    {14, 2169, 1000000, 2170, "10000.00000000", "0.21700000"},
    {15, 88, 999996, 89, "9999.96000000", "0.00890000"},
    {16, 8007, 999994, 8008, "9999.94000000", "0.80080000"},
    {17, 5926, 999990, 5927, "9999.90000000", "0.59270000"},
    {18, 3845, 999986, 3846, "9999.86000000", "0.38460000"},
    {19, 1764, 999985, 1765, "9999.85000000", "0.17650000"},
    {20, 9683, 999980, 9684, "9999.80000000", "0.96840000"},
    {21, 7602, 999979, 7603, "9999.79000000", "0.76030000"},
    {22, 5521, 999975, 5522, "9999.75000000", "0.55220000"},
    {23, 3440, 999971, 3441, "9999.71000000", "0.34410000"},
    {24, 1359, 999970, 1360, "9999.70000000", "0.13600000"},
    {25, 9278, 999965, 9279, "9999.65000000", "0.92790000"},
    {26, 7197, 999964, 7198, "9999.64000000", "0.71980000"},
    {27, 5116, 999960, 5117, "9999.60000000", "0.51170000"},
    {28, 3035, 999956, 3036, "9999.56000000", "0.30360000"},
    {29, 954, 999955, 955, "9999.55000000", "0.09550000"},
    {30, 8873, 999950, 8874, "9999.50000000", "0.88740000"},
    {31, 6792, 999949, 6793, "9999.49000000", "0.67930000"},
    {32, 4711, 999945, 4712, "9999.45000000", "0.47120000"},
    {33, 2630, 999941, 2631, "9999.41000000", "0.26310000"},
    {34, 549, 999940, 550, "9999.40000000", "0.05500000"},
    {35, 8468, 999935, 8469, "9999.35000000", "0.84690000"},
    {36, 6387, 999934, 6388, "9999.34000000", "0.63880000"},
    {37, 4306, 999930, 4307, "9999.30000000", "0.43070000"},
    {38, 2225, 999926, 2226, "9999.26000000", "0.22260000"},
    {39, 144, 999925, 145, "9999.25000000", "0.01450000"},
};

// 6.5.3, asks: 25 rows
const std::vector<Row> kInputA_Ethusdt_Asks{
    {0, 6303, 1000046, 6304, "10000.46000000", "0.63040000"},
    {1, 9874, 1000050, 9875, "10000.50000000", "0.98750000"},
    {2, 3445, 1000053, 3446, "10000.53000000", "0.34460000"},
    {3, 7016, 1000057, 7017, "10000.57000000", "0.70170000"},
    {4, 587, 1000060, 588, "10000.60000000", "0.05880000"},
    {5, 4158, 1000061, 4159, "10000.61000000", "0.41590000"},
    {6, 7729, 1000065, 7730, "10000.65000000", "0.77300000"},
    {7, 1300, 1000068, 1301, "10000.68000000", "0.13010000"},
    {8, 4871, 1000072, 4872, "10000.72000000", "0.48720000"},
    {9, 8442, 1000073, 8443, "10000.73000000", "0.84430000"},
    {10, 2013, 1000076, 2014, "10000.76000000", "0.20140000"},
    {11, 5584, 1000080, 5585, "10000.80000000", "0.55850000"},
    {12, 9155, 1000084, 9156, "10000.84000000", "0.91560000"},
    {13, 2726, 1000087, 2727, "10000.87000000", "0.27270000"},
    {14, 6297, 1000088, 6298, "10000.88000000", "0.62980000"},
    {15, 9868, 1000092, 9869, "10000.92000000", "0.98690000"},
    {16, 3439, 1000095, 3440, "10000.95000000", "0.34400000"},
    {17, 7010, 1000099, 7011, "10000.99000000", "0.70110000"},
    {18, 581, 1000102, 582, "10001.02000000", "0.05820000"},
    {19, 4152, 1000103, 4153, "10001.03000000", "0.41530000"},
    {20, 7723, 1000107, 7724, "10001.07000000", "0.77240000"},
    {21, 1294, 1000110, 1295, "10001.10000000", "0.12950000"},
    {22, 4865, 1000114, 4866, "10001.14000000", "0.48660000"},
    {23, 8436, 1000115, 8437, "10001.15000000", "0.84370000"},
    {24, 2007, 1000118, 2008, "10001.18000000", "0.20080000"},
};

// 6.5.4, bids: 8 rows
const std::vector<Row> kInputB_Btcusdt_Bids{
    {0, 2796, 1271828, 2797, "12718.28000000", "0.02797000"},
    {1, 715, 1271824, 716, "12718.24000000", "0.00716000"},
    {2, 8634, 1271822, 8635, "12718.22000000", "0.08635000"},
    {3, 6553, 1271818, 6554, "12718.18000000", "0.06554000"},
    {4, 4472, 1271814, 4473, "12718.14000000", "0.04473000"},
    {7499, 7377, 1249331, 7378, "12493.31000000", "0.07378000"},
    {7500, 5296, 1249327, 5297, "12493.27000000", "0.05297000"},
    {7699, 1177, 1248730, 1178, "12487.30000000", "0.01178000"},
};

// 6.5.4, asks: 8 rows
const std::vector<Row> kInputB_Btcusdt_Asks{
    {0, 7796, 1271847, 7797, "12718.47000000", "0.07797000"},
    {1, 1367, 1271850, 1368, "12718.50000000", "0.01368000"},
    {2, 4938, 1271851, 4939, "12718.51000000", "0.04939000"},
    {3, 8509, 1271855, 8510, "12718.55000000", "0.08510000"},
    {4, 2080, 1271858, 2081, "12718.58000000", "0.02081000"},
    {7499, 6725, 1294344, 6726, "12943.44000000", "0.06726000"},
    {7500, 296, 1294347, 297, "12943.47000000", "0.00297000"},
    {7599, 3825, 1294642, 3826, "12946.42000000", "0.03826000"},
};

// 6.5.5, bids: 4 rows
const std::vector<Row> kInputB_Ethusdt_Bids{
    {0, 3805, 1271827, 3806, "12718.27000000", "0.38060000"},
    {1, 1724, 1271823, 1725, "12718.23000000", "0.17250000"},
    {2, 9643, 1271821, 9644, "12718.21000000", "0.96440000"},
    {39, 2646, 1271711, 2647, "12717.11000000", "0.26470000"},
};

// 6.5.5, asks: 4 rows
const std::vector<Row> kInputB_Ethusdt_Asks{
    {0, 8805, 1271834, 8806, "12718.34000000", "0.88060000"},
    {1, 2376, 1271837, 2377, "12718.37000000", "0.23770000"},
    {2, 5947, 1271841, 5948, "12718.41000000", "0.59480000"},
    {24, 4509, 1271906, 4510, "12719.06000000", "0.45100000"},
};

enum class BookSide { Bids, Asks };

// Checks the rows of one table against the level functions and against the orders that
// seed_orders() builds for the same symbol.
void check_rows(std::uint64_t seed, std::size_t symbol_index, std::int64_t tick, std::int64_t step,
                BookSide side, const std::vector<Row>& rows) {
  const SeedSymbolValues values = seed_symbol_values(seed, symbol_index);
  const std::vector<engine::Order> orders =
      seed_orders(seed, symbol_index, Price::from_raw(tick), Quantity::from_raw(step));
  REQUIRE(orders.size() == values.nb + values.na);

  for (const Row& row : rows) {
    CAPTURE(seed, symbol_index, side == BookSide::Bids ? "bids" : "asks", row.k);
    REQUIRE(row.k < (side == BookSide::Bids ? values.nb : values.na));

    const SeedLevel level =
        side == BookSide::Bids ? seed_bid_level(values, row.k) : seed_ask_level(values, row.k);
    CHECK(level.draw == row.draw);
    CHECK(level.price_ticks == row.price_ticks);
    CHECK(level.quantity_steps == row.quantity_steps);

    // The asks follow the bids in the list of orders.
    const engine::Order& order = orders[side == BookSide::Bids ? row.k : values.nb + row.k];
    CHECK(order.side == (side == BookSide::Bids ? engine::Side::Buy : engine::Side::Sell));
    CHECK(order.price.to_string() == row.price);
    CHECK(order.quantity.to_string() == row.quantity);
  }
}

// The orders of one side, as (price, quantity) in raw units, best level first.
struct RawLevel {
  std::int64_t price;
  std::int64_t quantity;
};

std::vector<RawLevel> side_of(const std::vector<engine::Order>& orders, engine::Side side) {
  std::vector<RawLevel> levels;
  for (const engine::Order& order : orders) {
    if (order.side == side) levels.push_back(RawLevel{order.price.raw(), order.quantity.raw()});
  }
  return levels;
}

}  // namespace

TEST_CASE("seed orders: the per-symbol values of design 6.5.1", "[depth][seed]") {
  // The columns T and Z: the tick and step sizes of section 6.2 in raw units.
  CHECK(Price::parse("0.01")->raw() == kTick);
  CHECK(Quantity::parse("0.00001")->raw() == kBtcStep);
  CHECK(Quantity::parse("0.0001")->raw() == kEthStep);

  // Input, symbol, i:                    c, PB, G, PA, NB, NA
  CHECK(seed_symbol_values(kSeedA, 0) == SeedSymbolValues{294, 1000042, 15, 1000057, 7700, 7600});
  CHECK(seed_symbol_values(kSeedA, 1) == SeedSymbolValues{1303, 1000042, 4, 1000046, 40, 25});
  CHECK(seed_symbol_values(kSeedB, 0) == SeedSymbolValues{2796, 1271828, 17, 1271845, 7700, 7600});
  CHECK(seed_symbol_values(kSeedB, 1) == SeedSymbolValues{3805, 1271828, 6, 1271834, 40, 25});
}

TEST_CASE("seed orders: input A, BTCUSDT, every level written out in design 6.5.2",
          "[depth][seed]") {
  check_rows(kSeedA, 0, kTick, kBtcStep, BookSide::Bids, kInputA_Btcusdt_Bids);
  check_rows(kSeedA, 0, kTick, kBtcStep, BookSide::Asks, kInputA_Btcusdt_Asks);
  CHECK(kInputA_Btcusdt_Bids.size() == 17);
  CHECK(kInputA_Btcusdt_Asks.size() == 17);
}

TEST_CASE("seed orders: input A, ETHUSDT, the whole book of design 6.5.3", "[depth][seed]") {
  check_rows(kSeedA, 1, kTick, kEthStep, BookSide::Bids, kInputA_Ethusdt_Bids);
  check_rows(kSeedA, 1, kTick, kEthStep, BookSide::Asks, kInputA_Ethusdt_Asks);

  // The table is the whole book: every level of each side, in order.
  REQUIRE(kInputA_Ethusdt_Bids.size() == 40);
  REQUIRE(kInputA_Ethusdt_Asks.size() == 25);
  for (std::size_t k = 0; k < 40; ++k)
    CHECK(kInputA_Ethusdt_Bids[k].k == k);
  for (std::size_t k = 0; k < 25; ++k)
    CHECK(kInputA_Ethusdt_Asks[k].k == k);
  CHECK(seed_orders(kSeedA, 1, Price::from_raw(kTick), Quantity::from_raw(kEthStep)).size() == 65);
}

TEST_CASE("seed orders: input B, BTCUSDT, every level written out in design 6.5.4",
          "[depth][seed]") {
  check_rows(kSeedB, 0, kTick, kBtcStep, BookSide::Bids, kInputB_Btcusdt_Bids);
  check_rows(kSeedB, 0, kTick, kBtcStep, BookSide::Asks, kInputB_Btcusdt_Asks);
  CHECK(kInputB_Btcusdt_Bids.size() == 8);
  CHECK(kInputB_Btcusdt_Asks.size() == 8);
}

TEST_CASE("seed orders: input B, ETHUSDT, every level written out in design 6.5.5",
          "[depth][seed]") {
  check_rows(kSeedB, 1, kTick, kEthStep, BookSide::Bids, kInputB_Ethusdt_Bids);
  check_rows(kSeedB, 1, kTick, kEthStep, BookSide::Asks, kInputB_Ethusdt_Asks);
  CHECK(kInputB_Ethusdt_Bids.size() == 4);
  CHECK(kInputB_Ethusdt_Asks.size() == 4);
}

TEST_CASE("seed orders: the first symbol gets the deep book, every later one the small book",
          "[depth][seed]") {
  const Price tick = Price::from_raw(kTick);
  const Quantity step = Quantity::from_raw(kBtcStep);

  for (const std::uint64_t seed : {std::uint64_t{0}, kSeedA, kSeedB, std::uint64_t{999'999}}) {
    CAPTURE(seed);
    // Position 0: 7700 bids and 7600 asks, more than the largest limit of 7500 on each side
    // and a different number on the two sides.
    const std::vector<engine::Order> first = seed_orders(seed, 0, tick, step);
    CHECK(side_of(first, engine::Side::Buy).size() == 7700);
    CHECK(side_of(first, engine::Side::Sell).size() == 7600);

    // Every later position: 40 bids and 25 asks, fewer than the default limit of 100.
    for (const std::size_t position : {std::size_t{1}, std::size_t{2}, std::size_t{17}}) {
      CAPTURE(position);
      const std::vector<engine::Order> later = seed_orders(seed, position, tick, step);
      CHECK(side_of(later, engine::Side::Buy).size() == 40);
      CHECK(side_of(later, engine::Side::Sell).size() == 25);
    }
  }
}

TEST_CASE("seed orders: numbered from 1, bids first, each a GTC limit order of its own account",
          "[depth][seed]") {
  for (const std::size_t position : {std::size_t{0}, std::size_t{1}}) {
    CAPTURE(position);
    const SeedSymbolValues values = seed_symbol_values(kSeedA, position);
    const std::vector<engine::Order> orders =
        seed_orders(kSeedA, position, Price::from_raw(kTick), Quantity::from_raw(kBtcStep));
    REQUIRE(orders.size() == values.nb + values.na);

    std::size_t wrong = 0;
    for (std::size_t index = 0; index < orders.size(); ++index) {
      const engine::Order& order = orders[index];
      const std::uint64_t n = index + 1;
      const bool as_specified =
          order.id == n && order.account == n &&
          order.side == (index < values.nb ? engine::Side::Buy : engine::Side::Sell) &&
          order.type == engine::OrderType::Limit && order.time_in_force == engine::TimeInForce::GTC;
      if (!as_specified) {
        ++wrong;
        UNSCOPED_INFO("order number " << n << " is not as design 6.4 gives it");
      }
    }
    CHECK(wrong == 0);

    // Spot checks at the ends of each side, with the values written out.
    CHECK(orders.front().id == 1);
    CHECK(orders.front().account == 1);
    CHECK(orders.front().side == engine::Side::Buy);
    CHECK(orders[values.nb - 1].side == engine::Side::Buy);
    CHECK(orders[values.nb].id == values.nb + 1);
    CHECK(orders[values.nb].account == values.nb + 1);
    CHECK(orders[values.nb].side == engine::Side::Sell);
    CHECK(orders.back().id == values.nb + values.na);
    CHECK(orders.back().side == engine::Side::Sell);
  }
}

TEST_CASE("seed orders: the same arguments give the same orders", "[depth][seed]") {
  const Price tick = Price::from_raw(kTick);
  const Quantity step = Quantity::from_raw(kBtcStep);
  CHECK(seed_orders(kSeedA, 0, tick, step) == seed_orders(kSeedA, 0, tick, step));
  CHECK(seed_orders(kSeedB, 1, tick, step) == seed_orders(kSeedB, 1, tick, step));
}

// P1 to P4, P7 and P9 of design 6.6, over every level of both sides. The seeds, positions and
// sizes cover both ends of what the config key admits.
TEST_CASE("seed orders: the properties of design 6.6 hold over whole sides", "[depth][seed]") {
  struct Sizes {
    std::int64_t tick;
    std::int64_t step;
  };
  const std::vector<Sizes> all_sizes{
      {kTick, kBtcStep},                       // BTCUSDT of 6.2
      {kTick, kEthStep},                       // ETHUSDT of 6.2
      {1, 1},                                  // the smallest tick and step
      {1'000'000'000'000, 1'000'000'000'000},  // "10000" and "10000": the largest admitted
  };

  for (const std::uint64_t seed : {std::uint64_t{0}, std::uint64_t{1}, kSeedA, kSeedB,
                                   std::uint64_t{999'998}, std::uint64_t{999'999}}) {
    for (const std::size_t position :
         {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{9}, std::size_t{9'999}}) {
      for (const Sizes& sizes : all_sizes) {
        CAPTURE(seed, position, sizes.tick, sizes.step);
        const SeedSymbolValues values = seed_symbol_values(seed, position);
        const std::vector<engine::Order> orders = seed_orders(
            seed, position, Price::from_raw(sizes.tick), Quantity::from_raw(sizes.step));
        const std::vector<RawLevel> bids = side_of(orders, engine::Side::Buy);
        const std::vector<RawLevel> asks = side_of(orders, engine::Side::Sell);

        // P9. Never empty: at least 25 levels on each side.
        REQUIRE(bids.size() == values.nb);
        REQUIRE(asks.size() == values.na);
        CHECK(bids.size() >= 25);
        CHECK(asks.size() >= 25);

        // P1. Strict order: from one level to the next the bid price falls, and the ask price
        // rises, by 1 to 5 ticks. So no price repeats on a side.
        std::size_t p1_broken = 0;
        for (std::size_t k = 1; k < bids.size(); ++k) {
          const std::int64_t fall = bids[k - 1].price - bids[k].price;
          if (fall < 1 * sizes.tick || fall > 5 * sizes.tick) ++p1_broken;
        }
        for (std::size_t k = 1; k < asks.size(); ++k) {
          const std::int64_t rise = asks[k].price - asks[k - 1].price;
          if (rise < 1 * sizes.tick || rise > 5 * sizes.tick) ++p1_broken;
        }
        CHECK(p1_broken == 0);

        // P2. Not crossed: the best bid is at most PB ticks, the best ask at least PA ticks,
        // and PA - PB is at least 1. With P1, every bid is below every ask.
        CHECK(values.pa >= values.pb + 1);
        CHECK(values.g >= 1);
        CHECK(values.g <= 20);
        CHECK(bids.front().price <= static_cast<std::int64_t>(values.pb) * sizes.tick);
        CHECK(asks.front().price >= static_cast<std::int64_t>(values.pa) * sizes.tick);
        CHECK(bids.front().price < asks.front().price);

        // P3. Positive: the lowest bid is at least 976901 ticks and every quantity at least
        // one step. P4. On the grid: every price is a whole number of ticks and every
        // quantity a whole number of steps.
        std::size_t p3_broken = 0;
        std::size_t p4_broken = 0;
        for (const std::vector<RawLevel>* side : {&bids, &asks}) {
          for (const RawLevel& level : *side) {
            if (level.price <= 0 || level.quantity < sizes.step) ++p3_broken;
            if (level.price % sizes.tick != 0 || level.quantity % sizes.step != 0) ++p4_broken;
          }
        }
        CHECK(p3_broken == 0);
        CHECK(p4_broken == 0);
        CHECK(bids.back().price >= 976'901 * sizes.tick);

        // The largest values 6.4 names: a price of at most 2022818 ticks and a quantity of at
        // most 10000 steps. With the largest tick and step that is still far below 2^63.
        CHECK(asks.back().price <= 2'022'818 * sizes.tick);
        std::size_t above_largest_quantity = 0;
        for (const std::vector<RawLevel>* side : {&bids, &asks}) {
          for (const RawLevel& level : *side) {
            if (level.quantity > 10'000 * sizes.step) ++above_largest_quantity;
          }
        }
        CHECK(above_largest_quantity == 0);

        // P7. No quantity repeats on a side.
        for (const std::vector<RawLevel>* side : {&bids, &asks}) {
          std::set<std::int64_t> quantities;
          for (const RawLevel& level : *side)
            quantities.insert(level.quantity);
          CHECK(quantities.size() == side->size());
        }
      }
    }
  }
}

// What AC-41 and AC-23 rest on, stated in design section 2 and 6.6 (P5, P6).
TEST_CASE("seed orders: two seeds give two books, and two symbols give two books",
          "[depth][seed]") {
  const Price tick = Price::from_raw(kTick);

  SECTION("inputs A and B, BTCUSDT: level for level, every price and every quantity differs") {
    const std::vector<engine::Order> a = seed_orders(kSeedA, 0, tick, Quantity::from_raw(kBtcStep));
    const std::vector<engine::Order> b = seed_orders(kSeedB, 0, tick, Quantity::from_raw(kBtcStep));
    REQUIRE(a.size() == b.size());

    std::size_t equal_prices = 0;
    std::size_t equal_quantities = 0;
    for (std::size_t index = 0; index < a.size(); ++index) {
      if (a[index].price == b[index].price) ++equal_prices;
      if (a[index].quantity == b[index].quantity) ++equal_quantities;
    }
    CHECK(equal_prices == 0);
    CHECK(equal_quantities == 0);

    CHECK(a.front().price.to_string() == "10000.42000000");
    CHECK(b.front().price.to_string() == "12718.28000000");
  }

  SECTION("any two different seeds differ at bid level 0 (P5)") {
    // Seeds 0 and 10000 share c, so their quantities at level 0 are equal and the prices
    // differ; seeds 0 and 1 differ in c, so the quantities differ.
    const std::vector<engine::Order> zero = seed_orders(0, 0, tick, Quantity::from_raw(kBtcStep));
    const std::vector<engine::Order> one = seed_orders(1, 0, tick, Quantity::from_raw(kBtcStep));
    const std::vector<engine::Order> ten_thousand =
        seed_orders(10'000, 0, tick, Quantity::from_raw(kBtcStep));

    CHECK(seed_symbol_values(0, 0).c == seed_symbol_values(10'000, 0).c);
    CHECK(zero.front().quantity == ten_thousand.front().quantity);
    CHECK(zero.front().price != ten_thousand.front().price);

    CHECK(seed_symbol_values(0, 0).c != seed_symbol_values(1, 0).c);
    CHECK(zero.front().quantity != one.front().quantity);
  }

  SECTION("under input A, BTCUSDT and ETHUSDT differ in levels, best prices and quantities") {
    const std::vector<engine::Order> btc =
        seed_orders(kSeedA, 0, tick, Quantity::from_raw(kBtcStep));
    const std::vector<engine::Order> eth =
        seed_orders(kSeedA, 1, tick, Quantity::from_raw(kEthStep));

    CHECK(btc.size() != eth.size());
    CHECK(btc.front().price != eth.front().price);
    CHECK(btc.front().quantity != eth.front().quantity);
    CHECK(btc[7700].price != eth[40].price);  // the best asks
  }
}

TEST_CASE("is_accepted_alone: exactly one OrderAccepted, for the order that was added",
          "[depth][seed]") {
  using Events = std::vector<engine::Event>;
  const engine::Event accepted_7 = engine::OrderAccepted{7};
  const engine::Event accepted_8 = engine::OrderAccepted{8};
  const engine::Event rejected_7 =
      engine::OrderRejected{.order_id = 7, .reason = engine::RejectReason::InvalidPrice};
  const engine::Event trade = engine::Trade{.maker_order_id = 3,
                                            .taker_order_id = 7,
                                            .price = Price::from_raw(kTick),
                                            .quantity = Quantity::from_raw(kBtcStep),
                                            .taker_side = engine::Side::Buy};
  const engine::Event canceled_7 =
      engine::OrderCanceled{.order_id = 7,
                            .remaining = Quantity::from_raw(kBtcStep),
                            .reason = engine::CancelReason::ImmediateOrCancel};
  const engine::Event cancel_rejected_7 =
      engine::CancelRejected{.order_id = 7, .reason = engine::CancelRejectReason::UnknownOrder};

  // The one answer a seed order may get.
  CHECK(is_accepted_alone(Events{accepted_7}, 7));

  // Everything else ends the start-up.
  CHECK_FALSE(is_accepted_alone(Events{}, 7));
  CHECK_FALSE(is_accepted_alone(Events{accepted_8}, 7));  // another order's id
  CHECK_FALSE(is_accepted_alone(Events{rejected_7}, 7));  // refused
  CHECK_FALSE(is_accepted_alone(Events{accepted_7, accepted_7}, 7));
  CHECK_FALSE(is_accepted_alone(Events{accepted_7, trade}, 7));  // it crossed and traded
  CHECK_FALSE(is_accepted_alone(Events{accepted_7, canceled_7}, 7));
  CHECK_FALSE(is_accepted_alone(Events{trade}, 7));
  CHECK_FALSE(is_accepted_alone(Events{canceled_7}, 7));
  CHECK_FALSE(is_accepted_alone(Events{cancel_rejected_7}, 7));
  CHECK_FALSE(is_accepted_alone(Events{rejected_7, accepted_7}, 7));
}
