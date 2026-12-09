// =====================================================================================
// plugin/plugin.cpp
// Developer: Snagar.Dev
//
// Role:
//   The plugin shell: the five X-Plane entry points. For now it only proves the build
//   and the core library work inside X-Plane: on start it loads the mission schema
//   (the file next to the plugin first, the built-in copy second) and logs the result.
//
// Functions:
//   XPluginStart()          - names the plugin, finds its folder, loads the schema.
//   XPluginStop()           - frees everything.
//   XPluginEnable()         - nothing yet.
//   XPluginDisable()        - nothing yet.
//   XPluginReceiveMessage() - nothing yet.
//
// Flow:
//   X-Plane loads the .xpl -> XPluginStart -> XPluginEnable -> ... -> XPluginDisable
//   -> XPluginStop
//   Rule: no exception may leave any of these functions (CODING_STANDARD 8).
// =====================================================================================

#include <cstring>
#include <filesystem>
#include <memory>
#include <string>

#include <XPLMPlugin.h>
#include <XPLMUtilities.h>

#include "core/mission/io/schema_check.hpp"
#include "core/sha.hpp"
#include "core/util/utf8_path.hpp"

namespace
{

constexpr const char* k_plugin_name = "Mission-X v4";
constexpr const char* k_plugin_sig  = "snagar.dev.missionx";
constexpr const char* k_plugin_desc = "Mission-X: missions and flight plans for X-Plane.";

// The schema checker, created in XPluginStart and freed in XPluginStop.
std::unique_ptr<mx::mission::io::schema_checker_cai> g_schema_checker;

// Writes one line to X-Plane's Log.txt, with the plugin name in front.
void log_line_cai(const std::string& text)
{
  const std::string line = std::string("Mission-X: ") + text + "\n";
  XPLMDebugString(line.c_str());
}

// Copies a string into an X-Plane output buffer (X-Plane gives 256 bytes).
void copy_out_cai(char* out, const char* text)
{
  std::strncpy(out, text, 255);
  out[255] = '\0';
}

// The plugin's own folder: <X-Plane>/Resources/plugins/missionx_v4/ (any folder name works).
std::filesystem::path plugin_folder_cai()
{
  char path[2048] = {};
  XPLMGetPluginInfo(XPLMGetMyID(), nullptr, path, nullptr, nullptr);

  // path is ".../<plugin folder>/<platform>/missionx.xpl": go up two levels.
  return mx::util::from_utf8_cai(path).parent_path().parent_path();
}

} // namespace


// Names the plugin, finds its folder and loads the mission schema.
PLUGIN_API int XPluginStart(char* out_name, char* out_sig, char* out_desc)
{
  try
  {
    // step 1: tell X-Plane who we are
    copy_out_cai(out_name, k_plugin_name);
    copy_out_cai(out_sig, k_plugin_sig);
    copy_out_cai(out_desc, k_plugin_desc);

    // step 2: UTF-8 paths on all platforms
    XPLMEnableFeature("XPLM_USE_NATIVE_PATHS", 1);

    // step 3: load the schema (external file first, built-in copy second)
    const auto folder = plugin_folder_cai();
    log_line_cai(std::string("start: build ") + MX_GIT_SHA + ", folder " + mx::util::to_utf8_cai(folder));

    g_schema_checker = std::make_unique<mx::mission::io::schema_checker_cai>();
    mx::mission::io::load_report report;
    g_schema_checker->load_cai(folder / "schema" / "mission.schema.json", report);
    log_line_cai("schema: " + g_schema_checker->source_cai());
    for (const auto& r : report.results)
      log_line_cai(std::string("schema: ") + (r.level == mx::mission::io::severity::error ? "error: " : "warning: ") + r.text);

    return 1;
  }
  catch (const std::exception& ex)
  {
    log_line_cai(std::string("start: failed: ") + ex.what());
    return 0;
  }
  catch (...)
  {
    log_line_cai("start: failed with an unknown error");
    return 0;
  }
}

// Frees everything.
PLUGIN_API void XPluginStop(void)
{
  try
  {
    g_schema_checker.reset();
    log_line_cai("stop: done");
  }
  catch (...)
  {
  }
}

// Nothing to enable yet.
PLUGIN_API int XPluginEnable(void)
{
  return 1;
}

// Nothing to disable yet.
PLUGIN_API void XPluginDisable(void)
{
}

// No messages handled yet.
PLUGIN_API void XPluginReceiveMessage(XPLMPluginID /*from*/, int /*message*/, void* /*param*/)
{
}
