// =====================================================================================
// tests/test_nav.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 49: the CIFP reader, the fix index and the procedures service. All data here is
//   made up (airport "XQTS", region "ZZ"): no real navigation data is used or shipped.
// =====================================================================================

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "core/nav/cifp_reader.hpp"
#include "core/nav/nav_index.hpp"
#include "core/nav/nav_source.hpp"
#include "core/nav/procedures.hpp"

namespace fs = std::filesystem;
using namespace mx::nav;

namespace
{

// A made-up airport at about 10.0 N, 20.0 E: one ILS with a transition and a missed
// approach, one RNAV with PRDAT levels, one SID and one STAR.
const char* const k_cifp = R"(SID:010,4,TESTA1,RW09, , , , ,    , ,   ,VA, , , , , ,      ,    ,    ,0900,    ,+,00500,     ,18000, ,   ,    ,   , , , , , , , , ;
SID:020,4,TESTA1,RW09,ALPHA,ZZ,P,C,EY  , ,   ,DF, , , , , ,      ,    ,    ,    ,    , ,     ,     ,     , ,   ,    ,   , , , , , , , , ;
SID:030,4,TESTA1,RW09,TSV,ZZ,D, ,VE  , ,   ,TF, , , , , ,      ,    ,    ,    ,    ,+,05000,     ,     ,-,250,    ,   , , , , , , , , ;
STAR:010,1,BRAVO2,TSV,TSV,ZZ,D, ,V   , ,   ,IF, , , , , ,      ,    ,    ,    ,    , ,     ,     ,18000, ,   ,    ,   , , , , , , , , ;
STAR:020,1,BRAVO2,TSV,BRAVO,ZZ,E,A,E   , ,   ,TF, , , , , ,      ,    ,    ,    ,    ,B,FL120,08000,     , ,   ,    ,   , , , , , , , , ;
APPCH:010,A,I09,TSV,TSV,ZZ,D, ,V   , ,   ,IF, , , , , ,      ,    ,    ,    ,    ,+,04000,     ,18000, ,   ,    ,   , , , , , ,0,N,S;
APPCH:020,A,I09,TSV,CHARL,ZZ,P,C,E  I, ,   ,TF, , , , , ,      ,    ,    ,0900,0100,+,03000,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:010,I,I09, ,CHARL,ZZ,P,C,E  I, ,   ,IF, ,IXQT,ZZ,P,I,      ,2700,0080,    ,    ,J,03000,03000,18000, ,   ,    ,   , , , , , ,0,N,S;
APPCH:020,I,I09, ,DELTA,ZZ,P,C,E  F, ,   ,CF, ,IXQT,ZZ,P,I,      ,2700,0050,0900,0030,H,02500,02500,     , ,   ,-300,   , , , , , ,0,N,S;
APPCH:030,I,I09, ,RW09,ZZ,P,G,G  M, ,   ,CF, ,IXQT,ZZ,P,I,      ,2700,0001,0900,0050, ,00560,     ,     , ,   ,-300,   , , , , , ,0,N,S;
APPCH:040,I,I09, , , , , ,    ,R,   ,CA, , , , , ,      ,    ,    ,0900,    ,+,01500,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:050,I,I09, ,TSV,ZZ,D, ,V  H, ,   ,DF, , , , , ,      ,    ,    ,    ,    ,+,04000,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:060,I,I09, ,TSV,ZZ,D, ,V  H,R,   ,HM, , , , , ,      ,    ,    ,2700,T010,+,04000,     ,     , ,   ,    ,   , , , , , ,0,N,S;
APPCH:010,R,R09Y, ,CHARL,ZZ,P,C,E  I, ,   ,IF, , , , , ,      ,    ,    ,    ,    ,+,03000,     ,18000, ,   ,    ,   , , , , , ,A,J,S;
APPCH:020,R,R09Y, ,DELTA,ZZ,P,C,E  F, ,   ,TF, , , , , ,      ,    ,    ,0900,0050,+,02500,     ,     , ,   ,-300,   ,RW09,ZZ,P,G, ,A,J,S;
PRDAT:A,       LPV,A, LNAV/VNAV,A,      LNAV, ,   , ,   , ,   , ,   ,J,S;
APPCH:030,R,R09Y, ,RW09,ZZ,P,G,GY M, ,   ,TF, , , , , ,      ,    ,    ,0900,0050, ,00560,     ,     , ,   ,-300,   , , , , , ,A,J,S;
RWY:RW09 ,-0100,      ,00500, ,IXQT,1,   ;N10000000,E019550000,0000;
RWY:RW27 ,+0100,      ,00510, ,     ,0,   ;N10000000,E020050000,0000;
)";

