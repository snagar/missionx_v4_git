#pragma once
// =====================================================================================
// core/engine/flight_session.hpp
// Developer: Snagar.Dev
//
// Role:
//   Owns the mission being flown (one at a time): the Designer's "Test fly" and, later,
//   the user screens start it here; the flight loop updates it; the Mission window shows
//   it. No UI and no X-Plane calls.
//
// Functions:
//   start_cai()        - flies a copy of a mission (a running one is stopped first).
//   stop_cai()         - stops it (the window still shows the result).
//   clear_cai()        - forgets it (the window closes).
//   update_cai()       - one engine step (main thread, each frame).
//   runner_cai()       - the engine, or nullptr.
//   take_show_request_cai() - true once after a start: the host shows the Mission window.
//   is_test_cai()      - true when it came from the Designer.
//   scene_ptr_cai()    - the 3D objects (nullptr without an object backend).
//   save_checkpoint_cai() - writes the flight to <saves>/<mission>_<time>.json.
//   restore_cai()      - flies a mission from a checkpoint (plane, datarefs, engine state).
//   set_sound_cai()    - the sound backend and volume for message sounds (nullptr = silent).
//   sound_ptr_cai()    - the message sound player of the current flight (or nullptr).
// =====================================================================================

#include <filesystem>
#include <cstdint>
#include <memory>

#include "core/engine/runner.hpp"
#include "core/engine/checkpoint.hpp"
#include "core/engine/scene.hpp"
#include "core/sim/dataref.hpp"
#include "core/sound/sound_player.hpp"
#include "core/log/log.hpp"
#include "core/mission/io/paths.hpp"
#include "core/util/utf8_path.hpp"
#include "core/util/status_board.hpp"   // 111
#include <algorithm>
#include <cmath>
#include <fmt/format.h>

namespace mx::engine
{

// build 86 fix4: a generated mission's plan is next to it: <mission file name>.plan
// (core/generate: k_generate_plan_extension; not ".json", so the Missions list skips it)
inline constexpr const char* k_generated_plan_extension = ".plan";

// flight_session_cai
// Role: the mission being flown (see the file comment).
class flight_session_cai
{
public:
  // "objects" and "finder" may be nullptr (no 3D objects then).
  explicit flight_session_cai(mx::sim::sim_interface_cai& sim, mx::sim::object_backend_cai* objects = nullptr,
                              const mx::mission::io::object_finder_cai* finder = nullptr)
    : m_sim(sim), m_objects(objects), m_finder(finder)
  {
  }

  ~flight_session_cai() { clear_cai(); }

  void set_sound_cai(mx::sound::sound_backend_cai* backend, double volume)
  {
    m_sound  = backend;
    m_volume = volume;
  }
  // build 97: reading messages aloud (the host's speech, and the pilot's setting)
  std::function<void(const std::string& text)> speak;
  std::function<bool()>                        read_aloud;
  std::function<double()>                      marker_show_m;   // build 98: the setting (metres)

  // build 109 (111: moved here from the user panel): the mission's start date and time, payload and
  // fuel, when it sets them
  void apply_start_setup_cai(const mx::mission::mission& m)
  {
    auto& board = mx::util::status_board_instance_cai();
    if (m.info.start_time)
    {
      const double local_sec = m.info.start_time->hour * 3600.0 + m.info.start_time->minute * 60.0;
      if (m_sim.stop_real_time_cai())   // 111 fix2: else X-Plane puts the clock back at once
      {
        LOG_INFO("flight: start time: X-Plane's 'track real date and time' turned off");
        board.info_cai("X-Plane's \"track real date and time\" was turned off so the mission's start time applies.");
      }
      const bool zulu = m.info.start_time->zulu.value_or(false);   // 111 fix3
      // 112 fix5: the date now, the clock on the next tick (a new date can change X-Plane's
      // time-zone offset: summer time; the clock then follows the new offset)
      const bool done = m_sim.set_date_cai(m.info.start_time->day_of_year);
      if (done)
      {
        m_time_check_zulu   = zulu;
        m_time_check_sec    = local_sec;
        m_clock_pending     = true;
        m_time_check_at     = -1.0;
        m_clock_corrections = 0;
      }
      LOG_INFO("flight: start time: day {} {:02}:{:02} {} ({})", m.info.start_time->day_of_year, m.info.start_time->hour, m.info.start_time->minute,
               zulu ? "Zulu" : "local", done ? "set" : "this sim cannot set it");
      if (!done)
        board.warn_cai("The mission's start time could not be set.");
    }
    // 114: the weather, on the next tick (after the date; X-Plane's weather follows the time)
    m_weather_pending = m.info.weather.has_value();
    if (m.start.payload_kg || m.start.fuel_kg)
    {
      const bool done = m_sim.set_weights_cai(m.start.payload_kg, m.start.fuel_kg);
      LOG_INFO("flight: start weights: payload {}, fuel {} ({})", m.start.payload_kg ? fmt::format("{:.0f} kg", *m.start.payload_kg) : std::string("as it is"),
               m.start.fuel_kg ? fmt::format("{:.0f} kg", *m.start.fuel_kg) : std::string("as it is"), done ? "set" : "not all could be set");
      if (!done)
        board.warn_cai("The mission's payload or fuel could not be set.");
    }
  }

