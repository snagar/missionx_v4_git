// =====================================================================================
// core/mission/io/random_pack.cpp
// Developer: Snagar.Dev
//
// Role:
//   Unpacks the missing parts of the random pack (see random_pack.hpp).
// =====================================================================================

#include "core/mission/io/random_pack.hpp"

#include <fstream>
#include <system_error>

#include <fmt/ranges.h>

#include "core/log/log.hpp"
#include "core/mission/io/paths.hpp"
#include "core/util/utf8_path.hpp"
#include "core/util/zip_reader.hpp"

namespace mx::mission::io
{

namespace fs = std::filesystem;

std::vector<std::string> random_pack_missing_cai(const fs::path& missions_folder)
{
  std::vector<std::string> missing;
  std::error_code          ec;
  const fs::path           pack = missions_folder / k_random_pack_name;
  for (const char* key : k_random_pack_keys)
  {
    const std::string k = key;
    const fs::path    p = k.empty() ? pack : pack / mx::util::from_utf8_cai(k);
    const bool        ok = k.empty() || k.back() == '/' ? fs::is_directory(p, ec) : fs::is_regular_file(p, ec);
    if (!ok)
      missing.push_back(std::string(k_random_pack_name) + "/" + k);
  }
  return missing;
}

pack_install_result ensure_random_pack_cai(const fs::path& zip_file, const fs::path& missions_folder)
{
  pack_install_result r;
  r.missing = random_pack_missing_cai(missions_folder);
  if (r.missing.empty())
    return r;
  std::error_code ec;
  if (!fs::is_regular_file(zip_file, ec))
  {
    r.how   = pack_install_result::what::no_source;
    r.error = "no " + mx::util::to_utf8_cai(zip_file);
    return r;
  }
  mx::util::zip_file zip;
  if (!zip.open_cai(zip_file, r.error))
  {
    r.how = pack_install_result::what::failed;
    return r;
  }

  // step 1: files at the top, or all inside one "random/" folder
  const std::string prefix = std::string(k_random_pack_name) + "/";
  bool              nested = !zip.entries_cai().empty();
  for (const auto& e : zip.entries_cai())
    nested = nested && e.name.compare(0, prefix.size(), prefix) == 0;

  // step 2: each missing file (never overwrite: the pack may be updated by other means)
  const fs::path dest = missions_folder / k_random_pack_name;
  fs::create_directories(dest, ec);
  for (const auto& e : zip.entries_cai())
  {
    const std::string rel = nested ? e.name.substr(prefix.size()) : e.name;
    if (rel.empty())
      continue;
    if (!mx::util::safe_zip_path_cai(rel))
    {
      LOG_WARN("random pack: skipped an unsafe name in the zip: {}", e.name);
      continue;
    }
    if (rel.compare(0, 8, "mission/") == 0)
      continue;   // the pilot's generated missions
    const fs::path target = dest / mx::util::from_utf8_cai(rel);
    if (e.is_dir())
    {
      fs::create_directories(target, ec);
      continue;
    }
    if (fs::exists(target, ec))
    {
      ++r.kept;
      continue;
    }
    std::string bytes;
    if (!zip.read_entry_cai(e, bytes, r.error))
    {
      r.how = pack_install_result::what::failed;
      return r;
    }
    fs::create_directories(target.parent_path(), ec);
    fs::path tmp = target;
    tmp += ".mxtmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out || !out.write(bytes.data(), static_cast<std::streamsize>(bytes.size())))
      {
        r.how   = pack_install_result::what::failed;
        r.error = "cannot write " + mx::util::to_utf8_cai(target);
        return r;
      }
    }
    fs::rename(tmp, target, ec);
    if (ec)
    {
      fs::remove(tmp, ec);
      r.how   = pack_install_result::what::failed;
      r.error = "cannot write " + mx::util::to_utf8_cai(target);
      return r;
    }
    ++r.added;
  }
  fs::create_directories(dest / k_mission_subfolder, ec);
  r.how = pack_install_result::what::extracted;
  return r;
}

// ---------------------------------------------------------------- keeper

random_pack_keeper_cai::~random_pack_keeper_cai()
{
  if (m_thread.joinable())
    m_thread.join();
}

random_pack_keeper_cai::random_pack_keeper_cai(fs::path zip_file, fs::path missions_folder)
  : m_zip(std::move(zip_file)), m_missions(std::move(missions_folder))
{
  set_random_folder_cai(m_missions / k_random_pack_name);   // build 89: "{random}/..." paths
}

void random_pack_keeper_cai::set_missions_folder_cai(fs::path folder)
{
  std::lock_guard lock(m_mutex);
  m_missions = std::move(folder);
  set_random_folder_cai(m_missions / k_random_pack_name);   // build 89
}

void random_pack_keeper_cai::ensure_async_cai()
{
  if (m_busy.load())
    return;
  fs::path missions;
  {
    std::lock_guard lock(m_mutex);
    missions = m_missions;
  }
  if (random_pack_missing_cai(missions).empty())
    return;   // the usual case: nothing to do, no thread
  if (m_thread.joinable())
    m_thread.join();
  m_busy   = true;
  m_thread = std::thread([this, missions] {
    const auto r = ensure_random_pack_cai(m_zip, missions);
    switch (r.how)
    {
      case pack_install_result::what::present: break;
      case pack_install_result::what::extracted:
        LOG_INFO("random pack: {} files added to {} ({} already there were kept; missing were: {})", r.added,
                 mx::util::to_utf8_cai(missions / k_random_pack_name), r.kept, fmt::join(r.missing, ", "));
        break;
      case pack_install_result::what::no_source: LOG_WARN("random pack: {} is missing parts and {}", mx::util::to_utf8_cai(missions), r.error); break;
      case pack_install_result::what::failed: LOG_ERROR("random pack: unpacking failed: {}", r.error); break;
    }
    m_busy = false;
  });
}

} // namespace mx::mission::io
