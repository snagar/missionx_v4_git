#pragma once
// =====================================================================================
// core/objects/object_library.hpp
// Developer: Snagar.Dev
//
// Role:
//   Finds the 3D objects (.obj only) a mission can use (step 14a, the object browser):
//   the scenery packs, the virtual names their library.txt exports, and - for a pack
//   without a library - the .obj files in its folders. Filesystem only (no XPLM), so the
//   slow parts can run on a worker thread.
//
// Main types:
//   scenery_pack   - one pack: name, folder, disabled, has a library.txt, X-Plane's own.
//   library_entry  - one exported object: its virtual name and the real file (in the pack).
//   object_cache_cai - remembers the .obj files of packs without a library
//                    (<plugin>/cache/objects.json), keyed by the pack folder's time.
//
// Functions:
//   list_packs_cai()       - X-Plane's own libraries (Resources/default scenery), then
//                            Custom Scenery in scenery_packs.ini order (disabled ones too,
//                            marked), then folders the .ini does not list.
//   read_library_cai()     - the .obj exports of a library.txt (EXPORT, EXPORT_EXTEND,
//                            EXPORT_RATIO, EXPORT_BACKUP); one entry per virtual name.
//   scan_obj_files_cai()   - every .obj under a folder (relative paths, '/' separators);
//                            stops early when "cancel" turns true; "found" counts.
//   physical_path_for_mission_cai() - the text to write in a mission for a physical file:
//                            relative to the mission folder when possible, else absolute.
// =====================================================================================

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace mx::objects
{

struct scenery_pack
{
  std::string           name;            // folder name (X-Plane's own: "X-Plane: <folder>")
  std::filesystem::path folder;
  bool                  disabled{ false };
  bool                  has_library{ false };
  bool                  is_default{ false };   // from Resources/default scenery
};

struct library_entry
{
  std::string virtual_path;   // "lib/airport/vehicles/truck.obj"
  std::string real_file;      // relative to the pack folder ("objects/truck.obj")
};

// The packs (see the file comment). Missing folders give an empty list.
std::vector<scenery_pack> list_packs_cai(const std::filesystem::path& xplane_root);

// The .obj exports of a library.txt, sorted by virtual name.
std::vector<library_entry> read_library_cai(const std::filesystem::path& library_txt);

// Every .obj under "folder" (relative, '/' separators), sorted.
std::vector<std::string> scan_obj_files_cai(const std::filesystem::path& folder, const std::atomic<bool>& cancel,
                                            std::atomic<int>& found);

// The path to write in a mission for a physical .obj: relative to "mission_dir" when the
// mission is saved and the file is on the same drive, else the full path (the checks warn).
std::string physical_path_for_mission_cai(const std::filesystem::path& obj_file, const std::filesystem::path& mission_dir);

// object_cache_cai
// Role: the .obj lists of packs without a library, kept between X-Plane runs. Thread safe.
class object_cache_cai
{
public:
  explicit object_cache_cai(std::filesystem::path file) : m_file(std::move(file)) {}

  void load_cai();
  void save_cai() const;

  // The list for "folder" when the folder did not change since it was stored.
  std::optional<std::vector<std::string>> get_cai(const std::filesystem::path& folder) const;
  void put_cai(const std::filesystem::path& folder, std::vector<std::string> files);

  // The folder's change time as a number (0 when unknown).
  static std::int64_t folder_time_cai(const std::filesystem::path& folder);

private:
  struct entry
  {
    std::int64_t             time{ 0 };
    std::vector<std::string> files;
  };

  std::filesystem::path        m_file;
  mutable std::mutex           m_mutex;
  std::map<std::string, entry> m_entries;   // UTF-8 folder -> list
};

} // namespace mx::objects