  // 111 fix2: did X-Plane keep the start time? (read back after some frames; a few minutes off is fine)
  static constexpr double k_time_check_after_sec = 1.5;   // 112: the loop ticks once a second
  static constexpr double k_time_tolerance_sec = 600.0;
  double                  m_time_check_sec{ 0.0 };
  bool                    m_time_check_zulu{ false };
  bool                    m_clock_pending{ false };   // 112 fix5
  bool                    m_weather_pending{ false };   // 114
  int                     m_clock_corrections{ 0 };
  double                  m_time_check_at{ -1.0 };

  void check_start_time_cai()
  {
    if (m_time_check_at < 0.0 || m_sim.sim_time_sec_cai() < m_time_check_at)
      return;
    m_time_check_at = -1.0;
    const auto now = m_sim.time_of_day_cai();
    if (!now)
      return;
    const double shown = m_time_check_zulu ? now->zulu_sec : now->local_sec;
    double       off   = std::abs(shown - m_time_check_sec);
    off        = std::min(off, 86400.0 - off);   // across midnight
    const auto text_cai = [](double sec) {
      const int minute = static_cast<int>(sec / 60.0);
      return fmt::format("{:02}:{:02}", (minute / 60) % 24, minute % 60);
    };
    // 112 fix5: a whole number of hours off (an offset X-Plane changed late): set the clock once more
    const double hours = off / 3600.0;
    if (off > k_time_tolerance_sec && std::abs(hours - std::round(hours)) * 3600.0 <= k_time_tolerance_sec && m_clock_corrections == 0)
    {
      ++m_clock_corrections;
      LOG_INFO("flight: start time: {:.0f} hour(s) off: the clock is set again", std::round(hours));
      if (m_sim.set_clock_cai(m_time_check_sec, m_time_check_zulu))
        m_time_check_at = m_sim.sim_time_sec_cai() + k_time_check_after_sec;
      return;
    }
    if (off <= k_time_tolerance_sec)
      LOG_INFO("flight: start time kept: {} local", text_cai(shown));
    else
    {
      LOG_WARN("flight: X-Plane did not keep the start time (asked {}, it shows {})", text_cai(m_time_check_sec), text_cai(shown));
      mx::util::status_board_instance_cai().warn_cai(fmt::format("X-Plane did not keep the start time (asked {}, it shows {}).", text_cai(m_time_check_sec), text_cai(shown)));
    }
  }

  // "mission_file": for checkpoints (empty = <folder>/mission.json).
  void start_cai(const mx::mission::mission& m, const std::filesystem::path& mission_folder, bool is_test,
                 const std::filesystem::path& mission_file = {})
  {
    m_last_slot = 0;   // 102 fix4: no Save yet in this flight
    prepare_cai(m, mission_folder, is_test, mission_file);
    LOG_INFO("flight: start '{}'{}", m.info.id, is_test ? " (test fly)" : "");
    apply_start_setup_cai(m);   // 111: every start (the Missions page, the Designer's Fly)
    m_runner->start_cai();
    if (m_scene)
      m_scene->place_mission_items_cai();
  }

