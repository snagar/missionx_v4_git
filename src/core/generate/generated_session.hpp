#pragma once
// =====================================================================================
// core/generate/generated_session.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 85: one generated mission, from "Generate" to its last leg. No UI, no X-Plane.
//     1. begin_cai(): the pilot's choices and the start; leg 1 is built (next_leg_service).
//     build 86: three ways the legs come (legs_plan): the full flight plan (default: every leg
//     built at Generate; "Reveal one leg at a time" hides each until it starts), dynamic on
//     the way (each ~5 nm before the target), dynamic after each leg. A leg with no place is
//     skipped (a Medevac call whole) and listed in plan.skipped. An air start has no "back to
//     start": the last leg goes to a heliport / airport near the start, or the flight ends.
//     2. ready: the mission (the legs built so far) is saved to the output folder (fix4 of 86:
//        <missions folder>/random/mission/generated.json, one slot as in v3: each Generate
//        replaces it) with the plan next to it (generated.plan); the pilot reviews it and flies
//        it. A checkpoint keeps its own copy of both (flight_session), so it goes on even after
//        the slot was replaced. save_as_pack_cai(): an opt-in copy as its own mission pack.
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

inline constexpr int         k_generate_plan_format = 1;
// fix4: the one slot: <missions folder>/random/mission/generated.json (v3: random/briefer), its
// plan next to it as generated.plan (not ".json": the Missions list lists random/mission's .json)
inline constexpr const char* k_generated_folder        = "random/mission";
inline constexpr const char* k_generated_mission_file  = "generated.json";
inline constexpr const char* k_generate_plan_extension = ".plan";

// build 86: how the legs come
enum class legs_plan
{
  full,          // all at Generate (default)
  on_the_way,    // each one about k_prefetch_nm before the target
  after_each,    // each one after the leg is done
};
const char*              legs_plan_key_cai(legs_plan plan);
std::optional<legs_plan> legs_plan_from_key_cai(std::string_view key);

inline constexpr double k_air_return_max_nm = 60.0;   // build 86: an air start's last leg: a heliport / airport this near the start

// what the pilot chose before Generate
struct generate_choices
{
  mission_type  type{ mission_type::medevac };
  std::string   scenario_id{ k_scenario_any };   // Medevac: a scenario's id or "any"
  int           ga_landings{ k_ga_default_landings };     // GA explore: how many landings
  double        ga_max_leg_nm{ k_ga_default_max_leg_nm }; // GA explore: the longest leg
  // the airports' plane type: "" = the mission type's (GA: props); set = the pilot's opt-in
  // "airports for my plane" (helos, props, jets ...)
  std::string   plane_type;
  legs_plan     legs{ legs_plan::full };         // build 86
  bool          reveal_one_at_a_time{ false };   // build 86: the full plan: each leg hidden until it starts
  std::uint32_t seed{ 0 };
};

// what generate.json keeps (enough to go on after a checkpoint)
struct generate_plan
{
  generate_choices         choices;
  place                    start;
  bool                     air_start{ false };  // build 86
  int                      leg_count{ 1 };      // the recipe's steps
  int                      next_step{ 0 };      // build 86: the next recipe step to build
  int                      calls{ 1 };          // Medevac
  std::vector<place>       targets;             // the legs built so far, in order
  std::vector<std::string> used_ids;
  std::vector<std::string> scenario_ids;        // Medevac: each call's scenario
  std::vector<std::string> skipped;             // build 86: "Leg 3 (pick up): nothing found"
  std::string              mission_id;
  [[nodiscard]] bool more_steps_cai() const { return next_step < leg_count; }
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
  // output_folder: where the mission and its plan are written (fix4: <missions folder>/random/mission)
  generated_session_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain, std::filesystem::path output_folder);
  // fix4: the missions folder may change (Settings): the host sets the folder before a Generate
  void set_output_folder_cai(std::filesystem::path output_folder) { m_output_folder = std::move(output_folder); }
  // fix4: an opt-in copy of the mission (as it is now) as its own mission pack:
  // <missions folder>/<mission id>[_2, _3 ...]/mission/<folder name>.json (the v4 pack layout).
  // Returns the file ("" + error).
  std::filesystem::path save_as_pack_cai(const std::filesystem::path& missions_folder, std::string& error) const;
  ~generated_session_cai();

  // The Medevac data (scenarios, scenes); nullptr = no scenarios (plain pick-ups).
  void set_scenario_data_cai(const scenario_data* data) { m_data = data; }

  // Starts a new mission (a mission in progress here is dropped). False while one is building.
  bool begin_cai(const generate_choices& choices, const place& start, bool air_start = false);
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
  // build 86: the page's line while the full plan is built ("Building leg 3 of 5")
  [[nodiscard]] std::string                    building_text_cai() const;
  // build 86: "End now" on the deck: no more legs; the mission ends as "ended early"
  void                                         end_now_cai();
  [[nodiscard]] bool                           follows_cai(const engine::mission_runner_cai* runner) const { return runner != nullptr && runner == m_runner; }

private:
  void                    request_step_cai(int step_index);
  void                    take_result_cai();
  void                    add_leg_cai(leg_role role, const place& target);
  void                    skip_step_cai(int step_index, const leg_step& step, const std::string& why);
  void                    finish_building_cai();
  [[nodiscard]] leg_step  step_for_cai(int step_index);
  [[nodiscard]] place     last_place_cai() const;
  [[nodiscard]] std::optional<db::plane_category> plane_category_cai() const;   // fix1: by the mission type
  void                    save_cai();

  next_leg_service_cai               m_service;
  std::filesystem::path              m_output_folder;
  const scenario_data*               m_data{ nullptr };
  generate_phase                     m_phase{ generate_phase::idle };
  generate_plan                      m_plan;
  std::optional<mission::mission>    m_mission;
  std::filesystem::path              m_mission_file;
  engine::mission_runner_cai*        m_runner{ nullptr };
  int                                m_building_step{ -1 };    // the recipe step being built (-1 = none)
  const scenario*                    m_building_scenario{ nullptr };
  std::string                        m_failure;
};

} // namespace mx::generate
