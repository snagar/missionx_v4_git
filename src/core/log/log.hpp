#pragma once
// =====================================================================================
// core/log/log.hpp
// Developer: Snagar.Dev
//
// Role:
//   Logging, over loguru (ported from Shared Cockpit):
//     * every message goes to "<directory>/<plugin name>.log"
//       (rotated: .log -> .log.1 -> .log.2 at start-up and when the file grows past
//       k_log_max_file_size; the last k_log_kept_copies logs are kept)
//     * optionally mirrored to X-Plane's Log.txt (the plugin: warnings and errors)
//   No X-Plane in here: the plugin passes XPLMDebugString as the mirror sink, the tests
//   and the test app a console printer.
//
// Use the macros; they add the calling function. Start the text with its area:
//     LOG_INFO("mission load: {} legs", n);   ->  "[load_mission_cai] mission load: 2 legs"
//     LOG_DEBUG("value={}", v);               ->  "[read_cai:42] value=7"
// __func__ is "operator()" inside a lambda, so lambdas log with the *_AS macros:
//     auto lmbda_on_click = [&]() { LOG_INFO_AS("lmbda_on_click", "designer: clicked {}", id); };
//
// Functions:
//   init_cai() / shutdown_cai()      - start / stop the log file.
//   set_mirror_sink_cai()            - where mirrored lines go (XPLMDebugString).
//   flush_mirror_cai()               - writes lines other threads left for the mirror
//                                      (call on the main thread, every flight loop).
//   set_mirror_to_xplane_cai(), set_mirror_level_cai(), mirror_cai()
//   set_level_cai(), default_level_cai(), is_enabled_cai(), log_file_path_cai()
//
// Thread safety:
//   Any thread may log. The mirror sink is only called on the main thread when
//   set_mirror_sink_cai(..., true) was used; other threads' lines wait for
//   flush_mirror_cai().
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

#include <fmt/format.h>

namespace mx::log
{

inline constexpr std::uintmax_t k_log_max_file_size = 5u * 1024u * 1024u;   // a new file is started past this size
inline constexpr int            k_log_kept_copies   = 2;                    // <plugin>.log.1 .. .2

enum class level : int
{
  error   = -2,
  warning = -1,
  info    = 0,
  debug   = 1,
  trace   = 2,   // step by step; only for the ticked trace categories (LOG_TRACE)
};

// Trace categories (a bit each): LOG_TRACE(category, ...) writes only when the level is
// trace AND its category is ticked (Settings > General). One atomic read when off.
enum class trace_cat : unsigned
{
  objects       = 1u << 0,   // 3D objects: browser, preview, scene placement, ground probes
  mission_files = 1u << 1,   // load, save, checks, the converter
  engine        = 1u << 2,   // legs, tasks, triggers, messages
  sound         = 1u << 3,
  map_cues      = 1u << 4,
  network       = 1u << 5,   // Pro activation code, downloads
  ui            = 1u << 6,   // windows and panels
  database      = 1u << 7,   // the X-Plane data database: apt.dat / earth_nav.dat build, queries (DB1)
  weather       = 1u << 8,   // build 69 fix4: METAR (later TAF, winds); HTTP itself is "network"
  generate      = 1u << 9,   // build 82: Generate: place search, picking, legs built in flight
};
inline constexpr unsigned k_trace_all = 0x3FFu;

// The name shown in the log and in Settings ("3D objects"), and the settings key ("objects").
const char* trace_cat_name_cai(trace_cat cat);
const char* trace_cat_key_cai(trace_cat cat);
inline constexpr trace_cat k_trace_cats[] = { trace_cat::objects, trace_cat::mission_files, trace_cat::engine, trace_cat::sound,
                                              trace_cat::map_cues, trace_cat::network, trace_cat::ui, trace_cat::database,
                                              trace_cat::weather, trace_cat::generate };

// The ticked categories (bits of trace_cat).
void     set_trace_categories_cai(unsigned mask);
unsigned trace_categories_cai();

// True when LOG_TRACE(cat) writes: the level is trace and the category is ticked.
bool trace_on_cai(trace_cat cat);

// "error" / "warning" / "info" / "debug" / "trace" <-> level (unknown text = info).
const char* level_key_cai(level lvl);
level       level_from_key_cai(const std::string& key);

// Starts logging into <directory>/<plugin_name>.log. Safe to call more than once.
bool init_cai(std::string_view plugin_name, const std::filesystem::path& directory);

// Flushes and closes the log file.
void shutdown_cai();

// Where mirrored lines go. No sink = no mirror.
using mirror_sink = void (*)(const char* line);

// main_thread_only: only the calling thread calls the sink; other threads' lines wait
// for flush_mirror_cai().
void set_mirror_sink_cai(mirror_sink sink, bool main_thread_only = false);

// Writes the lines other threads left for the mirror. Call it on the main thread.
void flush_mirror_cai();

// Mirror every message (of the mirror level) to the sink.
void set_mirror_to_xplane_cai(bool enabled);

// Only messages of this level and more important are mirrored.
void set_mirror_level_cai(level lvl);

// One line straight to the mirror, not to the plugin log.
void mirror_cai(std::string_view line);

// Messages above this level are dropped.
void set_level_cai(level lvl);

// The build's level: debug in a Debug build, info in a Release build.
level default_level_cai();

// True when messages of this level are written.
bool is_enabled_cai(level lvl);

// The log file in use.
std::filesystem::path log_file_path_cai();

// Writes an already formatted message.
void write_cai(level lvl, const char* file, unsigned line, std::string_view message);

// Formats and writes a message, prefixed with the calling function.
template <class... Args>
void format_cai(level lvl, const char* file, unsigned line, const char* func, fmt::format_string<Args...> format, Args&&... args)
{
  if (!is_enabled_cai(lvl))
    return;
  const std::string body = fmt::format(format, std::forward<Args>(args)...);
  if (lvl == level::debug)
    write_cai(lvl, file, line, fmt::format("[{}:{}] {}", func, line, body));
  else
    write_cai(lvl, file, line, fmt::format("[{}] {}", func, body));
}

} // namespace mx::log

