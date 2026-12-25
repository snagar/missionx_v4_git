#pragma once
// =====================================================================================
// core/generate/generated_session.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 85: one generated mission, from "Generate" to its last leg. No UI, no X-Plane.
//     1. begin_cai(): the pilot's choices and the start; leg 1 is built (next_leg_service).
//     2. ready: the mission (leg 1 so far) is saved to
//        <saves>/generated/<mission id>/mission.json with the plan next to it
//        (generate.json); the pilot reviews it and flies it.
//     3. flying (update_cai each frame): the next leg is started k_prefetch_nm before the
//        target (or, opt-in, once the leg is done: the deck shows "Getting your next call...").
//        A ready leg is built (leg_builder), added to the running mission
//        (append_leg_cai) and the mission file is saved again, so a checkpoint has it.
//        Medevac: each call's scenario is chosen when its pick-up is built (in flight).
//        Nothing found for a leg: the plan ends with "back to base" (always found).
//     4. the last leg added: the runner ends the mission as usual.
//   A checkpoint of a generated mission is resumed with resume_cai(<mission file>).
//
// Functions:
//   begin_cai(), update_cai(), flight_started_cai(), resume_cai(), cancel_cai(), clear_cai()
//   phase_cai(), mission_cai(), mission_file_cai(), plan_cai(), waiting_text_cai()
//   plan_to_json_cai() / plan_from_json_cai()   (generate.json)
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/engine/runner.hpp"
#include "core/generate/leg_builder.hpp"
#include "core/generate/next_leg_service.hpp"
#include "core/generate/scenario_data.hpp"
#include "core/mission/types.hpp"
#include "core/util/status_board.hpp"

namespace mx::generate
{

inline constexpr int         k_cargo_min_legs     = 1;
inline constexpr int         k_cargo_max_legs     = 6;
inline constexpr int         k_generate_plan_format = 1;
inline constexpr const char* k_generated_folder   = "generated";      // under the saves folder
inline constexpr const char* k_generate_plan_file = "generate.json";  // next to the mission file

// what the pilot chose before Generate
struct generate_choices
{
  mission_type  type{ mission_type::medevac };
  std::string   scenario_id{ k_scenario_any };   // Medevac: a scenario's id or "any"
  int           cargo_legs{ 3 };                 // Cargo: how many deliveries
  std::string   plane_type;                      // "helos", "props" ... ("" = not known)
  next_leg_mode mode{ next_leg_mode::prefetch };
  bool          show_next_leg{ true };           // opt-out: the next leg shows before you get there
  std::uint32_t seed{ 0 };
};

// what generate.json keeps (enough to go on after a checkpoint)
struct generate_plan
{
  generate_choices         choices;
  place                    start;
  int                      leg_count{ 1 };
  int                      calls{ 1 };          // Medevac
  std::vector<place>       targets;             // the legs built so far, in order
  std::vector<std::string> used_ids;
  std::vector<std::string> scenario_ids;        // Medevac: each call's scenario
  std::string              mission_id;
};

std::string   plan_to_json_cai(const generate_plan& plan);
std::optional<generate_plan> plan_from_json_cai(std::string_view text, std::string& error);

enum class generate_phase
{
  idle,
  building_first,   // leg 1 is being built
  ready,            // leg 1 is there: review, then fly
  flying,           // the next legs are built in flight
  failed,           // leg 1 could not be built
};

class generated_session_cai
{
public:
  // saves_folder: <plugin>/saves (the generated missions go under "generated/").
  generated_session_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain, std::filesystem::path saves_folder);
  ~generated_session_cai();

  // The Medevac data (scenarios, scenes); nullptr = no scenarios (plain pick-ups).
  void set_scenario_data_cai(const scenario_data* data) { m_data = data; }

  // Starts a new mission (a mission in progress here is dropped). False while one is building.
  bool begin_cai(const generate_choices& choices, const place& start);
  // Each frame. runner: the mission being flown (nullptr when none).
  void update_cai(engine::mission_runner_cai* runner);
  // The host started flying mission_cai(): the session follows that runner from now on.
  void flight_started_cai(engine::mission_runner_cai& runner);
  // A checkpoint was loaded for this mission file: go on building its legs (false: not a
  // generated mission, or its plan cannot be read).
  bool resume_cai(const std::filesystem::path& mission_file, engine::mission_runner_cai& runner);
  void cancel_cai();   // the building stops (the mission so far stays)
  void clear_cai();    // forget everything

  [[nodiscard]] generate_phase                 phase_cai() const { return m_phase; }
  [[nodiscard]] const mission::mission*        mission_cai() const { return m_mission ? &*m_mission : nullptr; }
  [[nodiscard]] const std::filesystem::path&   mission_file_cai() const { return m_mission_file; }
  [[nodiscard]] const generate_plan&           plan_cai() const { return m_plan; }
  [[nodiscard]] const std::string&             failure_cai() const { return m_failure; }
  [[nodiscard]] bool                           building_cai() const { return m_service.state_cai() == next_leg_state::running; }
  // the deck's line while the next leg is being built and the pilot waits for it ("" = none)
  [[nodiscard]] std::string                    waiting_text_cai() const;

private:
  void                    request_leg_cai(int leg_index);
  void                    take_result_cai();
  [[nodiscard]] leg_step  step_for_cai(int leg_index);
  [[nodiscard]] place     from_place_cai(int leg_index) const;
  void                    save_cai();

  next_leg_service_cai               m_service;
  std::filesystem::path              m_saves_folder;
  const scenario_data*               m_data{ nullptr };
  generate_phase                     m_phase{ generate_phase::idle };
  generate_plan                      m_plan;
  std::optional<mission::mission>    m_mission;
  std::filesystem::path              m_mission_file;
  engine::mission_runner_cai*        m_runner{ nullptr };
  int                                m_building_index{ -1 };   // the leg being built (-1 = none)
  const scenario*                    m_building_scenario{ nullptr };
  std::string                        m_failure;
};

} // namespace mx::generate