const char* const k_fix = R"(I
1200 Version - data cycle 9901, build 1, metadata FixXP1200. Made up for the Mission-X tests.

 10.000000000   19.800000000  CHARL XQTS ZZ 2105431
 10.000000000   19.900000000  DELTA XQTS ZZ 2105431
 10.100000000   20.100000000  ALPHA XQTS ZZ 2105431
 10.300000000   20.300000000  BRAVO ENRT ZZ 2105431
 40.000000000  -70.000000000  BRAVO ENRT YY 2105431
 10.050000000   20.050000000  ALPHA ENRT QQ 2105431
99
)";

const char* const k_nav = R"(I
1200 Version - data cycle 9901, build 1, metadata NavXP1200. Made up for the Mission-X tests.

 3  10.200000000   20.200000000      500    11380   130      2.000  TSV ENRT ZZ TEST VOR-DME
12  10.200000000   20.200000000      500    11380   130      0.000  TSV ENRT ZZ TEST VOR-DME
 4  10.000000000   20.060000000      500    10910    18     90.000 IXQT XQTS ZZ RW09 ILS-cat-I
 2  10.150000000   19.700000000      500      350    25      0.000   XQ ENRT ZZ TEST NDB NDB
99
)";

const char* const k_msa = R"(I
1150 Version - data cycle 9901, build 1, metadata MSAXP1150. Made up for the Mission-X tests.

 1  XQTS ZZ XQTS M 180 045 25 000 000  0
 3   TSV ZZ XQTS M 090 052 25 270 038 25 000 000  0
)";

} // namespace

TEST_CASE("nav: CIFP reader (build 49)")
{
  const auto a = read_cifp_text_cai("XQTS", k_cifp);
  CHECK(a.bad_lines == 0);
  CHECK(a.runways.size() == 2);
  const auto* rw = a.runway_cai("RW09");
  REQUIRE(rw != nullptr);
  CHECK(rw->lat == doctest::Approx(10.0));
  CHECK(rw->lon == doctest::Approx(19.0 + 55.0 / 60.0));
  CHECK(rw->threshold_elev_ft == 500);
  CHECK(rw->localizer == "IXQT");

  // the ILS: a transition ("TSV", route type A) and the final part ("")
  const auto* ils = a.find_cai(proc_kind::approach, "I09");
  REQUIRE(ils != nullptr);
  CHECK(ils->transitions.size() == 2);
  CHECK(approach_type_text_cai(ils->ident) == "ILS");
  CHECK(ils->runways_cai() == std::vector<std::string>{ "RW09" });
  const auto* fin = ils->final_cai();
  REQUIRE(fin != nullptr);
  CHECK(fin->name.empty());
  REQUIRE(fin->legs.size() == 6);
  const auto& faf = fin->legs[1];
  CHECK(faf.is_faf());
  CHECK(faf.path_term == "CF");
  CHECK(faf.course_deg.value_or(0) == doctest::Approx(90.0));
  CHECK(faf.distance_nm.value_or(0) == doctest::Approx(3.0));
  CHECK(faf.vertical_angle_deg.value_or(0) == doctest::Approx(-3.0));
  CHECK(faf.alt1->feet == 2500);
  CHECK(faf.navaid.ident == "IXQT");
  CHECK(fin->legs[2].is_map());
  CHECK(fin->legs[3].path_term == "CA");
  CHECK(fin->legs[3].turn == 'R');
  CHECK(fin->legs[5].path_term == "HM");
  CHECK(fin->legs[5].hold_minutes.value_or(0) == doctest::Approx(1.0));

  // the RNAV: PRDAT levels, the "Y" suffix leaves the runway as RW09
  const auto* rnav = a.find_cai(proc_kind::approach, "R09Y");
  REQUIRE(rnav != nullptr);
  CHECK(rnav->rnav_levels == std::vector<std::string>{ "LPV", "LNAV/VNAV", "LNAV" });
  CHECK(runway_of_approach_cai("R09Y") == "RW09");
  CHECK(runway_of_approach_cai("R16CY") == "RW16C");
  CHECK(runway_of_approach_cai("VDM-A").empty());

  // the SID and the STAR
  const auto* sid = a.find_cai(proc_kind::sid, "TESTA1");
  REQUIRE(sid != nullptr);
  CHECK(sid->runways_cai() == std::vector<std::string>{ "RW09" });
  CHECK(sid->transitions[0].legs[2].speed_kt.value_or(0) == 250);
  const auto* star = a.find_cai(proc_kind::star, "BRAVO2");
  REQUIRE(star != nullptr);
  const auto& b = star->transitions[0].legs[1];
  CHECK(b.alt == alt_rule::between);
  CHECK(b.alt1->flight_level);
  CHECK(b.alt1->feet == 12000);
  CHECK(b.alt2->feet == 8000);

  CHECK(arinc_lat_lon_cai("S33522100").value_or(0) == doctest::Approx(-(33 + 52 / 60.0 + 21 / 3600.0)));
  CHECK_FALSE(arinc_lat_lon_cai("X1").has_value());
}

