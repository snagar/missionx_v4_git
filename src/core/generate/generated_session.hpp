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

#include <nlohmann/json.hpp>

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
  double        ga_min_leg_nm{ k_ga_default_min_leg_nm }; // build 89: GA explore: the shortest leg
  double        call_min_nm{ k_medevac_pickup_min_nm };   // build 89: Medevac: the calls this far ...
  double        call_max_nm{ k_medevac_pickup_max_nm };   // ... to this far from the last place
  // the airports' plane type: "" = the mission type's (GA: props); set = the pilot's opt-in
  // "airports for my plane" (helos, props, jets ...)
  std::string   plane_type;
  legs_plan     legs{ legs_plan::full };         // build 86
  bool          reveal_one_at_a_time{ false };   // build 86: the full plan: each leg hidden until it starts
  std::uint32_t seed{ 0 };
  // build 93: GA explore: the route's shape (the user's choice is kept in the settings too)
  route_shape   shape{ k_default_route_shape };
  // build 94: GA explore: the landings drawn by weight (the plane's range); false = ga_landings as set
  bool          ga_landings_random{ false };   // the Generate screen starts with "Random"
  // build 95: Medevac: "unknown exact location": each call's scene is found by searching around a
  // search marker 0.4-0.6 nm away (no marker or rings at the scene)
  bool          unknown_location{ false };
  route_weights custom_weights;
  // build 110: the Advanced settings, resolved when Generate is pressed (nothing = X-Plane's own)
  std::optional<mission::mission_info::start_time_info> start_time;
  std::optional<double>                                 payload_kg;
  std::optional<double>                                 fuel_kg;
  std::optional<mission::mission_info::weather_info>    weather;   // 114
};

// build 93: the loop's side: the first turn's side in the targets so far (-1 left, +1 right, 0 none yet)
int loop_turn_side_cai(const place& start, const std::vector<place>& targets);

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
  // build 88: per built leg: its recipe step and a note for the review ("" = none: the place
  // wanted, every source answered); per skipped line: its step; the rebuild count (a new draw)
  std::vector<int>         target_steps;
  std::vector<std::string> notes;
  std::vector<int>         skipped_steps;
  std::uint32_t            reroll{ 0 };
  [[nodiscard]] bool more_steps_cai() const { return next_step < leg_count; }
};

std::string   plan_to_json_cai(const generate_plan& plan);
std::optional<generate_plan> plan_from_json_cai(std::string_view text, std::string& error);
// 102 fix10: the choices alone (generate.json's "choices"; the settings keep the last Generate's,
// without its seed). Missing or wrong values: the defaults.
nlohmann::json   choices_to_json_cai(const generate_choices& choices);
generate_choices choices_from_json_cai(const nlohmann::json& in);

// build 88: when a leg built in flight (dynamic plans) has no place, or a place that is not the
// one wanted, the deck asks the pilot. The worst case is always "End here".
enum class leg_choice
{
  use_found,      // fly to the place that was found (an airport instead of a road)
  try_again,      // ask the sources again (a new draw)
  try_farther,    // ask again with a wider ring
  skip_call,      // Medevac: skip this call, go on with the next one
  back_to_base,   // the last leg now: back to the start (an air start: a heliport / airport near it)
  end_here,       // no more legs: the mission ends as "ended early"
};
const char* leg_choice_label_cai(leg_choice choice);

struct leg_choice_offer
{
  std::string             text;      // "No pick-up place was found (Overpass: did not answer ...)."
  std::vector<leg_choice> options;   // in the order shown; end_here is always last
};

// build 88: the countdown after a leg, before the next one starts (the deck's Next skips it)
#ifdef NDEBUG
inline constexpr double k_pickup_countdown_sec = 40.0;   // Medevac: loading the patient
#else
inline constexpr double k_pickup_countdown_sec = 10.0;   // a debug build: shorter
#endif
inline constexpr double k_leg_countdown_sec = 5.0;       // every other leg