// --- Logging macros ------------------------------------------------------------------
#define MX_LOG_IMPL(lvl, func, format, ...) \
  ::mx::log::format_cai((lvl), __FILE__, __LINE__, (func), format __VA_OPT__(, ) __VA_ARGS__)

#define LOG_ERROR(format, ...) MX_LOG_IMPL(::mx::log::level::error, __func__, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_WARN(format, ...)  MX_LOG_IMPL(::mx::log::level::warning, __func__, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_INFO(format, ...)  MX_LOG_IMPL(::mx::log::level::info, __func__, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_DEBUG(format, ...) MX_LOG_IMPL(::mx::log::level::debug, __func__, format __VA_OPT__(, ) __VA_ARGS__)

// LOG_TRACE(objects, "read {} in {} ms", file, ms): the category without "trace_cat::".
// Nothing is formatted unless trace_on_cai(category).
#define LOG_TRACE(cat, format, ...)                                                                        \
  do                                                                                                       \
  {                                                                                                        \
    if (::mx::log::trace_on_cai(::mx::log::trace_cat::cat))                                                \
      MX_LOG_IMPL(::mx::log::level::trace, __func__, "[" #cat "] " format __VA_OPT__(, ) __VA_ARGS__);     \
  } while (false)

// For lambdas: pass the lambda's name ("lmbda_...") instead of __func__.
#define LOG_ERROR_AS(name, format, ...) MX_LOG_IMPL(::mx::log::level::error, name, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_WARN_AS(name, format, ...)  MX_LOG_IMPL(::mx::log::level::warning, name, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_INFO_AS(name, format, ...)  MX_LOG_IMPL(::mx::log::level::info, name, format __VA_OPT__(, ) __VA_ARGS__)
#define LOG_DEBUG_AS(name, format, ...) MX_LOG_IMPL(::mx::log::level::debug, name, format __VA_OPT__(, ) __VA_ARGS__)
// build 69 fix4: trace from a lambda
#define LOG_TRACE_AS(name, cat, format, ...)                                                               \
  do                                                                                                       \
  {                                                                                                        \
    if (::mx::log::trace_on_cai(::mx::log::trace_cat::cat))                                                \
      MX_LOG_IMPL(::mx::log::level::trace, name, "[" #cat "] " format __VA_OPT__(, ) __VA_ARGS__);         \
  } while (false)
