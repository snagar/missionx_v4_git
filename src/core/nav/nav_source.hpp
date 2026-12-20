#pragma once
// =====================================================================================
// core/nav/nav_source.hpp
// Developer: Snagar.Dev
//
// Role:
//   Where the navigation data for procedures comes from (build 49):
//     custom   - "<X-Plane>/Custom Data" (the user's own data, for example a Navigraph
//                subscription; it is the user's licence: we only read it, we never copy it)
//     xplane   - "<X-Plane>/Resources/default data" (the data X-Plane comes with)
//   The setting "nav_data_source" picks one ("custom" by default). When the picked folder
//   has no CIFP folder, the other one is used, and the info says so.
//
// Functions:
//   nav_folder_cai()        - the folder of a source.
//   nav_source_info_cai()   - is it there, and its AIRAC cycle ("2612").
//   pick_nav_source_cai()   - the wanted source, else the other one that is there.
//   nav_source_from_text_cai() / nav_source_text_cai() - "custom" / "xplane".
// =====================================================================================

#include <filesystem>
#include <string>

namespace mx::nav
{

enum class nav_source
{
  custom,
  xplane,
};

inline constexpr const char* k_default_nav_source = "custom";

struct nav_source_info
{
  nav_source            source{ nav_source::custom };
  std::filesystem::path folder;
  bool                  available{ false };   // it has a CIFP folder
  bool                  fallback{ false };    // the wanted source was missing, this is the other one
  std::string           cycle;                // "2612", or "" when unknown

  // "Custom Data, AIRAC 2612" / "X-Plane data, AIRAC 1802"
  [[nodiscard]] std::string label_cai() const;
};

std::filesystem::path nav_folder_cai(const std::filesystem::path& xplane_root, nav_source source);
nav_source_info       nav_source_info_cai(const std::filesystem::path& xplane_root, nav_source source);
nav_source_info       pick_nav_source_cai(const std::filesystem::path& xplane_root, nav_source wanted);

nav_source  nav_source_from_text_cai(const std::string& text);   // anything but "xplane" = custom
const char* nav_source_text_cai(nav_source source);

// The cycle from "cycle_info.txt" ("AIRAC cycle    : 2612"), else from the header of
// earth_fix.dat / earth_nav.dat ("... data cycle 2612, ..."). "" when not found.
std::string read_cycle_cai(const std::filesystem::path& folder);

} // namespace mx::nav
