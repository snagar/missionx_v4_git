// =====================================================================================
// core/db/xp_schema.cpp
// Developer: Snagar.Dev
//
// Role:
//   The xp_ tables (see xp_schema.hpp).
// =====================================================================================

#include "core/db/xp_schema.hpp"

#include <fmt/format.h>

#include "core/db/sqlite_db.hpp"

namespace mx::db
{

namespace
{

constexpr std::string_view k_create_tables = R"sql(
create table xp_airports (
  icao_id             integer primary key,
  icao                text    not null,       -- 1302 icao_code when given, else the header ident (v3 fix)
  ident               text    not null,       -- the header ident
  name                text,
  ap_type             integer not null,       -- 1 land, 16 seaplane base, 17 heliport
  elev_ft             integer,
  lat                 real    not null,       -- datum_lat, else middle of the first runway, helipad, ramp
  lon                 real    not null,
  is_custom           integer not null default 0,
  pack_id             integer,                -- xp_packs: the scenery pack the airport came from
  city                text,
  country_id          integer,                -- xp_countries (build 36)
  region_code         text,
  iata                text,
  boundary            text,                   -- "lat,lon|lat,lon|..." (v3 format)
  rw_count            integer not null default 0,
  rw_min_m            integer,                -- landing length (displaced thresholds removed, as v3)
  rw_max_m            integer,
  rw_max_width_m      real,
  rw_land_max_m       integer not null default 0,   -- longest land runway (not water)
  rw_hard_max_m       integer not null default 0,   -- longest hard runway
  rw_hard             integer not null default 0,
  rw_dirt_gravel      integer not null default 0,
  rw_grass            integer not null default 0,
  rw_water            integer not null default 0,
  rw_other            integer not null default 0,
  helipads            integer not null default 0,
  is_oilrig           integer not null default 0,
  ramp_count          integer not null default 0,
  ramp_helos          integer not null default 0,
  ramp_planes         integer not null default 0,
  ramp_props          integer not null default 0,
  ramp_turboprops     integer not null default 0,
  ramp_jet_heavy      integer not null default 0,
  ramp_fighters       integer not null default 0,
  ramp_terminal       integer not null default 0,
  ramp_cargo          integer not null default 0,
  ramp_military       integer not null default 0,
  ramp_max_width_code text,                   -- largest 1301 ICAO width code, A..F
  rank                integer not null default 0   -- 0 heliport .. 5 major airport (the map's zoom levels)
);
create virtual table xp_airports_rtree using rtree(id, min_lat, max_lat, min_lon, max_lon);

create table xp_countries (
  country_id integer primary key,
  name       text not null unique                -- 1302 country, as written in apt.dat
);

create table xp_packs (
  pack_id   integer primary key,
  name      text    not null,                 -- the pack folder ("Global Airports" for the global apt.dat)
  is_custom integer not null default 0,
  priority  integer not null                  -- 1 = highest (scenery_packs.ini order)
);

create table xp_runways (
  icao_id     integer not null,
  icao        text    not null,
  code        integer not null,               -- 100 land, 101 water
  width_m     real,
  surface     integer,                        -- apt.dat surface code (13 = water)
  shoulder    integer,
  smoothness  real,
  end1        text,
  end1_lat    real not null,
  end1_lon    real not null,
  end1_disp_m real,
  end2        text,
  end2_lat    real not null,
  end2_lon    real not null,
  end2_disp_m real,
  length_m    integer,                        -- end to end
  landing_m   integer                         -- minus displaced thresholds (v3 rw_length_mt)
);

create table xp_helipads (
  icao_id     integer not null,
  icao        text    not null,
  name        text,
  lat         real not null,
  lon         real not null,
  heading_deg real,
  length_m    real,
  width_m     real,
  surface     integer
);

create table xp_ramps (
  icao_id        integer not null,
  icao           text    not null,
  lat            real not null,
  lon            real not null,
  heading_deg    real,
  location_type  text,                        -- gate, hangar, tie_down, misc
  for_planes     text,                        -- "|heavy|jets|props|" (v3: pipes around, for LIKE '%|props|%')
  name           text,
  width_code     text,                        -- A..F
  operation_type text,                        -- general_aviation, airline, cargo, military
  airlines       text
);

create table xp_ap_meta (
  icao_id integer not null,
  icao    text    not null,
  key     text    not null,
  value   text
);

create table xp_ap_freq (
  icao_id  integer not null,
  icao     text    not null,
  code     integer not null,                  -- 1050..1056
  freq_khz integer not null,
  name     text
);

create table xp_navaids (
  nav_id      integer primary key,
  code        integer not null,               -- 2 NDB, 3 VOR, 4 ILS, 5 LOC, 12/13 DME, 14 SBAS/GBAS, 15 GLS
  type        text,
  lat         real not null,
  lon         real not null,
  elev_ft     integer,
  freq        integer,
  range_nm    integer,
  bearing_deg real,
  glide_deg   real,
  ident       text,
  icao        text,
  region      text,
  name        text                            -- name, or the runway for 4/5/14/15
);
create virtual table xp_navaids_rtree using rtree(id, min_lat, max_lat, min_lon, max_lon);

create view airports_vu as
  select a.*, p.name as pack, p.priority as pack_priority, c.name as country
    from xp_airports a left join xp_packs p on p.pack_id = a.pack_id
                       left join xp_countries c on c.country_id = a.country_id;

create view ramps_vu as
  select icao_id, icao, lat, lon, heading_deg, name, for_planes, width_code, operation_type,
         case when instr(lower(ifnull(for_planes, '')), 'helos') > 0 or instr(lower(ifnull(name, '')), 'heli') > 0 then 1 else 0 end as helos,
         case when instr(lower(ifnull(for_planes, '')), '|props|') > 0 or instr(lower(ifnull(name, '')), 'general') > 0 then 1 else 0 end as props,
         case when instr(lower(ifnull(for_planes, '')), 'turboprops') > 0 then 1 else 0 end as turboprops,
         case when instr(lower(ifnull(for_planes, '')), 'jet') > 0 then 1 else 0 end as jet,
         case when instr(lower(ifnull(for_planes, '')), 'heavy') > 0 then 1 else 0 end as heavy,
         case when instr(lower(ifnull(for_planes, '')), 'fighter') > 0 then 1 else 0 end as fighters,
         case when instr(lower(ifnull(name, '')), 'apron') > 0 then 1 else 0 end as apron,
         case when instr(lower(ifnull(name, '')), 'term') > 0 then 1 else 0 end as terminal,
         case when instr(lower(ifnull(name, '')), 'dock') > 0 or instr(lower(ifnull(name, '')), 'float') > 0 then 1 else 0 end as dock,
         case when instr(lower(ifnull(name, '')), 'fighter') > 0 or instr(lower(ifnull(operation_type, '')), 'military') > 0 then 1 else 0 end as military,
         1 as which_table
    from xp_ramps
  union all
  select icao_id, icao, lat, lon, heading_deg, name, '|helos|', 'B', 'general_aviation',
         1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2
    from xp_helipads;
)sql";

constexpr std::string_view k_create_indexes = R"sql(
create index if not exists xp_airports_icao_n1   on xp_airports (icao);
create index if not exists xp_airports_type_n2   on xp_airports (ap_type);
create index if not exists xp_airports_rank_n3   on xp_airports (rank);
create index if not exists xp_airports_pack_n4   on xp_airports (pack_id);
create index if not exists xp_runways_id_n1      on xp_runways (icao_id);
create index if not exists xp_runways_icao_n2    on xp_runways (icao);
create index if not exists xp_helipads_id_n1     on xp_helipads (icao_id);
create index if not exists xp_ramps_id_n1        on xp_ramps (icao_id);
create index if not exists xp_ap_meta_id_n1      on xp_ap_meta (icao_id);
create index if not exists xp_ap_freq_id_n1      on xp_ap_freq (icao_id);
create index if not exists xp_navaids_ident_n1   on xp_navaids (ident);
create index if not exists xp_navaids_icao_n2    on xp_navaids (icao);
create index if not exists xp_navaids_code_n3    on xp_navaids (code);
)sql";

} // namespace