TEST_CASE("nav: fixes placed, navaids, MSA (build 49)")
{
  nav_index_cai index;
  index.load_text_cai(k_fix, k_nav, k_msa);
  CHECK(index.stats_cai().fixes == 6);
  CHECK(index.stats_cai().navaids == 4);
  CHECK(index.stats_cai().msa == 2);

  nav_source_info src;
  src.available = true;
  src.cycle     = "9901";
  const auto p  = assemble_procedures_cai(index, read_cifp_text_cai("XQTS", k_cifp), src, 10.0, 20.0);
  CHECK(p.missing.empty());

  // a terminal waypoint, the en-route one of the same region (not the far "YY" BRAVO)
  const auto* charl = p.fix_cai({ "CHARL", "ZZ", 'P', 'C' });
  REQUIRE(charl != nullptr);
  CHECK(charl->found);
  CHECK(charl->lon == doctest::Approx(19.8));
  const auto* bravo = p.fix_cai({ "BRAVO", "ZZ", 'E', 'A' });
  REQUIRE(bravo != nullptr);
  CHECK(bravo->lat == doctest::Approx(10.3));
  // "ALPHA ZZ" terminal wins over "ALPHA QQ" en-route that is closer
  const auto* alpha = p.fix_cai({ "ALPHA", "ZZ", 'P', 'C' });
  REQUIRE(alpha != nullptr);
  CHECK(alpha->region == "ZZ");
  // the VOR (not its DME line), the localizer, the runway
  const auto* tsv = p.fix_cai({ "TSV", "ZZ", 'D', ' ' });
  REQUIRE(tsv != nullptr);
  CHECK(tsv->kind == fix_kind::vor);
  CHECK(tsv->freq_mhz == doctest::Approx(113.80));
  const auto* loc = p.fix_cai({ "IXQT", "ZZ", 'P', 'I' });
  REQUIRE(loc != nullptr);
  CHECK(loc->kind == fix_kind::localizer);
  CHECK(loc->freq_mhz == doctest::Approx(109.10));
  const auto* rw = p.fix_cai({ "RW09", "ZZ", 'P', 'G' });
  REQUIRE(rw != nullptr);
  CHECK(rw->kind == fix_kind::runway);
  CHECK(rw->found);

  // the navaids a SID uses (for the map and the plate)
  const auto* sid = p.cifp.find_cai(proc_kind::sid, "TESTA1");
  REQUIRE(sid != nullptr);
  const auto navs = p.navaids_of_cai(*sid);
  REQUIRE(navs.size() == 1);
  CHECK(navs[0]->ident == "TSV");
  CHECK(p.navaids_of_cai(*p.cifp.find_cai(proc_kind::approach, "I09")).size() == 2);   // TSV, IXQT

  // MSA: two records, the VOR one with two sectors
  REQUIRE(p.msa.size() == 2);
  CHECK(p.msa[1].sectors.size() == 2);
  CHECK(p.msa[1].sectors[1].alt_ft == 3800);

  CHECK(p.count_cai(proc_kind::approach) == 2);
  CHECK(index.navaids_near_cai(10.0, 20.0, 30.0, 10).size() == 3);   // VOR, LOC, NDB (no DME line)

  // a fix that is nowhere
  const auto none = index.resolve_cai({ "NOWHR", "ZZ", 'E', 'A' }, "XQTS", 10.0, 20.0);
  CHECK_FALSE(none.found);
}

