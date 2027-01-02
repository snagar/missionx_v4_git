#pragma once
// =====================================================================================
// core/sim/xplane/xplane_sim.hpp
// Developer: Snagar.Dev
//
// Role:
//   The X-Plane implementation of the sim interface and of the 3D object library
//   lookup. This folder is the ONLY place in Mission-X that calls XPLM.
//   Main thread only.
//
// Functions:
//   plane_cai()        - reads the plane datarefs.
//   camera_cai()       - reads the camera, converts it to lat/lon, probes the terrain.
//   wing_span_m_cai()  - reads the wing span dataref.
//   is_live_cai()      - always true.
//   find_virtual_cai() - XPLMLookupObjects: is this a virtual path in the library?
//
// Flow:
//   plugin start -> xplane_sim_cai (looks up the datarefs once) -> Designer / engine
//   -> plugin stop -> destroyed (frees the terrain probe)
//
// Note:
//   The datarefs are looked up with a small private helper for now. The general
//   DataRef layer (rewritten from the developer's own dataref reader class) will
//   replace it.
// =====================================================================================

#include <memory>
#include <string>

#include "core/mission/io/paths.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::sim
{

// Terrain probes start this high (meters above sea level) and look down: higher than any
// terrain, so the probe never starts under the ground (FIXES E1).
inline constexpr double k_probe_start_m = 10000.0;
// build 91: the second probe starts this far above the ground the first one found. The local
// frame's "down" leans away from the vertical far from its centre (about 1 m sideways per 1 km
// of height at 64 km out); from 10 km up the first probe can land tens of metres beside the
// point, so its height is only a first guess (objects floated about a metre on a road).
inline constexpr double k_probe_near_m  = 50.0;

// build 91: the ground under (lat, lon) in two probes (from high up, then from just above
// the ground there). False = no terrain there (the scenery is not loaded).
bool probe_ground_two_step_cai(void* probe, double lat, double lon, double& elev_m, bool* is_wet = nullptr);


// xplane_sim_cai
// Role: the real sim (see the file comment).
class xplane_sim_cai : public sim_interface_cai, public mx::mission::io::object_finder_cai
{
public:
  // Looks up the datarefs and creates the terrain probe.
  xplane_sim_cai();

  // Frees the terrain probe.
  ~xplane_sim_cai() override;

  xplane_sim_cai(const xplane_sim_cai&)            = delete;
  xplane_sim_cai& operator=(const xplane_sim_cai&) = delete;

  // Reads the plane datarefs.
  plane_state plane_cai() const override;

  // Reads the camera, converts it to lat/lon, and probes the terrain under it.
  camera_state camera_cai() const override;

  // Reads the wing span.
  double wing_span_m_cai() const override;

  // Always true.
  bool is_live_cai() const override { return true; }

  // Ready once the world is loaded: the plugin calls set_ready_cai() on the first frame
  // (flight loops only run in a running sim) or on XPLM_MSG_SCENERY_LOADED. Until then no
  // dataref, camera, coordinate or probe call is made.
  bool is_ready_cai() const override { return m_ready; }
  void set_ready_cai() { m_ready = true; }

  // sim/time/total_running_time_sec (stops while paused).
  double sim_time_sec_cai() const override;
  std::optional<time_of_day> time_of_day_cai() const override;   // build 79: sim/time/local_time_sec, zulu_time_sec

  // XPLMPlaceUserAtLocation; on the ground: the terrain height + 0.5 m, speed 0.
  bool place_plane_cai(double lat, double lon, std::optional<double> elev_m, double heading_deg, double speed_mps) override;

  // XPLMPlaceUserAtAirport (X-Plane picks the runway).
  bool place_at_airport_cai(const std::string& icao) override;
  bool load_fms_cai(const std::string& fms_text) override;   // 108
  bool set_date_time_cai(int day_of_year, double sec, bool zulu) override;
  bool set_date_cai(int day_of_year) override;            // 112 fix5
  bool set_clock_cai(double sec, bool zulu) override;     // 112 fix5
  bool stop_real_time_cai() override;
  mx::weather::dataref_values read_weather_cai() const override;   // 114
  std::optional<surface_wind> region_wind_cai() const override;   // 116 fix3
  std::optional<int>          day_of_year_cai() const override;   // 116 fix4
  bool apply_weather_cai(const mx::weather::dataref_values& values, int change_mode) override;   // 111 fix2: sim/time/use_system_time   // 109: sim/time/local_date_days, local_time_sec
  bool set_weights_cai(std::optional<double> payload_kg, std::optional<double> fuel_kg) override;   // 109: m_fixed, m_fuel[]

  // True when the path is a virtual path in X-Plane's library.
  bool find_virtual_cai(const std::string& virtual_path) const override;

  // build 42: helicopter / seaplane metadata (X-Plane 12), engine type, max weight.
  std::string plane_type_guess_cai() const override;

  // 103: acf_ui_name (or acf_descrip) and acf_ICAO.
  std::string plane_name_cai() const override;

  // build 42: XPLMGetMETARForAirport (XPLM400); "" when live weather has none.
  std::string metar_cai(const std::string& icao) const override;

  // build 50: XPLMGetMagneticVariation (XPLM300, main thread).
  std::optional<double> magnetic_variation_cai(double lat, double lon) const override;

  // build 83: XPLMProbeTerrainXYZ from above the place (main thread); nullopt when the scenery
  // there is not loaded
  std::optional<terrain_sample> terrain_at_cai(double lat, double lon) const override;

  // build 87: sim/time/paused; pause_toggle when it is not as asked
  void set_paused_cai(bool paused) override;

private:
  struct impl;                     // dataref handles and the probe; keeps XPLM out of this header
  std::unique_ptr<impl> m_impl;
  bool m_ready{ false };
};

} // namespace mx::sim
