// =====================================================================================
// src/ui/user/flight_plan_wiring.cpp
// Developer: Snagar.Dev
//
// Role: see flight_plan_wiring.hpp (build 103 fix2; moved from plugin.cpp).
// =====================================================================================

#include "ui/user/flight_plan_wiring.hpp"

#include <algorithm>
#include <random>

#include "core/db/xp_db_service.hpp"
#include "core/db/xp_queries.hpp"
#include "core/designer/mission_list.hpp"
#include "core/engine/flight_session.hpp"
#include "core/flightplan/flight_plan.hpp"
#include "core/flightplan/plan_mission.hpp"
#include "core/flightplan/simbrief.hpp"
#include "core/generate/safe_spot.hpp"
#include "core/flightplan/vfr_data.hpp"
#include "core/map/airport_start.hpp"
#include "core/nav/nav_index.hpp"
#include "core/nav/procedures.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"
#include "core/util/http.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/widgets.hpp"
#include "ui/designer/map_panel.hpp"

namespace mx::ui
{

namespace
{


// the airport's row from the database (nullopt: no database yet, or no such ICAO)
std::optional<mx::db::airport_row> airport_row_cai(const flight_plan_wiring& w, const std::string& icao, mx::db::xp_queries_cai& queries)
{
  const auto* db = w.database ? w.database() : nullptr;
  if (db == nullptr || db->busy_cai() || !queries.open_reader_cai(db->db_file_cai()))
    return std::nullopt;
  return queries.airport_by_icao_cai(icao);
}

mx::nav::procedures_service_cai* procedures_cai(const flight_plan_wiring& w)
{
  return w.map != nullptr ? w.map->procedures_service_cai() : nullptr;
}

} // namespace

flight_plan_services make_flight_plan_services_cai(const flight_plan_wiring& w)
{
  flight_plan_services s;
  s.airport = [w](const std::string& icao) -> std::optional<plan_airport_info> {
    mx::db::xp_queries_cai queries;
    const auto             row = airport_row_cai(w, icao, queries);
    if (!row)
      return std::nullopt;
    plan_airport_info info{ row->icao, row->name, row->lat, row->lon, {}, row->elev_ft };
    for (const auto& runway : queries.runways_cai(row->id))
      for (const auto& end : { runway.end1, runway.end2 })
        if (!end.empty() && std::find(info.runways.begin(), info.runways.end(), end) == info.runways.end())
          info.runways.push_back(end);
    std::sort(info.runways.begin(), info.runways.end());
    return info;
  };
  s.finder.places = [w](const std::string& ident) {
    std::vector<mx::flightplan::place_candidate> out;
    auto*      procs = procedures_cai(w);
    const auto index = procs != nullptr ? procs->index_cai() : nullptr;
    if (index == nullptr)
      return out;
    for (const auto& f : index->places_by_ident_cai(ident, 0.0, 0.0))
    {
      auto kind = mx::flightplan::point_kind::fix;
      if (f.kind == mx::nav::fix_kind::vor)
        kind = mx::flightplan::point_kind::vor;
      else if (f.kind == mx::nav::fix_kind::ndb)
        kind = mx::flightplan::point_kind::ndb;
      else if (f.kind == mx::nav::fix_kind::dme)
        kind = mx::flightplan::point_kind::dme;
      out.push_back({ f.ident, kind, f.lat, f.lon, f.region, f.name });
    }
    return out;
  };
  // build 115: an airway of the route text, followed in the airway data (read with the fixes)
  s.finder.airway = [w](const std::string& airway, const mx::flightplan::place_candidate& entry, const std::string& exit_ident) {
    mx::flightplan::airway_follow_result result;
    auto*      procs = procedures_cai(w);
    const auto index = procs != nullptr ? procs->index_cai() : nullptr;
    if (index == nullptr || index->airways_cai().empty_cai())
      return result;   // no_data
    const auto walk = index->airways_cai().walk_cai(airway, entry.ident, entry.lat, entry.lon, exit_ident);
    switch (walk.status)
    {
      case mx::nav::airway_walk_status::ok: result.status = mx::flightplan::airway_follow::ok; break;
      case mx::nav::airway_walk_status::no_data: result.status = mx::flightplan::airway_follow::no_data; break;
      case mx::nav::airway_walk_status::unknown_airway: result.status = mx::flightplan::airway_follow::unknown_airway; break;
      case mx::nav::airway_walk_status::entry_not_on: result.status = mx::flightplan::airway_follow::entry_not_on; break;
      case mx::nav::airway_walk_status::exit_not_on: result.status = mx::flightplan::airway_follow::exit_not_on; break;
      case mx::nav::airway_walk_status::wrong_way: result.status = mx::flightplan::airway_follow::wrong_way; break;
    }
    for (const auto& node : walk.fixes)
    {
      const auto kind = node.type == mx::nav::k_awy_type_ndb   ? mx::flightplan::point_kind::ndb
                        : node.type == mx::nav::k_awy_type_vhf ? mx::flightplan::point_kind::vor
                                                               : mx::flightplan::point_kind::fix;
      result.fixes.push_back({ node.ident, kind, node.lat, node.lon, node.region, "" });
    }
    return result;
  };
  s.finder.procedure = [w](const std::string& airport, const std::string& name, bool departure) -> std::optional<mx::flightplan::procedure_info> {
    auto* procs = procedures_cai(w);
    if (procs == nullptr)
      return std::nullopt;
    mx::db::xp_queries_cai queries;
    const auto             row = airport_row_cai(w, airport, queries);
    if (!row)
      return std::nullopt;
    const auto airport_procs = procs->get_cai(airport, row->lat, row->lon);   // nullptr while it is read
    if (airport_procs == nullptr)
      return std::nullopt;
    const auto* p = airport_procs->cifp.find_cai(departure ? mx::nav::proc_kind::sid : mx::nav::proc_kind::star, name);
    if (p == nullptr)
      return std::nullopt;
    mx::flightplan::procedure_info info{ p->ident, {}, p->runways_cai() };   // 116 fix1: its runways
    for (const auto& t : p->transitions)
      if (!t.name.empty())
        info.transitions.push_back(t.name);
    return info;
  };
  // 108 fix4: the airport's SIDs / STARs at the same point (another revision), newest first
  s.finder.procedures_named = [w](const std::string& airport, const std::string& basic, bool departure) {
    std::vector<std::string> names;
    auto*                    procs = procedures_cai(w);
    if (procs == nullptr)
      return names;
    mx::db::xp_queries_cai queries;
    const auto             row = airport_row_cai(w, airport, queries);
    if (!row)
      return names;
    const auto airport_procs = procs->get_cai(airport, row->lat, row->lon);
    if (airport_procs == nullptr)
      return names;
    const auto kind = departure ? mx::nav::proc_kind::sid : mx::nav::proc_kind::star;
    for (const auto& p : airport_procs->cifp.procedures)
      if (p.kind == kind && mx::flightplan::procedure_basic_indicator_cai(p.ident) == basic
          && std::find(names.begin(), names.end(), p.ident) == names.end())
        names.push_back(p.ident);
    std::sort(names.begin(), names.end(), std::greater<>());   // MINNE6 before MINNE5
    return names;
  };
  s.nav_ready = [w] {
    auto* procs = procedures_cai(w);
    if (procs == nullptr)
      return false;
    if (procs->index_cai() == nullptr)
      procs->request_index_cai();
    return procs->index_cai() != nullptr;
  };
  s.nav_busy = [w] {
    auto* procs = procedures_cai(w);
    return procs != nullptr && procs->busy_cai();
  };
  s.nav_source = [w] {
    auto* procs = procedures_cai(w);
    if (procs == nullptr)
      return std::string("Navigation data: waiting for the airport database");
    const std::string status = procs->status_cai();
    return status.empty() ? "Navigation data: " + procs->source_cai().label_cai() : status;
  };
  s.airac = [w] {
    auto* procs = procedures_cai(w);
    return procs != nullptr ? procs->source_cai().cycle : std::string{};
  };
  s.metar = [w](const std::string& icao) { return w.sim != nullptr ? w.sim->metar_cai(icao) : std::string{}; };
  s.plans_folder = [w] {
    const bool named = w.settings != nullptr && !w.settings->missions_folder.empty();
    return mx::flightplan::plans_folder_cai(named ? mx::util::from_utf8_cai(w.settings->missions_folder) : w.default_missions_folder);
  };
  s.fms_folder = w.fms_folder;
  s.plane_name = [w] { return w.sim != nullptr ? w.sim->plane_name_cai() : std::string{}; };
  s.in_flight  = [w] {
    const auto* runner = w.flight != nullptr ? w.flight->runner_cai() : nullptr;
    return runner != nullptr && !runner->is_finished_cai();
  };
  s.airborne = [w] { return w.sim != nullptr && !w.sim->plane_cai().on_ground; };
  s.plane_at = [w]() -> std::optional<std::pair<double, double>> {
    if (w.sim == nullptr)
      return std::nullopt;
    const auto plane = w.sim->plane_cai();
    return std::make_pair(plane.lat, plane.lon);
  };
  s.time_text = [] { return sim_time_text_cai(); };
  // 106: VFR: the nav data (shared, read only) and the database file, taken here on the main
  // thread; the worker opens its own database reader
  s.vfr_finder = [w]() -> flight_plan_services::vfr_search_fn {
    const auto* db    = w.database ? w.database() : nullptr;
    auto*       procs = procedures_cai(w);
    if (db == nullptr || db->busy_cai())
      return nullptr;
    std::shared_ptr<const mx::nav::nav_index_cai> index = procs != nullptr ? procs->index_cai() : nullptr;
    return [db_file = db->db_file_cai(), index](const std::vector<mx::flightplan::vfr_box>& boxes, const std::atomic<bool>* stop) {
      mx::db::xp_queries_cai queries;   // this thread's own reader
      const bool             open = queries.open_reader_cai(db_file);
      return mx::flightplan::vfr_candidates_cai(open ? &queries : nullptr, index.get(), boxes, stop);
    };
  };
  // 116: IFR: the SIDs' exits and STARs' entries from the airports' procedures (when read), the
  // airways (the nav data, shared, read only) on the worker
  s.ifr_finder = [w](const mx::flightplan::ifr_request& asked, const std::string& departure_runway,
                     const std::string& arrival_runway) -> flight_plan_services::ifr_search_fn {
    auto* procs = procedures_cai(w);
    std::shared_ptr<const mx::nav::nav_index_cai> index = procs != nullptr ? procs->index_cai() : nullptr;
    if (index == nullptr)
      return nullptr;
    auto request = asked;
    auto lmbda_place = [&index](const mx::nav::fix_ref& fix) -> std::optional<std::pair<double, double>> {
      for (const int type : { mx::nav::k_awy_type_fix, mx::nav::k_awy_type_vhf, mx::nav::k_awy_type_ndb })
        if (const auto at = index->airway_end_cai(fix.ident, fix.region, type))
          return at;
      return std::nullopt;
    };
    auto lmbda_gates = [&](const std::string& icao, double lat, double lon, const std::string& runway, bool departure, bool& any) {
      std::vector<mx::flightplan::ifr_gate> gates;
      const auto airport_procs = procs->get_cai(icao, lat, lon);   // nullptr while read: the search goes direct on / off
      if (airport_procs == nullptr)
        return gates;
      const auto kind = departure ? mx::nav::proc_kind::sid : mx::nav::proc_kind::star;
      for (const auto& p : airport_procs->cifp.procedures)
      {
        if (p.kind != kind)
          continue;
        any = true;   // 116 fix2: the airport has SIDs / STARs (for the notes)
        const auto runways = p.runways_cai();
        if (!runway.empty() && !runways.empty() && std::find(runways.begin(), runways.end(), "RW" + runway) == runways.end())
          continue;   // not for this runway
        std::vector<const mx::nav::proc_transition*> outer;   // the en-route transitions (not a runway's, not "ALL")
        for (const auto& t : p.transitions)
          if (!t.legs.empty() && t.name.rfind("RW", 0) != 0 && t.name != "ALL" && !t.name.empty())
            outer.push_back(&t);
        if (outer.empty())   // no en-route transitions: the common part's end (SID) / start (STAR)
          for (const auto& t : p.transitions)
            if (!t.legs.empty() && (t.name == "ALL" || t.name.rfind("RW", 0) == 0))
            {
              outer.push_back(&t);
              break;
            }
        for (const auto* t : outer)
        {
          const auto& leg = departure ? t->legs.back() : t->legs.front();
          if (leg.fix.ident.empty())
            continue;
          if (const auto at = lmbda_place(leg.fix))
            gates.push_back({ p.ident, leg.fix.ident, at->first, at->second });
        }
      }
      return gates;
    };
    if (procs != nullptr)
    {
      request.sid_exits    = lmbda_gates(request.from, request.from_lat, request.from_lon, departure_runway, true, request.departure_has_sids);
      request.star_entries = lmbda_gates(request.to, request.to_lat, request.to_lon, arrival_runway, false, request.arrival_has_stars);
      // build 117: the arrival runway's approaches (their first fixes): the end when there is no STAR
      if (const auto airport_procs = procs->get_cai(request.to, request.to_lat, request.to_lon))
        for (const auto& p : airport_procs->cifp.procedures)
        {
          if (p.kind != mx::nav::proc_kind::approach)
            continue;
          const auto runways = p.runways_cai();
          if (!arrival_runway.empty() && std::find(runways.begin(), runways.end(), "RW" + arrival_runway) == runways.end())
            continue;
          for (const auto& fix : mx::nav::approach_first_fixes_cai(p))
            if (const auto at = lmbda_place(fix))
              request.approach_entries.push_back({ p.ident, fix.ident, at->first, at->second });
        }
    }
    return [index, request](const std::atomic<bool>* stop) { return mx::flightplan::make_ifr_routes_cai(index->airways_cai(), request, stop); };
  };
  // build 117: an airport's SIDs / STARs / approaches in short (their runways, ends, transition
  // altitude); empty while its procedures are read
  s.airport_procedures = [w](const std::string& icao) -> std::vector<flight_plan_services::procedure_summary> {
    std::vector<flight_plan_services::procedure_summary> out;
    auto* procs = procedures_cai(w);
    const auto* db = w.database ? w.database() : nullptr;
    if (procs == nullptr || db == nullptr || db->busy_cai())
      return out;
    mx::db::xp_queries_cai queries;
    if (!queries.open_reader_cai(db->db_file_cai()))
      return out;
    const auto row = queries.airport_by_icao_cai(icao);
    if (!row)
      return out;
    const auto airport_procs = procs->get_cai(icao, row->lat, row->lon);
    if (airport_procs == nullptr)
      return out;
    for (const auto& p : airport_procs->cifp.procedures)
    {
      flight_plan_services::procedure_summary one;
      one.ident   = p.ident;
      one.kind    = p.kind;
      for (const auto& r : p.runways_cai())
        one.runways.push_back(r.rfind("RW", 0) == 0 ? r.substr(2) : r);
      one.transition_ft = mx::nav::transition_altitude_cai(p);
      if (p.kind == mx::nav::proc_kind::approach)
        for (const auto& fix : mx::nav::approach_first_fixes_cai(p))
          one.ends.push_back(fix.ident);
      else
      {
        // the enroute transitions' ends (SID: the last fix; STAR: the first); none: the common part's
        const bool sid = p.kind == mx::nav::proc_kind::sid;
        auto lmbda_end = [sid](const mx::nav::proc_transition& t) { return sid ? t.legs.back().fix.ident : t.legs.front().fix.ident; };
        for (const auto& t : p.transitions)
          if (!t.legs.empty() && t.name.rfind("RW", 0) != 0 && t.name != "ALL" && !t.name.empty())
            one.ends.push_back(lmbda_end(t));
        if (one.ends.empty())
          for (const auto& t : p.transitions)
            if (!t.legs.empty() && t.name.rfind("RW", 0) != 0)
              one.ends.push_back(lmbda_end(t));
      }
      out.push_back(std::move(one));
    }
    return out;
  };
  s.ifr_plane = [w] {   // 116 fix1: pistons, turboprops, jets (the IFR cruise level)
    const std::string forced   = w.settings != nullptr ? w.settings->forced_plane_type : std::string{};
    const std::string guess    = w.sim != nullptr ? w.sim->plane_type_guess_cai() : std::string{};
    const auto        category = mx::map::effective_plane_type_cai("", forced, guess).category;
    if (category == mx::db::plane_category::jets || category == mx::db::plane_category::airliner || category == mx::db::plane_category::heavy_airliner)
      return mx::flightplan::ifr_plane::jet;
    if (category == mx::db::plane_category::turboprops)
      return mx::flightplan::ifr_plane::turboprop;
    return mx::flightplan::ifr_plane::piston;
  };
  // 116 fix1: the grid MORA along a line (the nav data; nullopt: none read, or no earth_mora.dat)
  s.highest_mora = [w](double lat1, double lon1, double lat2, double lon2) -> std::optional<int> {
    auto*      procs = procedures_cai(w);
    const auto index = procs != nullptr ? procs->index_cai() : nullptr;
    return index != nullptr ? index->highest_mora_ft_cai(lat1, lon1, lat2, lon2) : std::nullopt;
  };
  // 108: Build a mission: the database (a reader on the main thread), Generate's airport
  // features, the plane, the missions folder
  s.build_mission = [w](const mx::flightplan::plan_mission_request& asked) {
    plan_build_answer answer;
    const auto*       db = w.database ? w.database() : nullptr;
    mx::db::xp_queries_cai queries;
    if (db == nullptr || db->busy_cai() || !queries.open_reader_cai(db->db_file_cai()))
    {
      answer.error = "The airport database is not ready yet.";
      return answer;
    }
    auto request = asked;
    if (w.sim != nullptr)
    {
      request.plane_state = w.sim->plane_cai();
      if (request.advanced.weather == mx::weather::weather_choice::store)   // 114
        request.current_weather = w.sim->read_weather_cai();
      const std::string forced = w.settings != nullptr ? w.settings->forced_plane_type : std::string{};
      request.plane = mx::map::effective_plane_type_cai("", forced, w.sim->plane_type_guess_cai()).category;
    }
    request.seed      = static_cast<std::uint32_t>(std::random_device{}());
    const auto result = mx::flightplan::make_plan_mission_cai(queries, mx::generate::db_airport_features_cai(db->db_file_cai()), request);
    answer.warnings   = result.warnings;
    answer.start_text = result.start_text;
    answer.park_text  = result.park_text;
    if (!result.made)
    {
      answer.error = result.error;
      return answer;
    }
    const bool named   = w.settings != nullptr && !w.settings->missions_folder.empty();
    const auto folder  = named ? mx::util::from_utf8_cai(w.settings->missions_folder) : w.default_missions_folder;
    answer.file        = mx::flightplan::save_plan_mission_cai(*result.made, folder, request.load_gps ? request.fms_text : std::string{}, answer.error);
    return answer;
  };
  // 107: SimBrief: the fetcher's address with the Pilot ID; the log line has the host only
  s.simbrief_fetch = [](const std::string& pilot_id, const std::atomic<bool>* stop) {
    mx::util::http_request request;
    request.url       = mx::flightplan::simbrief_url_cai(pilot_id);
    request.timeout_s = mx::flightplan::k_simbrief_timeout_s;
    request.log_mode  = mx::util::http_log::quiet;   // never the address (it has the Pilot ID) or the answer
    request.max_body  = mx::flightplan::k_simbrief_max_body;
    request.cancel    = [stop] { return stop != nullptr && stop->load(); };
    const auto  result = mx::util::http_request_cai(request);
    simbrief_answer answer;
    answer.ok    = result.ok;
    answer.body  = result.body;
    answer.error = result.ok ? std::string{} : result.error;
    return answer;
  };
  s.helicopter = [w] {
    const std::string forced = w.settings != nullptr ? w.settings->forced_plane_type : std::string{};
    const std::string guess  = w.sim != nullptr ? w.sim->plane_type_guess_cai() : std::string{};
    return mx::map::effective_plane_type_cai("", forced, guess).category == mx::db::plane_category::helos;
  };
  // 116 fix4: the airport the plane is at (the database: inside its boundary, or on / near a runway)
  s.airport_here = [w]() -> std::optional<flight_plan_services::plane_airport> {
    const auto* db = w.database ? w.database() : nullptr;
    if (w.sim == nullptr || !w.sim->is_ready_cai() || db == nullptr || db->busy_cai())
      return std::nullopt;
    mx::db::xp_queries_cai queries;
    if (!queries.open_reader_cai(db->db_file_cai()))
      return std::nullopt;
    const auto plane = w.sim->plane_cai();
    const auto at    = queries.airport_at_cai(plane.lat, plane.lon);
    if (!at || at->how == 0 || at->row.icao.empty())
      return std::nullopt;
    return flight_plan_services::plane_airport{ at->row.icao, plane.on_ground };
  };
  s.sim_day = [w]() -> std::optional<int> { return w.sim != nullptr ? w.sim->day_of_year_cai() : std::nullopt; };
  s.region_wind = [w]() -> std::optional<mx::flightplan::metar_wind> {   // 116 fix3
    if (w.sim == nullptr)
      return std::nullopt;
    const auto wind = w.sim->region_wind_cai();
    if (!wind)
      return std::nullopt;
    return mx::flightplan::metar_wind{ wind->dir_deg, wind->speed_kt };
  };
  s.magnetic_variation = [w](double lat, double lon) -> std::optional<double> {
    return w.sim != nullptr ? w.sim->magnetic_variation_cai(lat, lon) : std::nullopt;
  };
  if (w.map != nullptr)   // 116 fix5
    s.map_airways = [map = w.map](const std::set<std::string>& airways, int ifr_level) { map->set_plan_airways_cai(airways, ifr_level); };
  if (w.map != nullptr)
    s.map_fit = [map = w.map](const std::vector<std::pair<double, double>>& points) { map->fit_points_cai(points); };
  if (w.map != nullptr)
    s.draw_map = [map = w.map](const std::vector<plan_map_point>& route, bool compact) {
      std::vector<map_panel_cai::plan_line_point> line;
      for (const auto& p : route)
        line.push_back({ p.lat, p.lon, p.label, p.next, p.line });
      map->ui_plan_draw_cai(line, compact);
    };
  return s;
}

void connect_plan_map_cai(map_panel_cai& map, flight_plan_page_cai* page)
{
  if (page == nullptr)
  {
    map.plan_pick_airport = nullptr;
    map.plan_add_word     = nullptr;
    return;
  }
  map.plan_pick_airport = [page](map_panel_cai::plan_role role, const std::string& icao) {
    using role_t    = map_panel_cai::plan_role;
    const auto pick = role == role_t::from ? plan_pick::from
                      : role == role_t::to ? plan_pick::to
                      : role == role_t::alternate ? plan_pick::alternate
                                                  : plan_pick::waypoint;
    page->pick_airport_cai(pick, icao);
  };
  map.plan_add_word = [page](const std::string& word) { page->add_word_cai(word); };
}

} // namespace mx::ui
