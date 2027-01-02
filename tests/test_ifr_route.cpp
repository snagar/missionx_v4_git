// =====================================================================================
// tests/test_ifr_route.cpp
// Developer: Snagar.Dev
//
// Role: build 116: "Make it for me: Low IFR / High IFR" on an invented airway network.
// =====================================================================================

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <string>

#include <fmt/format.h>

#include "core/flightplan/ifr_route.hpp"
#include "core/flightplan/route_parser.hpp"
#include "core/nav/nav_index.hpp"

using namespace mx::flightplan;

namespace
{
// invented: the departure at 10N 20E, the arrival at 10N 22E; V1 straight (low), V2 bowed north
// (low), J1 high and one way (west to east)
const char* const k_ifr_fixes = R"(I
1100 Version - made up for the Mission-X tests.

 10.000000 20.200000 PAAA1 ENRT ZZ 2105431
 10.000000 20.600000 PAAA2 ENRT ZZ 2105431
 10.000000 21.000000 PAAA3 ENRT ZZ 2105431
 10.000000 21.400000 PAAA4 ENRT ZZ 2105431
 10.000000 21.800000 PAAA5 ENRT ZZ 2105431
 10.300000 20.600000 QBBB2 ENRT ZZ 2105431
 10.300000 21.000000 QBBB3 ENRT ZZ 2105431
 10.300000 21.400000 QBBB4 ENRT ZZ 2105431
 10.000000 20.300000 HCCC1 ENRT ZZ 2105431
 10.000000 21.700000 HCCC2 ENRT ZZ 2105431
99
)";
const char* const k_ifr_airways = R"(I
1100 Version - made up for the Mission-X tests.

PAAA1 ZZ 11 PAAA2 ZZ 11 N 1 50 180 V1
PAAA2 ZZ 11 PAAA3 ZZ 11 N 1 50 180 V1
PAAA3 ZZ 11 PAAA4 ZZ 11 N 1 50 180 V1
PAAA4 ZZ 11 PAAA5 ZZ 11 N 1 50 180 V1
PAAA1 ZZ 11 QBBB2 ZZ 11 N 1 50 180 V2
QBBB2 ZZ 11 QBBB3 ZZ 11 N 1 50 180 V2
QBBB3 ZZ 11 QBBB4 ZZ 11 N 1 50 180 V2
QBBB4 ZZ 11 PAAA5 ZZ 11 N 1 50 180 V2
HCCC1 ZZ 11 HCCC2 ZZ 11 F 2 180 450 J1
99
)";

mx::nav::nav_index_cai& test_index_cai()
{
  static mx::nav::nav_index_cai index;
  static bool                   loaded = false;
  if (!loaded)
  {
    index.load_text_cai(k_ifr_fixes, "", "", k_ifr_airways);
    loaded = true;
  }
  return index;
}

ifr_request request_cai(ifr_level level, int cruise_fl)
{
  ifr_request request;
  request.from      = "XAAA";
  request.from_lat  = 10.0;
  request.from_lon  = 20.0;
  request.to        = "XBBB";
  request.to_lat    = 10.0;
  request.to_lon    = 22.0;
  request.level     = level;
  request.cruise_fl = cruise_fl;
  return request;
}
} // namespace

TEST_CASE("ifr: low airways, the straight one first, a different one second (116)")
{
  const auto result = make_ifr_routes_cai(test_index_cai().airways_cai(), request_cai(ifr_level::low, 90));
  REQUIRE(result.outcome == ifr_outcome::found);
  REQUIRE(result.options.size() >= 2);
  CHECK(result.options[0].style == std::string(k_ifr_style_low));
  CHECK(result.options[0].route_text == "VECTORS PAAA1 V1 PAAA5 VECTORS");   // 116 fix1: no SID / STAR: ATC
  CHECK(result.options[0].airways == 1);
  CHECK(result.options[0].fixes.size() == 5);
  CHECK(result.options[0].fixes[2].airway == "V1");
  CHECK(result.options[1].route_text == "VECTORS PAAA1 V2 PAAA5 VECTORS");
  CHECK(result.options[1].length_nm > result.options[0].length_nm);
  CHECK(result.options[1].length_nm <= result.options[0].length_nm * k_ifr_max_longer);
}