inline constexpr double k_farther_scale_step = 1.5;   // "Try farther": the ring grows this much each time
inline constexpr double k_farther_scale_max  = 4.0;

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

  // build 89: reads the runways, helipads and ramps around each target (db_airport_features_cai)
  void set_features_cai(features_fn features) { m_service.set_features_cai(std::move(features)); }

  // The Medevac data (scenarios, scenes); nullptr = no scenarios (plain pick-ups).
  void set_scenario_data_cai(const scenario_data* data) { m_data = data; }
  // 102 fix7: is an object in X-Plane's library (a pool's missing object: another one)
  void set_object_exists_cai(object_exists_fn exists) { m_object_exists = std::move(exists); }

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

  // build 88: the review: "Build again from this leg": the legs from leg_index on are dropped and
  // built again (a new draw; Overpass is asked again: failed answers are never cached).
  // False while building, while flying, or for a leg that is not there.
  bool                                         rebuild_from_cai(int leg_index);
  [[nodiscard]] bool                           can_rebuild_cai() const { return m_phase == generate_phase::ready && !building_cai(); }
  // build 88: in flight (dynamic plans): the deck's question about the next leg (nullopt = none)
  [[nodiscard]] const std::optional<leg_choice_offer>& offer_cai() const { return m_offer; }
  void                                         choose_cai(leg_choice choice);

private:
  void                    request_step_cai(int step_index);
  void                    take_result_cai();
  void                    add_leg_cai(leg_role role, const place& target, int step_index, std::string note, const airport_features& features);
  void                    offer_cai(int step_index, const leg_step& step, target_result result);   // build 88
  void                    warn_note_cai(int leg_number, const leg_step& step, const std::string& note);   // build 88: the status bar
  void                    skip_step_cai(int step_index, const leg_step& step, const std::string& why);
  void                    finish_building_cai();
  [[nodiscard]] leg_step  step_for_cai(int step_index);
  [[nodiscard]] place     last_place_cai() const;
  [[nodiscard]] engine::mission_runner_cai::countdown_ask countdown_after_cai(const std::string& leg_id) const;   // build 88
  [[nodiscard]] std::optional<db::plane_category> plane_category_cai() const;   // fix1: by the mission type
  void                    save_cai();

  next_leg_service_cai               m_service;
  std::filesystem::path              m_output_folder;
  const scenario_data*               m_data{ nullptr };
  object_exists_fn                   m_object_exists;   // 102 fix7
  generate_phase                     m_phase{ generate_phase::idle };
  generate_plan                      m_plan;
  std::optional<mission::mission>    m_mission;
  std::filesystem::path              m_mission_file;
  engine::mission_runner_cai*        m_runner{ nullptr };
  int                                m_building_step{ -1 };    // the recipe step being built (-1 = none)
  const scenario*                    m_building_scenario{ nullptr };
  std::string                        m_failure;
  util::status_board_cai&            m_board;
  // build 88: the review's rebuild (the mission before each leg was added; not while flying)
  std::vector<mission::mission>      m_snapshots;
  // build 88: the deck's question in flight, the step it is about, the place held meanwhile
  std::optional<leg_choice_offer>    m_offer;
  int                                m_offer_step{ -1 };
  std::optional<place>               m_held_target;
  airport_features                   m_held_features;   // build 89
  std::string                        m_held_note;
  double                             m_farther_scale{ 1.0 };   // "Try farther" for the step asked about
  bool                               m_home_now{ false };      // "Back to base": the next step is the way home
};

// build 92: "End now" on the deck: for a generated mission (also one flown from its own pack, or
// made from a template), while it runs. After the last leg it is a success, before it "ended early".
bool can_end_now_cai(const generated_session_cai* session, const engine::mission_runner_cai* runner);
void end_now_cai(generated_session_cai* session, engine::mission_runner_cai* runner);

} // namespace mx::generate
