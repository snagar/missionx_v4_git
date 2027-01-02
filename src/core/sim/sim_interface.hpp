#pragma once
// =====================================================================================
// core/sim/sim_interface.hpp
// Developer: Snagar.Dev
//
// Role:
//   The boundary between Mission-X and the simulator. Everything outside core/sim/
//   reads the sim through this interface, never through XPLM. This lets the same code
//   run inside X-Plane (core/sim/xplane) and in the test app and tests (core/sim/fake).
//
// Types:
//   plane_state     - the user's plane: position, height, heading, speed, on ground.
//   camera_state    - the camera (the pilot's eye, or the outside view).
//   sim_interface_cai - what any sim must give.
//
// Functions (sim_interface_cai):
//   plane_cai()       - the plane right now.
//   camera_cai()      - the camera right now.
//   wing_span_m_cai() - the plane's wing span in meters (used by plus_wing_span).
//   is_live_cai()     - true inside X-Plane; false in the fake sim (the Designer then
//                       disables "use plane / camera position" only if it wants to).
//
// Flow:
//   plugin start -> xplane_sim_cai (main thread only)  |  test app -> fake_sim_cai
//   -> passed by reference to the Designer and the engine
// Rule:
//   The X-Plane version may only be called on the main thread (CODING_STANDARD 9).
// =====================================================================================

#include "core/util/clocks.hpp"
#include "core/weather/weather_sets.hpp"
#include <optional>
#include <string>

namespace mx::sim
{

// plane_state
// Role: the user's plane at one moment.
struct plane_state
{
  double lat{ 0.0 };
  double lon{ 0.0 };
  double elev_m{ 0.0 };            // above sea level
  double agl_m{ 0.0 };             // above ground
  double heading_deg{ 0.0 };       // true heading
  double ground_speed_mps{ 0.0 };
  bool   on_ground{ false };
  double pitch_deg{ 0.0 };         // + nose up
  double roll_deg{ 0.0 };          // + right wing down
  double g_force{ 1.0 };           // normal load factor
};

// camera_state
// Role: the camera at one moment.
struct camera_state
{
  double lat{ 0.0 };
  double lon{ 0.0 };
  double elev_m{ 0.0 };            // above sea level
  double agl_m{ 0.0 };             // above ground (terrain probe under the camera)
  double heading_deg{ 0.0 };
};

// build 83: a terrain probe's answer (Generate: is a spot flat and dry enough to land?)
struct terrain_sample
{
  double elev_m{ 0.0 };     // meters above sea level
  bool   is_wet{ false };   // water
};

// sim_interface_cai
// Role: what any sim must give to Mission-X.
class sim_interface_cai
{
public:
  virtual ~sim_interface_cai() = default;

  // The plane right now.
  virtual plane_state plane_cai() const = 0;

  // The camera right now.
  virtual camera_state camera_cai() const = 0;

  // The plane's wing span in meters.
  virtual double wing_span_m_cai() const = 0;

  // True inside X-Plane; false in the fake sim.
  virtual bool is_live_cai() const = 0;

  // False until the sim has loaded a plane and the world: until then nothing is read from
  // the sim, and every read gives zero values (X-Plane logs "Position is unset" otherwise).
  virtual bool is_ready_cai() const { return true; }

  // The sim's clock in seconds; it stops while the sim is paused (the engine's timers use it).
  virtual double sim_time_sec_cai() const = 0;

  // build 79: the sim's time of day in seconds since midnight: local at the plane, and UTC.
  // Nothing when this sim has no clock (the fake sim) or is not ready.
  struct time_of_day
  {
    double local_sec{ 0.0 };
    double zulu_sec{ 0.0 };
  };
  virtual std::optional<time_of_day> time_of_day_cai() const { return std::nullopt; }
  // 116 fix4: the sim's date, day of the year 1..365 (the weather check)
  virtual std::optional<int> day_of_year_cai() const { return std::nullopt; }

  // Moves the user's plane (the mission's start). "elev_m" empty = on the ground there.
  // False when this sim cannot do it.
  // "speed_mps": for a start in the air.
  virtual bool place_plane_cai(double /*lat*/, double /*lon*/, std::optional<double> /*elev_m*/, double /*heading_deg*/, double /*speed_mps*/)
  {
    return false;
  }

  // Moves the user's plane to an airport (the sim picks where). False when it cannot.
  virtual bool place_at_airport_cai(const std::string& /*icao*/) { return false; }