TEST_CASE("nav: data source folders and the service (build 49)")
{
  const fs::path root = fs::temp_directory_path() / "mx_nav_test_root";
  std::error_code ec;
  fs::remove_all(root, ec);
  const auto custom = nav_folder_cai(root, nav_source::custom);
  fs::create_directories(custom / "CIFP");
  {
    std::ofstream(custom / "CIFP" / "XQTS.dat") << k_cifp;
    std::ofstream(custom / "earth_fix.dat") << k_fix;
    std::ofstream(custom / "earth_nav.dat") << k_nav;
    std::ofstream(custom / "earth_msa.dat") << k_msa;
    std::ofstream(custom / "cycle_info.txt") << "AIRAC cycle    : 9902\n";
  }

  // custom is there; X-Plane's default data is not, so asking for it falls back
  const auto c = pick_nav_source_cai(root, nav_source::custom);
  CHECK(c.available);
  CHECK_FALSE(c.fallback);
  CHECK(c.cycle == "9902");
  CHECK(c.label_cai() == "Custom Data, AIRAC 9902");
  const auto x = pick_nav_source_cai(root, nav_source::xplane);
  CHECK(x.source == nav_source::custom);
  CHECK(x.fallback);
  CHECK(nav_source_from_text_cai("xplane") == nav_source::xplane);
  CHECK(nav_source_from_text_cai("anything") == nav_source::custom);

  // the service: nullptr while reading, then the airport; an airport with no file
  procedures_service_cai svc(root);
  CHECK(svc.get_cai("XQTS", 10.0, 20.0) == nullptr);
  std::shared_ptr<const airport_procedures> got;
  for (int i = 0; i < 500 && !got; ++i)
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    got = svc.get_cai("XQTS", 10.0, 20.0);
  }
  REQUIRE(got != nullptr);
  CHECK(got->has_file);
  CHECK(got->missing.empty());
  CHECK(got->cifp.procedures.size() == 4);
  std::shared_ptr<const airport_procedures> none;
  for (int i = 0; i < 500 && !none; ++i)
  {
    none = svc.get_cai("XNON", 11.0, 21.0);
    if (!none)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(none != nullptr);
  CHECK_FALSE(none->has_file);
  fs::remove_all(root, ec);
}

// ------------------------------------------------------------------------------------
// build 50: the leg paths
// ------------------------------------------------------------------------------------

#include "core/nav/proc_path.hpp"

namespace
{

// Made up too: a VOR approach with a DME arc (AF), a radius arc (RF), a procedure turn (PI),
// a DME leg (FD) and a radial leg (VR) around the "TSV" VOR.
const char* const k_cifp_arcs = R"(APPCH:010,A,V27,ARC,ALPHA,ZZ,P,C,E   , ,   ,IF, , , , , , , , , , , , , , , , , ,   , , , , ,0,N,S;
APPCH:020,A,V27,ARC,BRAVO,ZZ,E,A,E   ,R,   ,AF, ,TSV,ZZ,D, , ,0450,0084,2250, ,+,04000, , , , , ,   , , , , ,0,N,S;
APPCH:010,V,V27, ,BRAVO,ZZ,E,A,E   , ,   ,IF, , , , , , , , , , , , , , , , , ,   , , , , ,0,N,S;
APPCH:020,V,V27, ,ALPHA,ZZ,P,C,E  F,L,   ,RF, , , , , ,008400, , , ,0130, , , , , , , ,   ,TSV,ZZ,D, ,0,N,S;
APPCH:030,V,V27, ,ALPHA,ZZ,P,C,E   ,R,   ,PI, ,TSV,ZZ,D, , , , ,2250,0060,+,03000, , , , , ,   , , , , ,0,N,S;
APPCH:040,V,V27, ,DELTA,ZZ,P,C,E  M, ,   ,FD, ,TSV,ZZ,D, , , , ,2700,0250, , , , , , , ,   , , , , ,0,N,S;
APPCH:050,V,V27, , , , , ,    , ,   ,VR, ,TSV,ZZ,D, , ,3000, ,0000, , , , , , , , ,   , , , , ,0,N,S;
)";