  // Writes a checkpoint. Returns the file ("" + "error" on failure).
  // 102 fix4: the slot the last Save wrote (0: none since this flight started)
  int last_checkpoint_slot_cai() const { return m_last_slot; }
  std::filesystem::path save_checkpoint_cai(const std::filesystem::path& saves_folder, mx::sim::dataref_registry_cai* datarefs, std::string& error)
  {
    if (!m_runner)
    {
      error = "no mission is flown";
      return {};
    }
    checkpoint_file c;
    c.mission_id    = m_runner->mission_cai().info.id;
    c.mission_title = m_runner->mission_cai().info.title;
    c.mission_file  = mx::util::to_utf8_cai(m_mission_file);
    c.saved_at      = now_text_cai();
    c.plane         = m_sim.plane_cai();
    c.runner        = m_runner->checkpoint_cai();
    if (datarefs != nullptr)
      for (const auto& name : k_plane_datarefs)
        if (auto* d = datarefs->get_cai(name); d != nullptr && d->is_found_cai())
          c.datarefs[name] = d->numbers_cai();
    // 102 fix4: the mission's next slot (an empty one, else the oldest)
    const int  slot = next_checkpoint_slot_cai(saves_folder, c.mission_id);
    const auto file = checkpoint_slot_file_cai(saves_folder, c.mission_id, slot);
    {
      std::error_code folder_error;
      std::filesystem::create_directories(file.parent_path(), folder_error);
    }
    m_last_slot = slot;
    // build 86 fix4: a generated mission (its plan "generate.json" next to it) is one slot that
    // the next Generate replaces: the checkpoint keeps its own copy of both, in a folder named
    // after the checkpoint's slot (replaced with it), and points at that copy
    if (const auto plan = std::filesystem::path(m_mission_file).replace_extension(k_generated_plan_extension); std::filesystem::is_regular_file(plan))
    {
      std::error_code copy_error;
      const auto      copy_folder = file.parent_path() / file.stem();
      std::filesystem::remove_all(copy_folder, copy_error);   // the slot's old copy
      copy_error.clear();
      std::filesystem::create_directories(copy_folder, copy_error);
      std::filesystem::copy_file(m_mission_file, copy_folder / m_mission_file.filename(), std::filesystem::copy_options::overwrite_existing, copy_error);
      if (!copy_error)
        std::filesystem::copy_file(plan, copy_folder / plan.filename(), std::filesystem::copy_options::overwrite_existing, copy_error);
      if (copy_error)
      {
        error = "could not copy the generated mission: " + copy_error.message();
        return {};
      }
      c.mission_file = mx::util::to_utf8_cai(copy_folder / m_mission_file.filename());
      LOG_INFO("flight: the generated mission is copied with the checkpoint: {}", mx::util::to_utf8_cai(copy_folder));
    }
    if (!mx::engine::save_checkpoint_cai(file, c, error))
      return {};
    LOG_INFO("flight: checkpoint saved: {}", mx::util::to_utf8_cai(file));
    return file;
  }

  // Flies "m" from a checkpoint: the plane goes back where it was, then the datarefs, then the engine.
  void restore_cai(const mx::mission::mission& m, const std::filesystem::path& mission_file, const checkpoint_file& c,
                   mx::sim::dataref_registry_cai* datarefs)
  {
    m_last_slot = 0;   // 102 fix4: no Save yet in this flight
    const auto& p = c.plane;
    m_sim.place_plane_cai(p.lat, p.lon, p.on_ground ? std::nullopt : std::optional<double>(p.elev_m), p.heading_deg, p.ground_speed_mps);
    if (datarefs != nullptr)
      for (const auto& [name, values] : c.datarefs)
        if (auto* d = datarefs->get_cai(name))
          d->set_numbers_cai(values);
    prepare_cai(m, mx::mission::io::pack_folder_cai(mission_file), false, mission_file);
    LOG_INFO("flight: restore '{}' from {}", m.info.id, c.saved_at);
    m_runner->restore_cai(c.runner);
    if (m_scene)
    {
      m_scene->place_mission_items_cai();
      m_scene->place_done_legs_cai();   // build 89: the legs done keep their objects and target markers
    }
  }

private:
  // A new runner with its scene and sound player (not started yet).
  void prepare_cai(const mx::mission::mission& m, const std::filesystem::path& mission_folder, bool is_test,
                   const std::filesystem::path& mission_file)
  {
    clear_cai();
    m_mission_file = mission_file.empty() ? mission_folder / "mission.json" : mission_file;
    m_runner       = std::make_unique<mission_runner_cai>(m, m_sim, mission_folder);
    ++m_run_number;   // 102 fix16
    m_is_test      = is_test;
    m_show_request = true;
    if (m_objects != nullptr)
    {
      m_scene = std::make_unique<scene_cai>(*m_objects, m_finder, mx::mission::io::folders_for_file_cai(mission_folder / "mission.json"), *m_runner);
      m_scene->attach_cai();
    }
    if (m_sound != nullptr)
    {
      m_player = std::make_unique<mx::sound::sound_player_cai>(*m_sound, mx::mission::io::folders_for_file_cai(mission_folder / "mission.json").root_dir,
                                                               m_volume);
      m_player->speak      = speak;        // build 97
      m_player->read_aloud = read_aloud;
      m_player->attach_cai(*m_runner);
    }
  }

public:

