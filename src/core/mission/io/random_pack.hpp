#pragma once
// =====================================================================================
// core/mission/io/random_pack.hpp
// Developer: Snagar.Dev
//
// Role:
//   Keeps the required "random" pack in the missions folder, as v3 did (build 33). The
//   plugin ships assets/random_pack.zip; when a key part of <missions folder>/random is
//   missing, the zip is unpacked there.
//
//   No versions: the installed pack may be updated by other means (e.g. Skunkcrafts), so
//   a file that is already there is NEVER overwritten; only missing files are added.
//   Anything under mission/ in the zip is skipped (the generated missions belong to the
//   pilot); random/mission/ is created empty when missing.
//
//   Key parts (k_random_pack_keys): random/, random/obj/land_hover01.obj, random/mission/.
//   The zip may hold the files at its top or inside one "random/" folder.
//
//   Missions point to the pack's objects with "{random}/obj/land_hover01.obj" (build 89,
//   k_default_marker_file): the random pack of the missions folder, wherever the mission pack is.
//   Older files use "../random/obj/..." (from their own pack folder); those still work.
//   The keeper tells paths.hpp where the random pack is (set_random_folder_cai).
//
// Functions / classes:
//   random_pack_missing_cai()  - the key parts that are missing (empty = fine)
//   ensure_random_pack_cai()   - unpacks the missing files (blocking)
//   random_pack_keeper_cai     - the same on a worker thread (plugin start, before a
//                                mission is opened, test-flown or flown)
// =====================================================================================

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mx::mission::io
{

inline constexpr const char* k_random_pack_name    = "random";
inline constexpr const char* k_random_pack_zip     = "random_pack.zip";
// build 89: "{random}/..." = the random pack in the missions folder, wherever the mission pack is
// (was "../random/obj/...": a pack moved out of the missions folder lost them; old files still work)
inline constexpr const char* k_default_marker_file = "{random}/obj/marker_five_parts_02.obj";   // build 47: the target marker (as v3)
inline constexpr const char* k_default_ring_file   = "{random}/obj/land_hover01.obj";          // the ring markers (v3's land and hover marker)
inline constexpr const char* k_random_pack_keys[]  = { "", "obj/land_hover01.obj", "obj/marker_five_parts_02.obj", "mission/" };   // under random/

struct pack_install_result
{
  enum class what
  {
    present,     // nothing was missing
    extracted,   // missing files were added
    no_source,   // the plugin has no assets/random_pack.zip
    failed,
  };
  what                     how{ what::present };
  int                      added{ 0 };   // files written
  int                      kept{ 0 };    // files already there (left as they are)
  std::vector<std::string> missing;      // the key parts that were missing
  std::string              error;
};

std::vector<std::string> random_pack_missing_cai(const std::filesystem::path& missions_folder);
pack_install_result      ensure_random_pack_cai(const std::filesystem::path& zip_file, const std::filesystem::path& missions_folder);

class random_pack_keeper_cai
{
public:
  random_pack_keeper_cai(std::filesystem::path zip_file, std::filesystem::path missions_folder);
  ~random_pack_keeper_cai();

  // Checks (fast) and, when a key part is missing, unpacks on a worker thread.
  void ensure_async_cai();
  void set_missions_folder_cai(std::filesystem::path folder);   // the setting changed
  [[nodiscard]] bool busy_cai() const { return m_busy.load(); }

private:
  std::filesystem::path m_zip;
  std::filesystem::path m_missions;
  std::thread           m_thread;
  std::atomic<bool>     m_busy{ false };
  std::mutex            m_mutex;
};

} // namespace mx::mission::io