airport_procedures placed_cai(const char* cifp)
{
  static nav_index_cai index;
  static bool          loaded = false;
  if (!loaded)
  {
    index.load_text_cai(k_fix, k_nav, k_msa);
    loaded = true;
  }
  nav_source_info src;
  src.available = true;
  return assemble_procedures_cai(index, read_cifp_text_cai("XQTS", cifp), src, 10.0, 20.0);
}

double nm_cai(const geo_point& a, const geo_point& b) { return mx::engine::distance_m_cai(a, b) / 1852.0; }

// every line starts where the one before ended (holds and IF points too)
void check_connected_cai(const proc_path& path)
{
  for (std::size_t i = 1; i < path.segments.size(); ++i)
  {
    const auto& prev = path.segments[i - 1].points.back();
    const auto& next = path.segments[i].points.front();
    INFO("segment " << i);
    CHECK(nm_cai(prev, next) < 0.05);
  }
}

} // namespace

TEST_CASE("nav: leg paths, ILS / RNAV / SID / STAR (build 50)")
{
  const auto ap = placed_cai(k_cifp);
  CHECK(turn_radius_nm_cai(180.0) == doctest::Approx(1.01).epsilon(0.02));

  const auto* ils = ap.cifp.find_cai(proc_kind::approach, "I09");
  REQUIRE(ils != nullptr);
  CHECK(procedure_route_cai(*ils, "", "TSV").size() == 2);
  CHECK(procedure_route_cai(*ils, "", "").size() == 1);
  const auto path = build_route_path_cai(ap, *ils, "", "TSV", 0.0);
  INFO(path.problems.size());
  CHECK(path.problems.empty());
  check_connected_cai(path);
  // the CA after the MAP: missed and open, heading 090; the hold: missed, back at TSV
  bool saw_open = false;
  bool saw_hold = false;
  for (const auto& s : path.segments)
  {
    const auto& leg = s.transition->legs[s.leg_index];
    if (leg.path_term == "CA")
    {
      saw_open = true;
      CHECK(s.open);
      CHECK(s.missed);
      CHECK(mx::engine::bearing_deg_cai(s.points.front(), s.points.back()) == doctest::Approx(90.0).epsilon(0.01));
    }
    if (leg.path_term == "HM")
    {
      saw_hold = true;
      CHECK(s.hold);
      CHECK(s.missed);
      CHECK(nm_cai(s.points.back(), { 10.2, 20.2 }) < 0.05);
      CHECK(s.points.size() > 20);
    }
    if (leg.path_term == "CF" && leg.is_faf())
      CHECK_FALSE(s.missed);
  }
  CHECK(saw_open);
  CHECK(saw_hold);
  REQUIRE(path.end.has_value());
  CHECK(nm_cai(*path.end, { 10.2, 20.2 }) < 0.05);

  // a magnetic variation turns the open leg: 090 magnetic + 10 east = 100 true
  const auto turned = build_route_path_cai(ap, *ils, "", "", 10.0);
  for (const auto& s : turned.segments)
    if (s.transition->legs[s.leg_index].path_term == "CA")
      CHECK(mx::engine::bearing_deg_cai(s.points.front(), s.points.back()) == doctest::Approx(100.0).epsilon(0.01));

  // RNAV: three legs, no problems
  const auto* rnav = ap.cifp.find_cai(proc_kind::approach, "R09Y");
  REQUIRE(rnav != nullptr);
  const auto rpath = build_route_path_cai(ap, *rnav, "", "", 0.0);
  CHECK(rpath.problems.empty());
  CHECK(rpath.segments.size() == 3);

  // SID: starts at the far end of RW09 (the RW27 threshold), flies 090 (open), then ALPHA, TSV
  const auto* sid = ap.cifp.find_cai(proc_kind::sid, "TESTA1");
  REQUIRE(sid != nullptr);
  const auto spath = build_route_path_cai(ap, *sid, "RW09", "", 0.0);
  CHECK(spath.problems.empty());
  REQUIRE(spath.segments.size() == 3);
  CHECK(spath.segments[0].open);
  CHECK(nm_cai(spath.segments[0].points.front(), { 10.0, 20.0 + 5.0 / 60.0 }) < 0.05);
  CHECK(nm_cai(spath.segments[1].points.back(), { 10.1, 20.1 }) < 0.05);
  CHECK(nm_cai(spath.segments[2].points.back(), { 10.2, 20.2 }) < 0.05);
  check_connected_cai(spath);

  // STAR: TSV then BRAVO
  const auto* star = ap.cifp.find_cai(proc_kind::star, "BRAVO2");
  REQUIRE(star != nullptr);
  const auto tpath = build_route_path_cai(ap, *star, "", "TSV", 0.0);
  CHECK(tpath.problems.empty());
  REQUIRE(tpath.end.has_value());
  CHECK(nm_cai(*tpath.end, { 10.3, 20.3 }) < 0.05);
}