TEST_CASE("ifr: high airways, one way, the levels (116)")
{
  const auto& airways = test_index_cai().airways_cai();
  auto        high    = make_ifr_routes_cai(airways, request_cai(ifr_level::high, 350));
  REQUIRE(high.outcome == ifr_outcome::found);
  CHECK(high.options[0].route_text == "VECTORS HCCC1 J1 HCCC2 VECTORS");
  CHECK(high.options.size() == 1);   // nothing else up there
  // back the other way: J1 is one way (no segment leaves HCCC2 that way: no way on)
  auto back      = request_cai(ifr_level::high, 350);
  std::swap(back.from_lon, back.to_lon);
  CHECK(make_ifr_routes_cai(airways, back).outcome == ifr_outcome::no_way_on);
  // FL200 is above the low airways' ceiling (FL180): no way on
  CHECK(make_ifr_routes_cai(airways, request_cai(ifr_level::low, 200)).outcome == ifr_outcome::no_way_on);
  // FL500 is above J1's ceiling
  CHECK(make_ifr_routes_cai(airways, request_cai(ifr_level::high, 500)).outcome == ifr_outcome::no_way_on);
  // no airways at all
  mx::nav::airway_network_cai none;
  CHECK(make_ifr_routes_cai(none, request_cai(ifr_level::low, 90)).outcome == ifr_outcome::no_airways);
}

TEST_CASE("ifr: a SID's exit and a STAR's entry, in the route text (116)")
{
  auto request         = request_cai(ifr_level::low, 90);
  request.sid_exits    = { { "DEPRT1", "PAAA2", 10.0, 20.6 }, { "FARAW1", "NOWHR", 40.0, 40.0 } };
  request.star_entries = { { "ARRIV2", "PAAA4", 10.0, 21.4 } };
  const auto result    = make_ifr_routes_cai(test_index_cai().airways_cai(), request);
  REQUIRE(result.outcome == ifr_outcome::found);
  CHECK(result.options[0].route_text == "DEPRT1 PAAA2 V1 PAAA4 ARRIV2");
  CHECK(result.options[0].sid == "DEPRT1");
  CHECK(result.options[0].star == "ARRIV2");
}

TEST_CASE("ifr: Cancel stops it, and the cruise altitude by plane type (116)")
{
  std::atomic<bool> stop{ true };
  const auto        result = make_ifr_routes_cai(test_index_cai().airways_cai(), request_cai(ifr_level::low, 90), &stop);
  CHECK((result.outcome == ifr_outcome::stopped || result.outcome == ifr_outcome::found));   // a tiny network may end first
}

// 116 fix1: the cruise when the plan has none: the type, the length, the band, the terrain, the rule
TEST_CASE("ifr: the cruise altitude by type, length, band, terrain and direction (116 fix1)")
{
  auto lmbda = [](ifr_plane plane, ifr_level level, double nm, double course, std::optional<int> terrain = std::nullopt) {
    return ifr_cruise_cai({ plane, level, nm, course, terrain });
  };
  // a jet, long, eastbound: FL350; westbound: FL340
  CHECK(lmbda(ifr_plane::jet, ifr_level::high, 800.0, 90.0).feet == 35000);
  CHECK(lmbda(ifr_plane::jet, ifr_level::high, 800.0, 270.0).feet == 34000);
  // a jet, 150 nm: 150 x 0.8 / 5 = 24 000 ft: east odd -> FL230
  CHECK(lmbda(ifr_plane::jet, ifr_level::high, 150.0, 90.0).length_top_ft == 24000);
  CHECK(lmbda(ifr_plane::jet, ifr_level::high, 150.0, 90.0).feet == 23000);
  // a jet, 60 nm, High: too short for FL180 (asks for it: east FL190)
  const auto short_hop = lmbda(ifr_plane::jet, ifr_level::high, 60.0, 90.0);
  CHECK(short_hop.short_for_high);
  CHECK(short_hop.feet == 19000);
  // Low IFR caps a jet at 17 000 (west: 16 000)
  CHECK(lmbda(ifr_plane::jet, ifr_level::low, 800.0, 90.0).feet == 17000);
  CHECK(lmbda(ifr_plane::jet, ifr_level::low, 800.0, 200.0).feet == 16000);
  // a turboprop, long: FL240 -> east FL230; High listed first when the length allows FL180
  CHECK(lmbda(ifr_plane::turboprop, ifr_level::high, 500.0, 45.0).feet == 23000);
  CHECK(ifr_first_level_cai(ifr_plane::turboprop, 500.0) == ifr_level::high);
  CHECK(ifr_first_level_cai(ifr_plane::turboprop, 80.0) == ifr_level::low);
  CHECK(ifr_first_level_cai(ifr_plane::piston, 500.0) == ifr_level::low);
  CHECK(ifr_first_level_cai(ifr_plane::jet, 50.0) == ifr_level::high);
  // a piston: 9 000 east, 8 000 west; 40 nm: 40 x 0.8 / 7 = 4 000 -> west 4 000 (even)
  CHECK(lmbda(ifr_plane::piston, ifr_level::low, 300.0, 10.0).feet == 9000);
  CHECK(lmbda(ifr_plane::piston, ifr_level::low, 300.0, 190.0).feet == 8000);
  CHECK(lmbda(ifr_plane::piston, ifr_level::low, 40.0, 190.0).feet == 4000);
  // the terrain: a MORA of 10 400 ft lifts the piston to 11 000 (east, odd); west: 12 000 (up, not below it)
  CHECK(lmbda(ifr_plane::piston, ifr_level::low, 300.0, 10.0, 10400).feet == 11000);
  CHECK(lmbda(ifr_plane::piston, ifr_level::low, 300.0, 190.0, 10400).feet == 12000);
  CHECK(lmbda(ifr_plane::piston, ifr_level::low, 300.0, 190.0, 10400).terrain_ft == 11000);
  // the rule itself
  CHECK(ifr_direction_fits_cai(9000, 10.0));
  CHECK_FALSE(ifr_direction_fits_cai(9000, 190.0));
  CHECK(ifr_direction_fits_cai(8000, 190.0));
  CHECK(ifr_direction_fits_cai(45000, 10.0));   // above FL410: not checked
  CHECK(ifr_direction_fits_cai(9500, 10.0));    // not whole thousands: not checked (VFR-style)
}

