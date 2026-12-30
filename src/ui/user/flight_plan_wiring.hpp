#pragma once
// =====================================================================================
// src/ui/user/flight_plan_wiring.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 103 fix2: the Flight plan page's connections, made in one place for the plugin and the
//   test app: airports from the airport database, words and SIDs / STARs from the map's nav data
//   (one copy in memory), the METAR and the plane from the sim, the plans folder, the X-Plane FMS
//   folder, the running flight; and the map's picks back to the page.
//
// Functions:
//   make_flight_plan_services_cai() - the page's services.
//   connect_plan_map_cai()          - the map's airport card / navaid / right-click to the page
//                                     (nullptr: disconnect).
// =====================================================================================

#include <filesystem>
#include <functional>

#include "ui/user/flight_plan_page.hpp"

namespace mx::db
{
class xp_db_service_cai;
}
namespace mx::sim
{
class sim_interface_cai;
}
namespace mx::engine
{
class flight_session_cai;
}

namespace mx::ui
{

class map_panel_cai;

struct flight_plan_wiring
{
  std::function<const mx::db::xp_db_service_cai*()> database;   // nullptr while there is none
  map_panel_cai*                                     map{ nullptr };
  const mx::sim::sim_interface_cai*                  sim{ nullptr };
  mx::engine::flight_session_cai*                    flight{ nullptr };   // runner_cai() is not const
  mx::settings::settings_data*                       settings{ nullptr };
  std::filesystem::path                              default_missions_folder;   // when the settings name none
  std::function<std::filesystem::path()>             fms_folder;               // <X-Plane>/Output/FMS plans
};

flight_plan_services make_flight_plan_services_cai(const flight_plan_wiring& wiring);

void                 connect_plan_map_cai(map_panel_cai& map, flight_plan_page_cai* page);

} // namespace mx::ui
