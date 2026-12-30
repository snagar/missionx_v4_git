#pragma once
// =====================================================================================
// src/core/flightplan/vfr_route.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 106: "Make it for me: VFR" (docs/FLIGHT_PLAN_DESIGN.md 4.2), styles Navaids and Airports,
//   and the suggested VFR cruise altitude. Plain data in, plain data out (no database, no nav
//   files): the caller collects the candidates (vfr_candidates_cai's box list says where).
//
// How a route is made:
//   The corridor: points within corridor_nm_cai(distance) of the great circle From - To, ahead
//   of From and before To. From the last point, the next one is the candidate whose leg is
//   closest to k_vfr_leg_target_nm (legs up to k_vfr_leg_max_nm when a point allows it), close to
//   the line; each point is at least k_vfr_min_progress_nm further along. It ends when To is
//   within k_vfr_leg_max_nm. Same input, same route (no random choice).
//
// Functions:
//   corridor_nm_cai()        - the corridor's half width.
//   vfr_search_boxes_cai()   - the boxes along the line where candidates are looked for.
//   make_vfr_route_cai()     - one style's route (nullopt: the style found no point).
//   vfr_cruise_ft_cai()      - the suggested cruise altitude (the hemispheric rule).
//   vfr_cruise_fits_cai()    - whether an altitude follows the hemispheric rule.
//   initial_course_deg_cai() - the true course at the start of a great circle.
//   hard_surface_cai()       - an apt.dat runway surface code is asphalt or concrete.
// =====================================================================================

#include <atomic>
#include <optional>
#include <string>
#include <vector>

#include "core/flightplan/route_parser.hpp"

namespace mx::flightplan
{

inline constexpr double k_vfr_corridor_part     = 0.15;   // the corridor: 15% of the distance ...
inline constexpr double k_vfr_corridor_min_nm   = 10.0;   // ... between these
inline constexpr double k_vfr_corridor_max_nm   = 25.0;
inline constexpr double k_vfr_leg_target_nm     = 40.0;   // a waypoint about every 30-50 nm
inline constexpr double k_vfr_leg_max_nm        = 60.0;   // legs no longer than this when a point exists
inline constexpr double k_vfr_min_progress_nm   = 10.0;   // each point at least this much further along
inline constexpr double k_vfr_cross_weight      = 1.5;    // 1 nm off the line costs as much as 1.5 nm of leg error
inline constexpr double k_vfr_soft_runway_nm    = 15.0;   // Airports: a grass / dirt runway costs this much
inline constexpr int    k_vfr_max_points        = 60;     // a guard: never more points than this
inline constexpr int    k_vfr_terrain_margin_ft = 3000;   // planes: the highest field + this ...
inline constexpr int    k_vfr_helo_margin_ft    = 1500;   // helicopters: the highest field + this
inline constexpr int    k_vfr_rule_floor_ft     = 3000;   // the hemispheric rule: above 3 000 ft AGL

inline constexpr const char* k_vfr_style_navaids  = "Navaids";
inline constexpr const char* k_vfr_style_airports = "Airports";

enum class vfr_style
{
  navaids,    // VOR, VOR-DME, NDB and airports
  airports,   // airports only (land, no heliports or seaplane bases); hard runways first
};

struct vfr_candidate
{
  std::string ident;
  point_kind  kind{ point_kind::vor };   // airport, vor, ndb
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  bool        hard_runway{ false };      // airports: an asphalt or concrete runway
  int         elev_ft{ 0 };              // airports: the field elevation
};

struct vfr_box
{
  double min_lat{ 0.0 };
  double max_lat{ 0.0 };
  double min_lon{ 0.0 };
  double max_lon{ 0.0 };
};

struct vfr_option
{
  std::string                style;        // k_vfr_style_*
  std::vector<vfr_candidate> points;       // between From and To
  std::string                route_text;   // the idents, for the route box
  double                     length_nm{ 0.0 };
  int                        highest_field_ft{ 0 };   // From, To and the airports on the way
};

double               corridor_nm_cai(double distance_nm);
std::vector<vfr_box> vfr_search_boxes_cai(double from_lat, double from_lon, double to_lat, double to_lon);
// from / to: the airports (their elevations count for highest_field_ft). stop: Cancel or the
// time limit (then nullopt).
std::optional<vfr_option> make_vfr_route_cai(const vfr_candidate& from, const vfr_candidate& to, const std::vector<vfr_candidate>& candidates,
                                             vfr_style style, const std::atomic<bool>* stop = nullptr);

double initial_course_deg_cai(double from_lat, double from_lon, double to_lat, double to_lon);
// magnetic_course_deg: 0-360. Planes: the highest field + 3 000 ft, up to the next altitude of the
// rule (east 0-179: odd thousands + 500; west 180-359: even thousands + 500). Helicopters: the
// highest field + 1 500 ft, up to the next 500 (below 3 000 ft AGL the rule does not apply).
int  vfr_cruise_ft_cai(double magnetic_course_deg, int highest_field_ft, bool helicopter);
// true when the altitude is not under the rule (below 3 000 ft above the highest field) or follows it
bool vfr_cruise_fits_cai(int cruise_ft, double magnetic_course_deg, int highest_field_ft);
bool hard_surface_cai(int apt_dat_surface);

} // namespace mx::flightplan