bool drop_xp_tables_cai(database& db)
{
  bool ok = true;
  // Always "main.": unqualified, a missing table would be looked up in an attached
  // database too (the swap attaches the built file: its tables must not be dropped).
  for (const char* view : k_xp_views)
    ok = db.exec_cai(fmt::format("drop view if exists main.{}", view)) && ok;
  for (const char* table : k_xp_tables)
    ok = db.exec_cai(fmt::format("drop table if exists main.{}", table)) && ok;
  return ok;
}

bool create_xp_tables_cai(database& db)
{
  return drop_xp_tables_cai(db) && db.exec_cai(k_create_tables);
}

bool create_xp_indexes_cai(database& db)
{
  return db.exec_cai(k_create_indexes);
}

bool create_meta_table_cai(database& db)
{
  return db.exec_cai("create table if not exists mx_meta (key text primary key, value text)");
}

bool set_meta_cai(database& db, std::string_view key, std::string_view value)
{
  statement st = db.prepare_cai("insert into mx_meta (key, value) values (?1, ?2) on conflict(key) do update set value = excluded.value");
  st.bind_text_cai(1, key).bind_text_cai(2, value);
  return st.exec_cai();
}

std::optional<std::string> get_meta_cai(database& db, std::string_view key)
{
  statement st = db.prepare_cai("select value from mx_meta where key = ?1");
  st.bind_text_cai(1, key);
  if (st.valid_cai() && st.step_cai() == step_result::row)
    return st.column_text_cai(0);
  return std::nullopt;
}

} // namespace mx::db
