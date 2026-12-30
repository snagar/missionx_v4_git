#pragma once
// =====================================================================================
// core/nav/procedures.hpp
// Developer: Snagar.Dev
//
// Role:
//   One airport's procedures with every fix placed (build 49): the CIFP file, the fixes
//   from nav_index_cai, and the airport's MSA. The map (build 51) and the plate (build 52)
//   read this; the leg paths come in build 50.
//
//   procedures_service_cai reads it on a worker thread and keeps the last airports:
//     get_cai("KSKA", lat, lon) -> nullptr the first time (reading), the result later.
//   The first request also reads the fix / navaid / MSA files (a second or two), once
//   per data source. Changing the source drops everything read so far.
//
// Functions:
//   fix_key_cai()                  - "PAIGE|K1|PC": one key per CIFP fix.
//   assemble_procedures_cai()      - a read CIFP + the index -> airport_procedures.
//   load_airport_procedures_cai()  - the same, reading "<folder>/CIFP/<ICAO>.dat".
// =====================================================================================

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/nav/cifp_reader.hpp"
#include "core/nav/nav_index.hpp"
#include "core/nav/nav_source.hpp"

namespace mx::nav
{

inline constexpr std::size_t k_proc_cache_max_airports = 24;   // airports kept in memory

struct airport_procedures
{
  std::string                         icao;
  nav_source_info                     source;
  bool                                has_file{ false };   // false: the source has no CIFP file for it
  double                              lat{ 0.0 };          // the airport (the "near" point for fixes)
  double                              lon{ 0.0 };
  cifp_airport                        cifp;
  std::map<std::string, resolved_fix> fixes;               // by fix_key_cai()
  std::vector<msa_record>             msa;
  std::vector<resolved_fix>           msa_centers;         // build 66: msa[i]'s centre (found = false: unknown)
  std::vector<std::string>            missing;             // fixes not found ("ident region")

  [[nodiscard]] const resolved_fix* fix_cai(const fix_ref& ref) const;
  // The navaids a procedure uses (its fixes and recommended navaids that are VOR, NDB, DME
  // or localizer), each once, in the order met. For the plate and the map (SID / STAR too).
  [[nodiscard]] std::vector<const resolved_fix*> navaids_of_cai(const procedure& p) const;
  [[nodiscard]] std::size_t count_cai(proc_kind kind) const;
};

std::string fix_key_cai(const fix_ref& ref);

airport_procedures assemble_procedures_cai(const nav_index_cai& index, cifp_airport cifp, const nav_source_info& source, double lat, double lon);
airport_procedures load_airport_procedures_cai(const nav_index_cai& index, const nav_source_info& source, const std::string& icao, double lat,
                                               double lon);

class procedures_service_cai
{
public:
  explicit procedures_service_cai(std::filesystem::path xplane_root, nav_source wanted = nav_source::custom);
  ~procedures_service_cai();
  procedures_service_cai(const procedures_service_cai&)            = delete;
  procedures_service_cai& operator=(const procedures_service_cai&) = delete;

  // A new source (or a new X-Plane folder) drops what was read.
  void set_source_cai(nav_source wanted);
  void set_root_cai(const std::filesystem::path& xplane_root);
  [[nodiscard]] const nav_source_info& source_cai() const { return m_source; }

  // Main thread. The airport's procedures, or nullptr while they are read (the read starts
  // here; one airport at a time, the last asked wins).
  std::shared_ptr<const airport_procedures> get_cai(const std::string& icao, double lat, double lon);
  [[nodiscard]] bool        busy_cai() const { return m_job.has_value(); }
  // 103: the fixes and navaids (the flight plan's route words); nullptr until read. Main thread.
  [[nodiscard]] std::shared_ptr<const nav_index_cai> index_cai();
  // 103: start reading them without an airport (nothing when read or reading)
  void request_index_cai();
  // "Reading the navigation data (Custom Data, AIRAC 2612) ..." / "" when idle
  [[nodiscard]] std::string status_cai() const;

private:
  struct job_result
  {
    std::shared_ptr<nav_index_cai>            index;
    std::shared_ptr<const airport_procedures> procedures;
  };
  struct job
  {
    std::string             icao;
    int                     generation{ 0 };
    bool                    reads_index{ false };
    std::future<job_result> result;
  };
  struct wanted_airport
  {
    std::string icao;
    double      lat{ 0.0 };
    double      lon{ 0.0 };
  };

  void poll_cai();
  void start_cai(const wanted_airport& w);
  void reset_cai();

  std::filesystem::path                                            m_root;
  nav_source                                                       m_wanted{ nav_source::custom };
  nav_source_info                                                  m_source;
  std::shared_ptr<nav_index_cai>                                   m_index;
  std::map<std::string, std::shared_ptr<const airport_procedures>> m_cache;
  std::vector<std::string>                                         m_cache_order;   // oldest first
  std::optional<job>                                               m_job;
  std::optional<wanted_airport>                                    m_next;   // asked while a job runs
  int                                                              m_generation{ 0 };
  std::shared_ptr<std::atomic<bool>>                               m_stop{ std::make_shared<std::atomic<bool>>(false) };
};

} // namespace mx::nav
