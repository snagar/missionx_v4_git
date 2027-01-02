#pragma once
// =====================================================================================
// core/sim/fake/fake_sim.hpp
// Developer: Snagar.Dev
//
// Role:
//   A sim without X-Plane, for tests and the test app. Every value is plain data that
//   the test (or a "fake sim" panel in the test app) sets directly. It also acts as the
//   X-Plane library for 3D objects: a set of virtual paths that "exist".
//
// Functions:
//   plane_cai() / camera_cai() / wing_span_m_cai() / is_live_cai() - see sim_interface.
//   find_virtual_cai() - true for paths added to m_virtual_paths.
//
// Flow:
//   test / test app -> set m_plane, m_camera, ... -> code under test reads them
// =====================================================================================

#include <set>
#include <string>

#include "core/mission/io/paths.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::sim
{

// fake_sim_cai
// Role: a sim made of plain values (see the file comment).
class fake_sim_cai : public sim_interface_cai, public mx::mission::io::object_finder_cai
{
public:
  // The plane right now (m_plane).
  plane_state plane_cai() const override { return m_plane; }

  // 103 fix2: the plane's name for the Flight plan page
  std::string plane_name_cai() const override { return "Fake plane (C172)"; }

  // 108: the last .fms text "loaded into the GPS" (the tests and the test app)
  bool load_fms_cai(const std::string& fms_text) override
  {
    m_loaded_fms = fms_text;
    return !fms_text.empty();
  }
  std::string m_loaded_fms;

  // build 109: what a mission's start set (the tests and the test app)
  bool set_date_time_cai(int day_of_year, double sec, bool zulu) override
  {
    m_set_day       = day_of_year;
    m_set_local_sec = sec;
    m_set_zulu      = zulu;
    return true;
  }
  bool set_date_cai(int day_of_year) override
  {
    m_set_day = day_of_year;
    return true;
  }
  bool set_clock_cai(double sec, bool zulu) override
  {
    m_set_local_sec = sec;
    m_set_zulu      = zulu;
    return true;
  }
  bool                  m_set_zulu{ false };
  bool set_weights_cai(std::optional<double> payload_kg, std::optional<double> fuel_kg) override
  {
    m_set_payload_kg = payload_kg;
    m_set_fuel_kg    = fuel_kg;
    return true;
  }
  mx::weather::dataref_values read_weather_cai() const override { return m_weather_now; }   // 114
  std::optional<surface_wind> region_wind_cai() const override { return m_region_wind; }    // 116 fix3
  std::optional<surface_wind> m_region_wind;
  bool apply_weather_cai(const mx::weather::dataref_values& values, int change_mode) override
  {
    m_set_weather     = values;
    m_set_change_mode = change_mode;
    return true;
  }
  mx::weather::dataref_values m_weather_now;
  std::optional<mx::weather::dataref_values> m_set_weather;
  int                         m_set_change_mode{ -1 };
  bool stop_real_time_cai() override
  {
    const bool was = m_real_time;
    m_real_time    = false;
    return was;
  }
  bool                  m_real_time{ false };   // 111 fix2: "track real date and time"
  int                   m_set_day{ 0 };
  double                m_set_local_sec{ -1.0 };
  std::optional<double> m_set_payload_kg;
  std::optional<double> m_set_fuel_kg;

  // The camera right now (m_camera).
  camera_state camera_cai() const override { return m_camera; }

  // The wing span (m_wing_span_m).
  double wing_span_m_cai() const override { return m_wing_span_m; }

  // Always false: this is not X-Plane.
  bool is_live_cai() const override { return false; }

  // Moves the fake plane (on the ground unless "elev_m" is given).
  bool place_plane_cai(double lat, double lon, std::optional<double> elev_m, double heading_deg, double speed_mps) override
  {
    m_plane.lat         = lat;
    m_plane.lon         = lon;
    m_plane.heading_deg = heading_deg;
    m_plane.on_ground   = !elev_m;
    m_plane.agl_m       = elev_m ? 300.0 : 0.0;
    m_plane.ground_speed_mps = speed_mps;
    return true;
  }

  // m_time_sec: tests and the test app move it.
  double sim_time_sec_cai() const override { return m_time_sec; }

  // build 50: a fixed variation for the test app and the tests (east positive)
  std::optional<double> magnetic_variation_cai(double /*lat*/, double /*lon*/) const override { return m_mag_var_deg; }
  std::optional<double> m_mag_var_deg{ 0.0 };

  // build 83: the terrain everywhere (tests, the test app); nullopt = not known
  std::optional<terrain_sample> terrain_at_cai(double /*lat*/, double /*lon*/) const override { return m_terrain; }
  std::optional<terrain_sample> m_terrain;

  // build 87: the fake pause (the test app's Fake sim window may show it)
  void set_paused_cai(bool paused) override { m_paused = paused; }
  bool m_paused{ false };

  // True for a path in m_virtual_paths.
  bool find_virtual_cai(const std::string& virtual_path) const override
  {
    return m_virtual_paths.count(virtual_path) != 0;
  }

  // The values, set directly by tests and the test app.
  plane_state           m_plane{ 35.0333, -85.2062, 208.2, 0.0, 18.0, 0.0, true };  // KCHA
  camera_state          m_camera{ 35.0334, -85.2061, 210.0, 1.8, 18.0 };
  double                m_wing_span_m{ 11.0 };                                         // C172
  double                m_time_sec{ 0.0 };
  std::set<std::string> m_virtual_paths;
};

} // namespace mx::sim