  // 108: loads an X-Plane .fms flight plan (its text) into the pilot's GPS / FMS (X-Plane's own
  // units: the G1000, the GNS 430 / 530, the default FMS). False when it cannot.
  virtual bool load_fms_cai(const std::string& /*fms_text*/) { return false; }

  // build 109: the mission's start date and time (day 1..365, seconds since local midnight).
  // False when this sim cannot do it.
  // 111 fix3: "zulu" = the seconds are Zulu (set as they are), else local
  virtual bool set_date_time_cai(int /*day_of_year*/, double /*sec*/, bool /*zulu*/) { return false; }
  // 112 fix5: in two steps (a new date can change X-Plane's time-zone offset, e.g. summer time:
  // the clock is set a tick after the date, with the new offset)
  virtual bool set_date_cai(int /*day_of_year*/) { return false; }
  virtual bool set_clock_cai(double /*sec*/, bool /*zulu*/) { return false; }

  // 111 fix2: X-Plane's "Always track real date and time" puts the clock back every frame: true
  // when it was on and is now off (so a mission's start time can stay).
  virtual bool stop_real_time_cai() { return false; }
  // 114: the weather (X-Plane 12's sim/weather/region/*): read now (name, value text), and set
  // (the values, the change mode, then update_immediately); false when not all could be set
  virtual mx::weather::dataref_values read_weather_cai() const { return {}; }
  virtual bool apply_weather_cai(const mx::weather::dataref_values& /*values*/, int /*change_mode*/) { return false; }

  // 113: X-Plane loaded a plane or scenery: starts, moves and the time wait k_settle_sec sim
  // seconds (v3 waited about 5 s) so X-Plane's internals are ready
  void loaded_cai() { m_settle.loaded_cai(sim_time_sec_cai(), mx::util::os_clock_sec_cai()); }
  bool settling_cai() { return m_settle.settling_cai(sim_time_sec_cai(), mx::util::os_clock_sec_cai(), m_settle_sec); }
  void set_settle_sec_cai(double seconds) { m_settle_sec = seconds; }

private:
  mx::util::settle_gate_cai m_settle;
  double                    m_settle_sec{ mx::util::k_default_settle_sec };

public:

  // build 109: the payload (crew and cargo) and the fuel (shared over the tanks as the plane's
  // tank ratios); an empty value stays as it is. False when this sim cannot do it.
  virtual bool set_weights_cai(std::optional<double> /*payload_kg*/, std::optional<double> /*fuel_kg*/) { return false; }

  // build 42: the user's plane as a Mission-X plane type ("helos", "props", "prop_floats",
  // "turboprops", "jets", "airliner", "heavy_airliner"), guessed from the plane's
  // datarefs. "" = not known (the test app; a dataref missing).
  virtual std::string plane_type_guess_cai() const { return {}; }

  // 103: the loaded plane's name for people ("Cessna Skyhawk (C172)"). "" = not known.
  virtual std::string plane_name_cai() const { return {}; }

  // build 42: the METAR X-Plane uses for an airport (live weather). "" = none.
  virtual std::string metar_cai(const std::string& /*icao*/) const { return {}; }

  // 116 fix3: X-Plane's surface wind around the plane (its weather region; manual weather):
  // direction (true, from) and speed (kt). std::nullopt = not known. X-Plane: main thread only.
  struct surface_wind
  {
    int dir_deg{ 0 };
    int speed_kt{ 0 };
  };
  virtual std::optional<surface_wind> region_wind_cai() const { return std::nullopt; }

  // build 50: the magnetic variation at a place, degrees, east positive (true = magnetic +
  // variation). std::nullopt = not known (then the caller uses k_default_mag_var_deg).
  // X-Plane: main thread only.
  virtual std::optional<double> magnetic_variation_cai(double /*lat*/, double /*lon*/) const { return std::nullopt; }

  // build 83: the terrain at a place: its height and whether it is water. std::nullopt = not
  // known (the scenery there is not loaded, or no sim). X-Plane: main thread only.
  virtual std::optional<terrain_sample> terrain_at_cai(double /*lat*/, double /*lon*/) const { return std::nullopt; }

  // build 87: pause / go on (a plane moved into the air starts paused). X-Plane: main thread.
  virtual void set_paused_cai(bool /*paused*/) {}
};

} // namespace mx::sim