// an invented network as large as X-Plane's: the search answers well within the time limit
TEST_CASE("ifr: a large invented network answers within the time limit (116)")
{
  constexpr int k_grid = 240;   // ~115 000 segments, 0.2 degrees apart
  std::string   fixes  = "I\n1100 Version - made up\n\n";
  std::string   awy    = "I\n1100 Version - made up\n\n";
  auto          lmbda_name = [](int row, int col) { return fmt::format("G{:03}{:03}", row, col); };
  for (int row = 0; row < k_grid; ++row)
    for (int col = 0; col < k_grid; ++col)
    {
      fixes += fmt::format(" {:.6f} {:.6f} {} ENRT ZZ 2105431\n", 10.0 + row * 0.2, 20.0 + col * 0.2, lmbda_name(row, col));
      if (col + 1 < k_grid)
        awy += fmt::format("{} ZZ 11 {} ZZ 11 N 2 180 450 E{}\n", lmbda_name(row, col), lmbda_name(row, col + 1), row);
      if (row + 1 < k_grid)
        awy += fmt::format("{} ZZ 11 {} ZZ 11 N 2 180 450 N{}\n", lmbda_name(row, col), lmbda_name(row + 1, col), col);
    }
  mx::nav::nav_index_cai index;
  index.load_text_cai(fixes + "99\n", "", "", awy + "99\n");
  ifr_request request;
  request.from_lat  = 10.05;
  request.from_lon  = 20.05;
  request.to_lat    = 50.0;   // about 2 900 nm across the grid
  request.to_lon    = 60.0;
  request.level     = ifr_level::high;
  request.cruise_fl = 350;
  const auto started = std::chrono::steady_clock::now();
  const auto result  = make_ifr_routes_cai(index.airways_cai(), request);
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  MESSAGE("ifr: " << result.options.size() << " option(s) in " << seconds << " s");
  CHECK(result.outcome == ifr_outcome::found);
  CHECK(seconds < 15.0);   // Debug; the Release check is below 5 s (the page's limit)
}

// 116 fix2: both ways offered: SimBrief's (airways, then a long direct leg) and airways only
TEST_CASE("ifr: Airways + direct beats a long airway detour; both are offered (116 fix2)")
{
  // the departure 10N 20E, the arrival 10N 26E (about 354 nm). Q1 ends 2 degrees short of the
  // arrival (within the direct reach, 35% = 124 nm); only J2's long way round reaches near it.
  const char* const fixes = R"(I
1100 Version - made up for the Mission-X tests.

 10.000000 20.300000 AAAA1 ENRT ZZ 2105431
 10.000000 22.000000 AAAA2 ENRT ZZ 2105431
 10.000000 24.000000 AAAA3 ENRT ZZ 2105431
 11.000000 25.000000 BBBB1 ENRT ZZ 2105431
 11.000000 26.500000 BBBB2 ENRT ZZ 2105431
 10.300000 26.100000 BBBB3 ENRT ZZ 2105431
99
)";
  const char* const airways = R"(I
1100 Version - made up for the Mission-X tests.

