// =====================================================================================
// tests/test_vfr_route.cpp
// Developer: Snagar.Dev
//
// Build 106: "Make it for me: VFR" with invented navaids and airports (no real nav data): the
// corridor, the legs, the styles, the hard-runway preference, nothing found, Cancel, and the
// suggested cruise altitude (the hemispheric rule).
// =====================================================================================

#include <doctest/doctest.h>

#include <atomic>

#include "core/flightplan/vfr_route.hpp"

namespace fp = mx::flightplan;

namespace
{

// From (45N 120W) to (45N 116W): about 170 nm east. Points along 45N every ~0.5 deg (~21 nm).
fp::vfr_candidate airport_cai(const char* ident, double lat, double lon, bool hard, int elev_ft)
{
  return { ident, fp::point_kind::airport, lat, lon, hard, elev_ft };
}

fp::vfr_candidate navaid_cai(const char* ident, fp::point_kind kind, double lat, double lon)
{
  return { ident, kind, lat, lon, false, 0 };
}

const fp::vfr_candidate k_from = airport_cai("XFRM", 45.0, -120.0, true, 300);
const fp::vfr_candidate k_to   = airport_cai("XTOO", 45.0, -116.0, true, 2700);

std::vector<fp::vfr_candidate> world_cai()
{
  return {
    navaid_cai("VAA", fp::point_kind::vor, 45.05, -119.2),
    navaid_cai("NBB", fp::point_kind::ndb, 44.95, -118.3),
    navaid_cai("VCC", fp::point_kind::vor, 45.10, -117.3),
    navaid_cai("FIXDD", fp::point_kind::fix, 45.00, -118.8),   // an IFR fix: never in VFR
    navaid_cai("DEE", fp::point_kind::dme, 45.00, -117.8),     // a DME alone: not used
    navaid_cai("VFAR", fp::point_kind::vor, 46.50, -118.0),    // far off the line
    airport_cai("XA01", 45.02, -119.0, true, 1200),
    airport_cai("XA02", 44.98, -118.1, false, 3400),           // grass
    airport_cai("XA03", 45.03, -118.0, true, 1800),            // hard, near XA02
    airport_cai("XA04", 45.00, -117.1, true, 2200),
    navaid_cai("VBACK", fp::point_kind::vor, 45.0, -120.6),    // behind From
  };
}

} // namespace

TEST_CASE("vfr: the corridor's width (106)")
{
  CHECK(fp::corridor_nm_cai(30.0) == doctest::Approx(fp::k_vfr_corridor_min_nm));
  CHECK(fp::corridor_nm_cai(100.0) == doctest::Approx(15.0));
  CHECK(fp::corridor_nm_cai(500.0) == doctest::Approx(fp::k_vfr_corridor_max_nm));
  const auto boxes = fp::vfr_search_boxes_cai(45.0, -120.0, 45.0, -116.0);
  REQUIRE(boxes.size() >= 2);
  CHECK(boxes.front().min_lon < -120.0);
  CHECK(boxes.back().max_lon > -116.0);
}

TEST_CASE("vfr: the Navaids style (106)")
{
  const auto world  = world_cai();
  const auto option = fp::make_vfr_route_cai(k_from, k_to, world, fp::vfr_style::navaids);
  REQUIRE(option.has_value());
  CHECK(option->style == std::string(fp::k_vfr_style_navaids));
  // never the fix, the DME alone, the far VOR or the one behind From
  for (const auto& p : option->points)
  {
    CHECK(p.ident != "FIXDD");
    CHECK(p.ident != "DEE");
    CHECK(p.ident != "VFAR");
    CHECK(p.ident != "VBACK");
  }
  // every leg up to 60 nm (the points allow it)
  double lat = k_from.lat, lon = k_from.lon;
  for (const auto& p : option->points)
  {
    CHECK(fp::route_distance_nm_cai(lat, lon, p.lat, p.lon) <= fp::k_vfr_leg_max_nm);
    lat = p.lat;
    lon = p.lon;
  }
  CHECK(fp::route_distance_nm_cai(lat, lon, k_to.lat, k_to.lon) <= fp::k_vfr_leg_max_nm);
  CHECK(option->length_nm >= fp::route_distance_nm_cai(k_from.lat, k_from.lon, k_to.lat, k_to.lon));
  // the same input gives the same route
  const auto again = fp::make_vfr_route_cai(k_from, k_to, world, fp::vfr_style::navaids);
  REQUIRE(again.has_value());
  CHECK(again->route_text == option->route_text);
}