  void stop_cai()
  {
    if (m_runner && !m_runner->is_finished_cai())
      m_runner->stop_cai();
  }

  void clear_cai()
  {
    m_last_slot = 0;   // 102 fix4: no Save yet in this flight
    m_player.reset();  // before the runner: both hold references to it
    m_scene.reset();
    m_runner.reset();
  }

  void update_cai()
  {
    if (m_clock_pending)   // 112 fix5: the clock, a tick after the date
    {
      m_clock_pending = false;
      if (m_sim.set_clock_cai(m_time_check_sec, m_time_check_zulu))
        m_time_check_at = m_sim.sim_time_sec_cai() + k_time_check_after_sec;   // 111 fix2: read back a moment later
    }
    if (m_weather_pending)   // 114: the mission's weather, after the date and clock
    {
      m_weather_pending = false;
      const auto* m     = m_runner ? &m_runner->mission_cai() : nullptr;
      if (m != nullptr && m->info.weather)
      {
        const auto& wx   = *m->info.weather;
        const bool  done = m_sim.apply_weather_cai(wx.values, wx.change_mode);
        LOG_INFO("flight: weather: {} ({} datarefs, change mode {}) {}", wx.name, wx.values.size(), wx.change_mode, done ? "set" : "not all could be set");
        if (!done)
          mx::util::status_board_instance_cai().warn_cai("The mission's weather could not be set.");
      }
    }
    check_start_time_cai();   // 111 fix2
    if (m_runner)
      m_runner->update_cai();
    if (m_scene)
    {
      if (marker_show_m)
      {
        m_scene->set_marker_show_distance_cai(marker_show_m());   // build 98: a change applies at once
        if (m_runner)
          m_runner->update_search_hint_cai(marker_show_m());       // build 98: "start looking"
      }
      m_scene->update_cai();
    }
    if (m_player)
      m_player->update_cai();
  }

  mx::sound::sound_player_cai* sound_ptr_cai() { return m_player.get(); }

  scene_cai* scene_ptr_cai() { return m_scene.get(); }

  mission_runner_cai* runner_cai() { return m_runner.get(); }
  // 102 fix16: counts the runs started (Fly, Generate, a checkpoint, a restart): a new number = a new run
  [[nodiscard]] std::uint64_t run_number_cai() const { return m_run_number; }
  bool                is_test_cai() const { return m_is_test; }

  // build 89 fix1: the mission file being flown ("" = none, or not from a file)
  const std::filesystem::path& mission_file_cai() const { return m_mission_file; }
  // the mission flown now comes from this pack folder (delete refuses it)
  bool flies_from_cai(const std::filesystem::path& folder) const
  {
    if (m_runner == nullptr || m_runner->is_finished_cai() || m_mission_file.empty())
      return false;
    std::error_code error;
    return std::filesystem::equivalent(m_mission_file.parent_path(), folder, error) ||
           std::filesystem::equivalent(mx::mission::io::pack_folder_cai(m_mission_file), folder, error);
  }

  bool take_show_request_cai()
  {
    const bool r   = m_show_request;
    m_show_request = false;
    return r;
  }

private:
  mx::sim::sim_interface_cai&               m_sim;
  mx::sim::object_backend_cai*              m_objects{ nullptr };
  const mx::mission::io::object_finder_cai* m_finder{ nullptr };
  std::unique_ptr<mission_runner_cai>       m_runner;
  std::uint64_t                             m_run_number{ 0 };   // 102 fix16
  int m_last_slot{ 0 };   // 102 fix4
  std::filesystem::path                     m_mission_file;
  std::unique_ptr<scene_cai>                m_scene;
  mx::sound::sound_backend_cai*             m_sound{ nullptr };
  double                                    m_volume{ 1.0 };
  std::unique_ptr<mx::sound::sound_player_cai> m_player;
  bool                                m_is_test{ false };
  bool                                m_show_request{ false };
};

} // namespace mx::engine