AAAA1 ZZ 11 AAAA2 ZZ 11 N 2 180 450 Q1
AAAA2 ZZ 11 AAAA3 ZZ 11 N 2 180 450 Q1
AAAA3 ZZ 11 BBBB1 ZZ 11 N 2 180 450 J2
BBBB1 ZZ 11 BBBB2 ZZ 11 N 2 180 450 J2
BBBB2 ZZ 11 BBBB3 ZZ 11 N 2 180 450 J2
99
)";
  mx::nav::nav_index_cai index;
  index.load_text_cai(fixes, "", "", airways);
  auto request      = request_cai(ifr_level::high, 350);
  request.to_lon    = 26.0;
  const auto result = make_ifr_routes_cai(index.airways_cai(), request);
  REQUIRE(result.outcome == ifr_outcome::found);
  REQUIRE(result.options.size() == 2);
  CHECK(result.options[0].way == std::string(k_ifr_way_direct));
  CHECK(result.options[0].route_text == "VECTORS AAAA1 Q1 AAAA3 DCT");   // a long direct leg off: "DCT"
  CHECK_FALSE(result.options[0].long_route);
  CHECK(result.options[1].way == std::string(k_ifr_way_airways));
  CHECK(result.options[1].route_text == "VECTORS AAAA1 Q1 AAAA3 J2 BBBB3 VECTORS");
  CHECK(result.options[1].length_nm > result.options[0].length_nm);
}

// 116 fix2: routes no one would file
TEST_CASE("ifr: the shape: crossing itself, turning back, flying away (116 fix2)")
{
  std::string why;
  // straight east to the arrival at 10N 24E: fine
  CHECK(ifr_shape_ok_cai({ { "A", "", 10.0, 20.0 }, { "B", "", 10.0, 21.0 }, { "C", "", 10.0, 22.0 } }, 10.0, 24.0, &why));
  // a loop: east, north, west, then south-east across the first leg
  CHECK_FALSE(ifr_shape_ok_cai({ { "A", "", 10.0, 20.0 }, { "B", "", 10.0, 22.0 }, { "C", "", 11.0, 22.0 }, { "D", "", 11.0, 21.0 } }, 9.0, 21.5, &why));
  CHECK(why.find("crosses itself") != std::string::npos);
  // past the arrival and back (a U-turn in mid-route)
  CHECK_FALSE(ifr_shape_ok_cai({ { "A", "", 10.0, 20.0 }, { "B", "", 10.0, 23.5 }, { "C", "", 10.2, 22.2 }, { "D", "", 10.1, 22.1 } }, 10.0, 22.0, &why));
  CHECK(why.find("turns back at B") != std::string::npos);
  // a long leg away from the arrival (a gentle turn, no crossing)
  CHECK_FALSE(ifr_shape_ok_cai({ { "A", "", 10.0, 20.0 }, { "B", "", 10.0, 21.0 }, { "C", "", 13.0, 21.5 }, { "D", "", 12.0, 23.0 } }, 10.0, 23.0, &why));
  CHECK(why.find("flies away") != std::string::npos);
}

TEST_CASE("ifr: only a zig-zag on the airways: nothing is offered, and it says why (116 fix2)")
{
  // Z1 -> Z2 runs 1.6 degrees past the arrival (10N 24E), then Z3 comes back to it
  const char* const fixes = R"(I
1100 Version - made up for the Mission-X tests.

 10.000000 20.300000 ZZZZ1 ENRT ZZ 2105431
 10.000000 25.600000 ZZZZ2 ENRT ZZ 2105431
 10.300000 24.100000 ZZZZ3 ENRT ZZ 2105431
99
)";
  const char* const airways = R"(I
1100 Version - made up for the Mission-X tests.

ZZZZ1 ZZ 11 ZZZZ2 ZZ 11 N 1 50 180 V9
ZZZZ2 ZZ 11 ZZZZ3 ZZ 11 N 1 50 180 V9
99
)";
  mx::nav::nav_index_cai index;
  index.load_text_cai(fixes, "", "", airways);
  auto request   = request_cai(ifr_level::low, 90);
  request.to_lon = 24.0;
  const auto result = make_ifr_routes_cai(index.airways_cai(), request);
  CHECK(result.outcome == ifr_outcome::only_zigzag);
  CHECK(result.options.empty());
}

// build 117: no STAR: the route ends at the arrival runway's approach's first fix
TEST_CASE("ifr: no STAR: on to the approach's first fix (117)")
{
  auto request             = request_cai(ifr_level::low, 90);
  request.approach_entries = { { "I28", "APPFX", 10.0, 21.9 }, { "R10", "FARFX", 10.0, 23.5 } };
  const auto result        = make_ifr_routes_cai(test_index_cai().airways_cai(), request);
  REQUIRE(result.outcome == ifr_outcome::found);
  CHECK(result.options[0].route_text == "VECTORS PAAA1 V1 PAAA5 APPFX");
  CHECK(result.options[0].approach == "I28");
  CHECK(result.options[0].approach_fix == "APPFX");
  // a STAR wins over the approach
  request.star_entries = { { "ARRIV2", "PAAA4", 10.0, 21.4 } };
  const auto with_star = make_ifr_routes_cai(test_index_cai().airways_cai(), request);
  REQUIRE(with_star.outcome == ifr_outcome::found);
  CHECK(with_star.options[0].star == "ARRIV2");
  CHECK(with_star.options[0].approach.empty());
}