TEST_CASE("nav: leg paths, arcs, procedure turn, DME and radial legs (build 50)")
{
  const auto  ap = placed_cai(k_cifp_arcs);
  const auto* v  = ap.cifp.find_cai(proc_kind::approach, "V27");
  REQUIRE(v != nullptr);
  const auto path = build_route_path_cai(ap, *v, "", "ARC", 0.0);
  for (const auto& p : path.problems)
    MESSAGE(p);
  CHECK(path.problems.empty());
  check_connected_cai(path);
  const geo_point tsv{ 10.2, 20.2 };
  int             found = 0;
  for (const auto& s : path.segments)
  {
    const auto& leg = s.transition->legs[s.leg_index];
    if (leg.path_term == "AF")
    {
      ++found;
      CHECK(s.points.size() > 20);   // half a circle, a point every 5 degrees
      for (std::size_t i = 1; i < s.points.size(); ++i)
        CHECK(nm_cai(s.points[i], tsv) == doctest::Approx(8.4).epsilon(0.04));
      CHECK(nm_cai(s.points.back(), { 10.3, 20.3 }) < 0.3);
    }
    if (leg.path_term == "RF")
    {
      ++found;
      for (const auto& p : s.points)
        CHECK(nm_cai(p, tsv) == doctest::Approx(nm_cai({ 10.1, 20.1 }, tsv)).epsilon(0.03));
      // a left turn from BRAVO (north-east of TSV) goes by the north-west
      bool north_west = false;
      for (const auto& p : s.points)
        north_west = north_west || (p.lat > 10.25 && p.lon < 20.15);
      CHECK(north_west);
    }
    if (leg.path_term == "PI")
    {
      ++found;
      CHECK(s.points.size() > 10);
      CHECK_FALSE(s.missed);
    }
    if (leg.path_term == "FD")
    {
      ++found;
      CHECK(nm_cai(s.points.back(), tsv) == doctest::Approx(25.0).epsilon(0.01));
    }
    if (leg.path_term == "VR")
    {
      ++found;
      CHECK(s.missed);
      CHECK_FALSE(s.open);
      CHECK(mx::engine::bearing_deg_cai(tsv, s.points.back()) == doctest::Approx(300.0).epsilon(0.005));
    }
  }
  CHECK(found == 5);

  // a leg whose fix is missing: a problem, not a crash
  const auto bad = placed_cai("APPCH:010,R,R27, ,NOFIX,ZZ,P,C,E   , ,   ,IF, , , , , , , , , , , , , , , , , ,   , , , , ,0,N,S;\n");
  const auto* r  = bad.cifp.find_cai(proc_kind::approach, "R27");
  REQUIRE(r != nullptr);
  const auto bpath = build_route_path_cai(bad, *r, "", "", 0.0);
  CHECK(bpath.problems.size() == 1);
  CHECK(bpath.segments.empty());
}