TEST_CASE("vfr: the Airports style prefers hard runways (106)")
{
  const auto option = fp::make_vfr_route_cai(k_from, k_to, world_cai(), fp::vfr_style::airports);
  REQUIRE(option.has_value());
  for (const auto& p : option->points)
    CHECK(p.kind == fp::point_kind::airport);
  CHECK(option->route_text.find("XA02") == std::string::npos);   // the grass one: XA03 is beside it
  CHECK(option->route_text.find("XA03") != std::string::npos);
  CHECK(option->highest_field_ft == 2700);                        // XTOO
}

TEST_CASE("vfr: nothing found, a short hop, Cancel (106)")
{
  const std::vector<fp::vfr_candidate> fixes_only = { navaid_cai("FIXDD", fp::point_kind::fix, 45.0, -118.8) };
  CHECK_FALSE(fp::make_vfr_route_cai(k_from, k_to, fixes_only, fp::vfr_style::navaids).has_value());
  // To within 60 nm: no point is needed
  const auto near_to = airport_cai("XNEA", 45.0, -119.3, true, 0);
  CHECK_FALSE(fp::make_vfr_route_cai(k_from, near_to, world_cai(), fp::vfr_style::navaids).has_value());
  std::atomic<bool> stop{ true };
  CHECK_FALSE(fp::make_vfr_route_cai(k_from, k_to, world_cai(), fp::vfr_style::navaids, &stop).has_value());
}

TEST_CASE("vfr: the suggested cruise altitude, the hemispheric rule (106)")
{
  // east: odd thousands + 500; west: even thousands + 500; 3 000 ft above the highest field
  CHECK(fp::vfr_cruise_ft_cai(90.0, 0, false) == 3500);
  CHECK(fp::vfr_cruise_ft_cai(270.0, 0, false) == 4500);
  CHECK(fp::vfr_cruise_ft_cai(90.0, 4227, false) == 7500);   // KSLC-like elevation, eastbound
  CHECK(fp::vfr_cruise_ft_cai(200.0, 4227, false) == 8500);
  CHECK(fp::vfr_cruise_ft_cai(179.9, 400, false) == 3500);
  CHECK(fp::vfr_cruise_ft_cai(179.9, 600, false) == 5500);   // 3 600 needed: the next odd one
  CHECK(fp::vfr_cruise_ft_cai(180.0, 600, false) == 4500);
  // helicopters: field + 1 500, up to the next 500
  CHECK(fp::vfr_cruise_ft_cai(90.0, 300, true) == 2000);
  CHECK(fp::vfr_cruise_ft_cai(270.0, 1000, true) == 2500);
  // the check
  CHECK(fp::vfr_cruise_fits_cai(5500, 90.0, 0));
  CHECK_FALSE(fp::vfr_cruise_fits_cai(6500, 90.0, 0));
  CHECK_FALSE(fp::vfr_cruise_fits_cai(6000, 90.0, 0));
  CHECK(fp::vfr_cruise_fits_cai(6500, 270.0, 0));
  CHECK(fp::vfr_cruise_fits_cai(2000, 90.0, 0));      // below 3 000 ft AGL: any altitude
  CHECK(fp::vfr_cruise_fits_cai(6000, 90.0, 4000));   // 2 000 ft above the field
  CHECK(fp::initial_course_deg_cai(45.0, -120.0, 45.0, -116.0) == doctest::Approx(88.6).epsilon(0.01));
  CHECK(fp::hard_surface_cai(1));
  CHECK(fp::hard_surface_cai(55));
  CHECK_FALSE(fp::hard_surface_cai(3));
}
