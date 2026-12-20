#pragma once
// =====================================================================================
// core/nav/proc_path.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 50: the shape of a procedure on the map. Each CIFP leg ("path and terminator")
//   becomes a line of points (lat / lon), the way a chart draws it:
//     IF               a start point (no line)
//     TF, CF           a straight line to the fix
//     DF               a turn (when the leg says left / right), then straight to the fix
//     FC, FD, CD, VD   along a course, for a distance / until a DME distance
//     VR, CR           along a heading / course until a radial of a navaid
//     RF               an arc around a centre fix, to the fix
//     AF               a DME arc around a navaid, to the fix
//     HM, HA, HF       a holding pattern (racetrack) at the fix
//     PI               a procedure turn (out, 45 degrees off, back)
//     VA, CA, FA, VM, FM, VI, CI
//                      a short line along the heading / course, marked "open": its end
//                      depends on the plane (an altitude, ATC vectors, an intercept)
//   Courses in the CIFP are magnetic: true = magnetic + variation (east positive). The
//   variation comes from the caller (X-Plane's, on the main thread).
//
//   This is a drawing, not an FMS: legs meet at the fixes as on a chart (no fly-by
//   curves); turns use a fixed speed (k_path_*_speed_kt) and bank (k_path_bank_deg);
//   open legs use a fixed length (k_open_leg_nm).
//
// Functions:
//   build_transition_path_cai() - one transition's legs (the map draws each one).
//   procedure_route_cai()       - the transitions a flight takes, in order (SID: runway,
//                                  common, en-route; STAR: en-route, common, runway;
//                                  approach: its transition, then the final part).
//   build_route_path_cai()      - those transitions as one connected path.
//   turn_radius_nm_cai()        - the turn radius at a speed and bank.
// =====================================================================================

#include <optional>
#include <string>
#include <vector>

#include "core/engine/geo.hpp"
#include "core/nav/procedures.hpp"

namespace mx::nav
{

inline constexpr double k_default_mag_var_deg       = 0.0;     // when the sim does not know it
inline constexpr double k_path_approach_speed_kt    = 180.0;   // turn size on approaches
inline constexpr double k_path_terminal_speed_kt    = 210.0;   // turn size on SIDs / STARs
inline constexpr double k_path_bank_deg             = 25.0;
inline constexpr double k_open_leg_nm               = 3.0;     // VA / CA / VM / VI ... drawn this long
inline constexpr double k_hold_default_minutes      = 1.0;     // a hold with no time / distance
inline constexpr double k_pt_default_outbound_nm    = 5.0;     // a procedure turn with no distance
inline constexpr double k_path_arc_step_deg         = 5.0;     // arcs and turns: a point every 5 degrees
inline constexpr double k_path_long_leg_step_nm     = 10.0;    // long straight legs: a point every 10 nm (great circle)
inline constexpr double k_path_search_max_nm        = 60.0;    // FD / CD / VR ...: search this far along the course

using geo_point = mx::engine::geo_point;

struct path_segment
{
  std::vector<geo_point> points;          // the line (2 or more points; 1 for an IF)
  std::size_t            leg_index{ 0 };  // in its transition's legs
  const proc_transition* transition{ nullptr };
  bool                   open{ false };   // ends where the plane decides (draw dashed / arrow)
  bool                   missed{ false }; // part of the missed approach (after the MAP)
  bool                   hold{ false };   // a holding pattern
};

struct proc_path
{
  std::vector<path_segment> segments;
  std::vector<std::string>  problems;     // legs that could not be drawn ("TSV HM: fix not found")
  std::optional<geo_point>  end;          // where the path ends (the next part starts there)
  std::optional<double>     end_track_deg;
};

double turn_radius_nm_cai(double speed_kt, double bank_deg = k_path_bank_deg);

// One transition. "start" / "start_track_deg": where the plane is when it begins (from the
// part before); without it the first leg's fix (or, for a SID runway transition, the end of
// that runway) is the start.
proc_path build_transition_path_cai(const airport_procedures& ap, const procedure& p, const proc_transition& t, double mag_var_deg,
                                    std::optional<geo_point> start = std::nullopt, std::optional<double> start_track_deg = std::nullopt);

// runway: "RW09" (SID / STAR; "" = the first one); enroute: the en-route transition of a
// SID / STAR, or the approach transition ("" = none).
std::vector<const proc_transition*> procedure_route_cai(const procedure& p, const std::string& runway, const std::string& enroute);
proc_path build_route_path_cai(const airport_procedures& ap, const procedure& p, const std::string& runway, const std::string& enroute,
                               double mag_var_deg);

} // namespace mx::nav
