// =====================================================================================
// core/generate/query_texts.cpp
// Developer: Snagar.Dev
// build 82: see query_texts.hpp.
// =====================================================================================

#include "core/generate/query_texts.hpp"

#include <map>
#include <mutex>

#include "core/log/log.hpp"

namespace mx::generate
{

namespace
{

struct builtin_text
{
  const char* name;
  const char* text;
};

// the Overpass servers (102 fix3: as Settings' defaults: the ones that answer best first); v3's
// road classes (its query was XML, {{bbox}} there)
constexpr builtin_text k_builtin_texts[] = {
  { k_text_overpass_servers,
    "https://overpass-api.de/api/interpreter\n"
    "https://maps.mail.ru/osm/tools/overpass/api/interpreter\n"
    "https://overpass.kumi.systems/api/interpreter\n"
    "https://overpass.private.coffee/api/interpreter" },
  // v3's road query (classes from the search, k_default_road_classes when none); JSON with each way's points
  { k_text_overpass_roads,
    "[out:json][timeout:25];"
    "way[\"highway\"~\"^({classes})$\"]({bbox});"
    "out geom {limit};" },
  // 102 fix7: ski pistes (piste:type), the same way
  { k_text_overpass_pistes,
    "[out:json][timeout:25];"
    "way[\"piste:type\"~\"^({classes})$\"]({bbox});"
    "out geom {limit};" },
  { k_text_overpass_hospital,
    "[out:json][timeout:25];"
    "(node[\"amenity\"=\"hospital\"]({bbox});way[\"amenity\"=\"hospital\"]({bbox});relation[\"amenity\"=\"hospital\"]({bbox});"
    "node[\"aeroway\"=\"helipad\"]({bbox});way[\"aeroway\"=\"helipad\"]({bbox}););"
    "out center tags {limit};" },
  // build 88: the "Test" button: one node near 0,0 at most (answers fast, tiny)
  { k_text_overpass_test, "[out:json][timeout:5];node(0,0,0.01,0.01);out 1;" },

  // build 84: the leg messages (v3's leg start and "2 nm" messages, reworded)
  { "leg_pickup_start", "{story} Fly to {name} ({detail}). Land as close to the scene as you safely can." },
  { "leg_pickup_near", "Two miles to the scene. Look for the vehicles and the people on the ground." },
  { "leg_pickup_done", "The patient is on board. Stand by for the hospital." },
  // build 88: the pick-up fell back to an airport / heliport (no road was found)
  { "leg_pickup_airport_start", "{story} The patient was brought to {name} ({detail}). Fly there and land next to the waiting ambulance." },
  { "leg_pickup_airport_near", "{name} is two miles ahead. Look for the ambulance by the landing area." },
  { "leg_pickup_airport_done", "The patient is on board. Stand by for the hospital." },
  // build 95: "unknown exact location": the start, and a vague hint at 2 nm (never who or what is there)
  { "leg_pickup_unknown_start", "{story} The exact spot near {name} is not known. Fly to the search marker and look around it: the scene is somewhere close." },
  { "leg_pickup_unknown_near_road_1", "You should be close now. Look along the road." },
  { "leg_pickup_unknown_near_road_2", "The location is somewhere along this road. Keep your eyes open." },
  { "leg_pickup_unknown_near_road_3", "You are nearing the scene. Search along the road." },
  { "leg_pickup_unknown_near_trail_1", "You should be close now. Look along the trail." },
  { "leg_pickup_unknown_near_trail_2", "The location should be near this trail. Search carefully." },
  { "leg_pickup_unknown_near_trail_3", "You are nearing the area. Follow the trail and look around." },
  { "leg_pickup_unknown_near_place_1", "The location should be somewhere around here." },
  { "leg_pickup_unknown_near_place_2", "You are nearing the target. Search the area." },
  { "leg_pickup_unknown_near_place_3", "The scene should be close. Keep looking." },
  { "leg_hospital_start", "Take the patient to {name}." },
  { "leg_hospital_near", "{name} is two miles ahead. Land on the helipad or close to the building." },
  { "leg_hospital_done", "The patient is with the hospital team. Well done." },
  { "leg_landing_start", "Fly to {name} and land there. Enjoy the view on the way." },
  { "leg_landing_near", "{name} is two miles ahead." },
  { "leg_landing_done", "Welcome to {name}." },
  { "leg_return_home_start", "Fly back to {name}." },
  { "leg_return_home_near", "{name} is two miles ahead." },
  { "leg_return_home_done", "Back at {name}. The mission is complete." },

  // v3 sql.xml db2_get_structure
  { k_text_osmdb_structure,
    "select (select count(*) from sqlite_master\n"
    "         where type = 'table'\n"
    "           and name in ('meta', 'bounds', 'way_class', 'ways', 'ways_rtree', 'trails', 'trails_rtree', 'piste_type', 'piste_difficulty', 'places')) = 10\n"
    "       and exists (select 1 from pragma_table_xinfo('ways')   where name = 'label')\n"
    "       and exists (select 1 from pragma_table_xinfo('trails') where name = 'piste')\n"
    "       and exists (select 1 from pragma_table_xinfo('places') where name = 'emergency_room') as is_valid\n"
    "     , (select value from meta where key = 'schema_version') as schema_version" },
  // v3 sql.xml db2_get_bounds (?1..?4 = south, north, west, east)
  { k_text_osmdb_bounds,
    "select count(*) as bounds_rows\n"
    "     , ifnull(sum(case when b.max_lat >= ?1 and b.min_lat <= ?2 and b.max_lon >= ?3 and b.min_lon <= ?4 then 1 else 0 end), 0) as overlapping_rows\n"
    "from bounds b" },
  // v3 db2_get_road_random, returning several roads (a seeded order instead of random()) and a
  // seeded point on each
  { k_text_osmdb_roads,
    "with picked as materialized (\n"
    "  select w.id, w.label, w.name, c.name as class_name, w.surface\n"
    "       , mx_way_pick_node(w.geom, w.nodes, ?1, ?2, ?7, ?8, ?9) as picked_node\n"
    "  from ways_rtree r\n"
    "  join ways w      on w.id = r.id\n"
    "  join way_class c on c.id = w.class\n"
    "  where r.max_lat >= cast(round(?3 * 1e7) as int) and r.min_lat <= cast(round(?4 * 1e7) as int)\n"
    "    and r.max_lon >= cast(round(?5 * 1e7) as int) and r.min_lon <= cast(round(?6 * 1e7) as int)\n"
    "    {designer_filter}\n"
    "    and mx_way_node_in_range(w.geom, w.nodes, ?1, ?2, ?7, ?8) = 1\n"
    "  order by ((w.id % 1000003) * ((?9 % 1000003) + 1)) % 1000003\n"
    "  limit ?10\n"
    ")\n"
    "select p.id, p.picked_node\n"
    "     , coalesce(nullif(p.label, ''), nullif(p.name, ''), '') as display_name\n"
    "     , p.class_name || coalesce(' (' || nullif(p.surface, '') || ')', '') as display_desc\n"
    "from picked p\n"
    "where p.picked_node is not null" },
  // v3 db2_get_trail_random, the same way
  { k_text_osmdb_trails,
    "with picked as materialized (\n"
    "  select t.id, t.label, t.name, c.name as class_name, t.surface, t.sac_scale, t.piste, pt.name as piste_type_name\n"
    "       , mx_way_pick_node(t.geom, t.nodes, ?1, ?2, ?7, ?8, ?9) as picked_node\n"
    "  from trails_rtree r\n"
    "  join trails t           on t.id = r.id\n"
    "  join way_class c        on c.id = t.class\n"
    "  left join piste_type pt on pt.id = t.piste_type\n"
    "  where r.max_lat >= cast(round(?3 * 1e7) as int) and r.min_lat <= cast(round(?4 * 1e7) as int)\n"
    "    and r.max_lon >= cast(round(?5 * 1e7) as int) and r.min_lon <= cast(round(?6 * 1e7) as int)\n"
    "    {designer_filter}\n"
    "    and mx_way_node_in_range(t.geom, t.nodes, ?1, ?2, ?7, ?8) = 1\n"
    "  order by ((t.id % 1000003) * ((?9 % 1000003) + 1)) % 1000003\n"
    "  limit ?10\n"
    ")\n"
    "select p.id, p.picked_node\n"
    "     , coalesce(nullif(p.label, ''), nullif(p.name, ''), '') as display_name\n"
    "     , case when p.piste then 'ski piste' || coalesce(' ' || nullif(p.piste_type_name, ''), '') else p.class_name end\n"
    "       || coalesce(' (' || nullif(ltrim(coalesce(p.sac_scale, '') || coalesce(', ' || nullif(p.surface, ''), ''), ', '), '') || ')', '') as display_desc\n"
    "from picked p\n"
    "where p.picked_node is not null" },
  // v3 db2_get_place_random, nearest first and several rows
  { k_text_osmdb_places,
    "select p.id, p.kind, p.lat, p.lon\n"
    "     , coalesce(nullif(p.icao, ''), nullif(p.faa, ''), nullif(p.iata, '')) as display_id\n"
    "     , coalesce(nullif(p.name, ''), nullif(p.name_en, ''), p.kind || ' ' || nullif(p.ref, ''), '') as display_name\n"
    "     , p.kind || coalesce(', ' || nullif(p.address, ''), '')\n"
    "       || case when p.emergency_room and p.helipad_near then ' (emergency room, helipad)'\n"
    "               when p.emergency_room                    then ' (emergency room)'\n"
    "               when p.helipad_near                      then ' (helipad)'\n"
    "               else '' end as display_desc\n"
    "from places p\n"
    "where p.lat between ?3 and ?4\n"
    "  and p.lon between ?5 and ?6\n"
    "  and instr(',' || ?9 || ',', ',' || p.kind || ',') > 0\n"
    "  and ( ?7 < 0 or mx_calc_distance(?1, ?2, p.lat, p.lon, 3440) between ?7 and ?8 )\n"
    "  {designer_filter}\n"
    "order by mx_calc_distance(?1, ?2, p.lat, p.lon, 3440)\n"
    "limit ?10" },
};

std::mutex&                         overrides_mutex_cai()
{
  static std::mutex guard;
  return guard;
}

std::map<std::string, std::string, std::less<>>& overrides_cai()
{
  static std::map<std::string, std::string, std::less<>> texts;
  return texts;
}

} // namespace

std::string query_text_cai(std::string_view name)
{
  {
    const std::lock_guard<std::mutex> lock(overrides_mutex_cai());
    const auto&                       texts = overrides_cai();
    if (const auto found = texts.find(name); found != texts.end())
      return found->second;
  }
  for (const auto& builtin : k_builtin_texts)
    if (name == builtin.name)
      return builtin.text;
  LOG_WARN("generate: no text named \"{}\"", name);
  return {};
}

std::vector<std::string> query_text_names_cai()
{
  std::vector<std::string> names;
  for (const auto& builtin : k_builtin_texts)
    names.emplace_back(builtin.name);
  return names;
}

void set_query_text_override_cai(std::string_view name, std::string text)
{
  const std::lock_guard<std::mutex> lock(overrides_mutex_cai());
  overrides_cai()[std::string(name)] = std::move(text);
  LOG_INFO("generate: text \"{}\" replaced ({} characters)", name, overrides_cai()[std::string(name)].size());
}

void clear_query_text_overrides_cai()
{
  const std::lock_guard<std::mutex> lock(overrides_mutex_cai());
  overrides_cai().clear();
}

std::string fill_text_cai(std::string_view text, const text_values& values)
{
  std::string filled;
  filled.reserve(text.size());
  std::size_t position = 0;
  while (position < text.size())
  {
    const std::size_t open = text.find('{', position);
    if (open == std::string_view::npos)
    {
      filled.append(text.substr(position));
      break;
    }
    filled.append(text.substr(position, open - position));
    const std::size_t close = text.find('}', open + 1);
    if (close == std::string_view::npos)
    {
      filled.append(text.substr(open));
      break;
    }
    const std::string_view key     = text.substr(open + 1, close - open - 1);
    bool                   replaced = false;
    for (const auto& [value_key, value] : values)
      if (value_key == key)
      {
        filled.append(value);
        replaced = true;
        break;
      }
    if (!replaced)
      filled.append(text.substr(open, close - open + 1));   // not ours (Overpass and JSON use braces too)
    position = close + 1;
  }
  return filled;
}

void log_sent_text_cai(std::string_view area, std::string_view name, std::string_view sent_to, std::string_view text)
{
  LOG_INFO("{}: sending \"{}\" to {} ({} characters):\n{}", area, name, sent_to, text.size(), text);
}

} // namespace mx::generate