TEST_CASE("nav: limits as a chart writes them (build 51)")
{
  const auto  a    = read_cifp_text_cai("XQTS", k_cifp);
  const auto* star = a.find_cai(proc_kind::star, "BRAVO2");
  REQUIRE(star != nullptr);
  CHECK(altitude_text_cai(star->transitions[0].legs[1]) == "FL120/8000");
  const auto* sid = a.find_cai(proc_kind::sid, "TESTA1");
  REQUIRE(sid != nullptr);
  CHECK(altitude_text_cai(sid->transitions[0].legs[0]) == "500+");
  CHECK(altitude_text_cai(sid->transitions[0].legs[1]).empty());
  CHECK(speed_text_cai(sid->transitions[0].legs[2]) == "250-");
  CHECK(altitude_text_cai(a.find_cai(proc_kind::approach, "I09")->final_cai()->legs[1]) == "2500");
}

TEST_CASE("nav: legs in plain words for the plate (build 52)")
{
  const auto  a   = read_cifp_text_cai("XQTS", k_cifp);
  const auto* fin = a.find_cai(proc_kind::approach, "I09")->final_cai();
  REQUIRE(fin != nullptr);
  CHECK(leg_text_cai(fin->legs[0]) == "Start at CHARL");
  CHECK(leg_text_cai(fin->legs[1]) == "Course 090 to DELTA");
  CHECK(leg_text_cai(fin->legs[3]) == "Turn right, climb on course 090 to 1500+ ft");
  CHECK(leg_text_cai(fin->legs[4]) == "Direct to TSV");
  CHECK(leg_text_cai(fin->legs[5]) == "Hold at TSV: inbound 270, right turns, 1.0 min");
  const auto  b  = read_cifp_text_cai("XQTS", k_cifp_arcs);
  const auto* v  = b.find_cai(proc_kind::approach, "V27");
  REQUIRE(v != nullptr);
  CHECK(leg_text_cai(v->find_cai("ARC")->legs[1]) == "Turn right, DME arc 8.4 nm TSV to BRAVO");
  CHECK(leg_text_cai(v->final_cai()->legs[2]) == "Procedure turn at ALPHA: outbound 225, right turn");
  CHECK(leg_text_cai(v->final_cai()->legs[4]) == "Heading 000 to TSV radial 300");
}

#include "core/nav/proc_profile.hpp"

TEST_CASE("nav: the profile (build 53)")
{
  const auto  ap  = placed_cai(k_cifp);
  const auto* ils = ap.cifp.find_cai(proc_kind::approach, "I09");
  REQUIRE(ils != nullptr);
  const auto path = build_route_path_cai(ap, *ils, "", "TSV", 0.0);
  const auto prof = build_profile_cai(ap, *ils, path);
  // TSV, CHARL (once, though it ends the transition and starts the final part), DELTA, RW09
  REQUIRE(prof.points.size() == 4);
  CHECK(prof.points[0].ident == "TSV");
  CHECK(prof.points[0].dist_nm == doctest::Approx(0.0));
  CHECK(prof.points[1].ident == "CHARL");
  CHECK(prof.points[1].alt_ft.value_or(0) == doctest::Approx(3000));
  CHECK(prof.points[2].faf);
  CHECK(prof.points[2].alt_ft.value_or(0) == doctest::Approx(2500));
  CHECK(prof.points[3].map);
  CHECK(prof.points[3].runway);
  CHECK(prof.points[3].dist_nm > prof.points[2].dist_nm);
  CHECK(prof.points[3].dist_nm - prof.points[2].dist_nm == doctest::Approx(nm_cai({ 10.0, 19.9 }, { 10.0, 19.0 + 55.0 / 60.0 })).epsilon(0.01));
  CHECK(prof.glide_deg.value_or(0) == doctest::Approx(3.0));
  CHECK(prof.threshold_ft.value_or(0) == 500);
  CHECK(prof.has_missed);
  CHECK(prof.total_nm == doctest::Approx(prof.points.back().dist_nm));

  // between: the lower altitude
  const auto  a    = read_cifp_text_cai("XQTS", k_cifp);
  const auto* star = a.find_cai(proc_kind::star, "BRAVO2");
  CHECK(profile_altitude_cai(star->transitions[0].legs[1]).value_or(0) == doctest::Approx(8000));
}
