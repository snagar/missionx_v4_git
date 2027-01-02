// =====================================================================================
// core/nav/procedures.cpp
// Developer: Snagar.Dev
//
// Role:
//   One airport's procedures, placed, and the worker that reads them (see procedures.hpp).
// =====================================================================================

#include "core/nav/procedures.hpp"

#include "core/log/log.hpp"

#include <algorithm>
#include <chrono>
#include <system_error>

namespace mx::nav
{

namespace fs = std::filesystem;

std::string fix_key_cai(const fix_ref& ref)
{
  std::string k = ref.ident;
  k += '|';
  k += ref.region;
  k += '|';
  k += ref.section;
  k += ref.subsection;
  return k;
}

const resolved_fix* airport_procedures::fix_cai(const fix_ref& ref) const
{
  const auto it = fixes.find(fix_key_cai(ref));
  return it == fixes.end() ? nullptr : &it->second;
}

std::vector<const resolved_fix*> airport_procedures::navaids_of_cai(const procedure& p) const
{
  std::vector<const resolved_fix*> out;
  auto lmbda_add = [&](const fix_ref& ref) {
    if (ref.empty())
      return;
    const auto* f = fix_cai(ref);
    if (f == nullptr || !f->found)
      return;
    if (f->kind != fix_kind::vor && f->kind != fix_kind::ndb && f->kind != fix_kind::dme && f->kind != fix_kind::localizer)
      return;
    for (const auto* x : out)
      if (x == f)
        return;
    out.push_back(f);
  };
  for (const auto& t : p.transitions)
    for (const auto& l : t.legs)
    {
      lmbda_add(l.fix);
      lmbda_add(l.navaid);
      lmbda_add(l.center);
    }
  return out;
}

std::size_t airport_procedures::count_cai(proc_kind kind) const
{
  return static_cast<std::size_t>(std::count_if(cifp.procedures.begin(), cifp.procedures.end(), [&](const procedure& p) { return p.kind == kind; }));
}

airport_procedures assemble_procedures_cai(const nav_index_cai& index, cifp_airport cifp, const nav_source_info& source, double lat, double lon)
{
  airport_procedures out;
  out.icao     = cifp.icao;
  out.source   = source;
  out.has_file = true;
  out.lat      = lat;
  out.lon      = lon;
  out.cifp     = std::move(cifp);
  auto lmbda_place = [&](const fix_ref& ref) {
    if (ref.empty())
      return;
    const auto key = fix_key_cai(ref);
    if (out.fixes.count(key) != 0)
      return;
    auto f = index.resolve_cai(ref, out.icao, lat, lon, &out.cifp);
    if (!f.found)
      out.missing.push_back(ref.ident + (ref.region.empty() ? "" : " " + ref.region));
    out.fixes.emplace(key, std::move(f));
  };
  for (const auto& p : out.cifp.procedures)
    for (const auto& t : p.transitions)
      for (const auto& l : t.legs)
      {
        lmbda_place(l.fix);
        lmbda_place(l.navaid);
        lmbda_place(l.center);
      }
  out.msa = index.msa_of_cai(out.icao);
  // build 66: where each MSA circle is (the airport, a runway, else a navaid or a waypoint)
  for (const auto& m : out.msa)
  {
    fix_ref ref;
    ref.ident  = m.center;
    ref.region = m.region;
    if (m.center == out.icao)
    {
      ref.section    = 'P';
      ref.subsection = 'A';
    }
    else if (m.center.size() > 2 && m.center.compare(0, 2, "RW") == 0)
    {
      ref.section    = 'P';
      ref.subsection = 'G';
    }
    else
      ref.section = 'D';   // a navaid first, else a waypoint with that name
    out.msa_centers.push_back(index.resolve_cai(ref, out.icao, lat, lon, &out.cifp));
  }
  return out;
}

airport_procedures load_airport_procedures_cai(const nav_index_cai& index, const nav_source_info& source, const std::string& icao, double lat,
                                               double lon)
{
  auto cifp = read_cifp_file_cai(source.folder / "CIFP" / (icao + ".dat"), icao);
  if (!cifp)
  {
    airport_procedures none;
    none.icao   = icao;
    none.source = source;
    none.lat    = lat;
    none.lon    = lon;
    return none;   // has_file = false
  }
  return assemble_procedures_cai(index, std::move(*cifp), source, lat, lon);
}

// ------------------------------------------------------------------------------------
// procedures_service_cai
// ------------------------------------------------------------------------------------

procedures_service_cai::procedures_service_cai(fs::path xplane_root, nav_source wanted) : m_root(std::move(xplane_root)), m_wanted(wanted)
{
  m_source = pick_nav_source_cai(m_root, m_wanted);
}

procedures_service_cai::~procedures_service_cai()
{
  m_stop->store(true);
  if (m_job && m_job->result.valid())
    m_job->result.wait();
}

void procedures_service_cai::reset_cai()
{
  // a running job finishes on its own; its result is dropped (older generation)
  ++m_generation;
  m_index.reset();
  m_cache.clear();
  m_cache_order.clear();
  m_next.reset();
  m_source = pick_nav_source_cai(m_root, m_wanted);
}

void procedures_service_cai::set_source_cai(nav_source wanted)
{
  if (wanted == m_wanted)
    return;
  m_wanted = wanted;
  reset_cai();
}

void procedures_service_cai::set_root_cai(const fs::path& xplane_root)
{
  if (xplane_root == m_root)
    return;
  m_root = xplane_root;
  reset_cai();
}

std::string procedures_service_cai::status_cai() const
{
  if (!m_job)
    return {};
  return m_job->reads_index ? "Reading the navigation data (" + m_source.label_cai() + ") ..." : "Reading the procedures of " + m_job->icao + " ...";
}

void procedures_service_cai::start_cai(const wanted_airport& w)
{
  job j;
  j.icao        = w.icao;
  j.generation  = m_generation;
  j.reads_index = m_index == nullptr;
  auto index    = m_index;
  auto source   = m_source;
  auto stop     = m_stop;
  j.result      = std::async(std::launch::async, [index, source, stop, w]() mutable {
    job_result r;
    if (index == nullptr)
    {
      index = std::make_shared<nav_index_cai>();
      if (source.available)
      {
        index->load_cai(source.folder, stop.get());
        // build 115: counts only (the data itself is licensed: never logged)
        const auto& fixes = index->stats_cai();
        const auto& awy   = index->airways_cai().stats_cai();
        LOG_INFO("nav data: {}: {} fixes, {} navaids, {} airway segments on {} airways ({} ends not found), {} grid MORA squares", source.label_cai(), fixes.fixes,
                 fixes.navaids, awy.segments, awy.airways, awy.ends_not_found, index->mora_squares_cai());
      }
    }
    r.index = index;
    if (!stop->load() && !w.icao.empty())   // 103: "" = the index only
      r.procedures = std::make_shared<const airport_procedures>(load_airport_procedures_cai(*index, source, w.icao, w.lat, w.lon));
    return r;
  });
  m_job = std::move(j);
}

void procedures_service_cai::poll_cai()
{
  if (!m_job || m_job->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  auto r          = m_job->result.get();
  const bool same = m_job->generation == m_generation;
  m_job.reset();
  if (same)
  {
    if (m_index == nullptr)
      m_index = r.index;
    if (r.procedures)
    {
      const auto& icao = r.procedures->icao;
      m_cache[icao]    = r.procedures;
      m_cache_order.erase(std::remove(m_cache_order.begin(), m_cache_order.end(), icao), m_cache_order.end());
      m_cache_order.push_back(icao);
      while (m_cache_order.size() > k_proc_cache_max_airports)
      {
        m_cache.erase(m_cache_order.front());
        m_cache_order.erase(m_cache_order.begin());
      }
    }
  }
  if (m_next)
  {
    const auto w = *m_next;
    m_next.reset();
    if (m_cache.count(w.icao) == 0)
      start_cai(w);
  }
}

std::shared_ptr<const nav_index_cai> procedures_service_cai::index_cai()
{
  poll_cai();
  return m_index;
}

void procedures_service_cai::request_index_cai()
{
  poll_cai();
  if (m_index == nullptr && !m_job && m_source.available)
    start_cai(wanted_airport{});
}

std::shared_ptr<const airport_procedures> procedures_service_cai::get_cai(const std::string& icao, double lat, double lon)
{
  poll_cai();
  if (const auto it = m_cache.find(icao); it != m_cache.end())
    return it->second;
  const wanted_airport w{ icao, lat, lon };
  if (!m_job)
    start_cai(w);
  else if (m_job->icao != icao)
    m_next = w;   // the last asked wins
  return nullptr;
}

} // namespace mx::nav
