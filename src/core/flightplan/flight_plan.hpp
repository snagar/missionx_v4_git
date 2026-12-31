#pragma once
// =====================================================================================
// src/core/flightplan/flight_plan.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 103: the end user's flight plan (docs/FLIGHT_PLAN_DESIGN.md): From / To / Alternate
//   with runways, the route as text (the only source of the route), the cruise altitude, the
//   stage notes and where it came from. Saved as JSON in <missions folder>/flight_plans/; the
//   last plan is also current.json, so it survives a restart.
//
// Functions:
//   plan_to_json_cai() / plan_from_json_cai() - the JSON form.
//   save_plan_cai() / load_plan_cai()         - a file.
//   plan_file_name_ok_cai()                   - a name the user may save under.
//   list_plans_cai()                          - the saved plans (not current.json), newest first.
//   delete_plan_cai()                         - one saved plan.
//   plans_folder_cai()                        - <missions folder>/flight_plans.
// =====================================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mx::flightplan
{

inline constexpr int         k_plan_format       = 1;
inline constexpr const char* k_plans_folder_name = "flight_plans";
inline constexpr const char* k_current_plan_name = "current";
inline constexpr const char* k_plan_extension    = ".json";
inline constexpr std::size_t k_plan_name_max     = 60;

inline constexpr const char* k_source_user     = "user";
inline constexpr const char* k_source_simbrief = "simbrief";
inline constexpr const char* k_kind_direct     = "direct";
inline constexpr const char* k_kind_vfr        = "vfr";
inline constexpr const char* k_kind_ifr        = "ifr";

struct plan_airport
{
  std::string icao;
  std::string runway;   // "10L", "" = none chosen

  bool operator==(const plan_airport&) const = default;
};

struct plan_stage
{
  std::string notes;

  bool operator==(const plan_stage&) const = default;
};

struct flight_plan
{
  std::string    made_with;              // the plugin's version that saved it
  std::string    source{ k_source_user };
  std::string    airac;                  // the nav data's cycle when it was made ("2406")
  plan_airport   from;
  plan_airport   to;
  plan_airport   alternate;
  std::string    kind;                   // k_kind_*, "" = typed by hand
  std::string    route;                  // the route text
  int            cruise_ft{ 0 };         // 0 = not set
  std::string    departure_z;            // "2026-12-30T18:55Z", "" = not set
  plan_stage     takeoff;
  plan_stage     cruise;
  plan_stage     descent;
  nlohmann::json simbrief = nlohmann::json::object();   // phase 5: SimBrief's minimal set

  [[nodiscard]] bool has_ends_cai() const { return !from.icao.empty() && !to.icao.empty(); }
  bool               operator==(const flight_plan&) const = default;
};

nlohmann::json             plan_to_json_cai(const flight_plan& plan);
std::optional<flight_plan> plan_from_json_cai(const nlohmann::json& doc, std::string& error);

bool                       save_plan_cai(const std::filesystem::path& file, const flight_plan& plan, std::string& error);
std::optional<flight_plan> load_plan_cai(const std::filesystem::path& file, std::string& error);

// A name to save under: letters, digits, space, "-", "_" and "." (not first), up to
// k_plan_name_max, and not "current".
bool                       plan_file_name_ok_cai(const std::string& name);
std::filesystem::path      plans_folder_cai(const std::filesystem::path& missions_folder);
std::filesystem::path      plan_file_cai(const std::filesystem::path& plans_folder, const std::string& name);

struct plan_summary
{
  std::string           name;        // the file name without .json
  std::filesystem::path file;
  std::string           from;
  std::string           to;
  std::string           kind;
  std::string           source;
  std::int64_t          saved_unix{ 0 };   // the file's time
  bool                  readable{ true };  // false: shown, but it cannot be loaded
};
std::vector<plan_summary>  list_plans_cai(const std::filesystem::path& plans_folder);
bool                       delete_plan_cai(const std::filesystem::path& plans_folder, const std::string& name, std::string& error);

// 108 fix1: a METAR into a stage's notes, on its own line; an older METAR of the same airport there
// (a line "ICAO ddhhmmZ ...") is replaced, the rest of the notes stays. An empty METAR: nothing.
void put_metar_in_notes_cai(std::string& notes, const std::string& metar);

} // namespace mx::flightplan
