// =====================================================================================
// core/log/log.cpp
// Developer: Snagar.Dev
//
// Role:
//   Logging with loguru: the rotating plugin log file and the mirror to X-Plane's
//   Log.txt (see log.hpp). Ported from Shared Cockpit.
// =====================================================================================

#include "core/log/log.hpp"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <loguru.hpp>

#include "core/util/utf8_path.hpp"

namespace mx::log
{

namespace fs = std::filesystem;

namespace {

constexpr char k_file_sink_id[]   = "missionx_file";
constexpr char k_xplane_sink_id[] = "missionx_xplane";

struct state_data
{
    std::mutex     mutex;              // guards file, path, size
    std::FILE*     file = nullptr;
    fs::path       path;
    std::uintmax_t size = 0;
    std::string    plugin_name = "missionx_v4";
    bool           active = false;
};

// The logger's one state.
state_data& the_state_cai()
{
    static state_data state;
    return state;
}

std::atomic<bool> g_mirror_to_xplane{ true };
std::atomic<int>  g_mirror_level{static_cast<int>(level::debug)};   // mirrored: this level and more important
#ifdef NDEBUG
std::atomic<int>  g_level{static_cast<int>(level::info)};
#else
std::atomic<int>  g_level{static_cast<int>(level::debug)};
#endif

// The tag written before a message of `level` in X-Plane's Log.txt.
const char* level_tag_cai(level lvl)
{
    switch (lvl)
  {
        case level::error:   return "ERROR ";
        case level::warning: return "WARN ";
        case level::debug:   return "DEBUG ";
        default:             return "";
    }
}

std::atomic<mirror_sink> g_mirror_sink{nullptr};
std::atomic<bool>       g_mirror_main_only{false};   // the sink may only be called on the main thread (XPLMDebugString)
std::thread::id         g_main_thread;              // the thread that set the sink
constexpr std::size_t   k_max_pending = 64;         // lines from other threads kept until flush_mirror_cai

// Lines written on other threads, waiting for the main thread.
struct pending_data
{
    std::mutex               mutex;
    std::vector<std::string> lines;
    std::size_t              dropped = 0;
};

// The one queue of pending lines.
pending_data& the_pending_cai()
{
    static pending_data pending;
    return pending;
}

// Writes one line to the mirror (X-Plane's Log.txt in the plugin, the console in the tools).
// Another thread's line waits for flush_mirror_cai: X-Plane's SDK may only be called on its main thread.
void xplane_line_cai(level lvl, std::string_view message)
{
    const mirror_sink sink = g_mirror_sink.load();
    if (!sink)
        return;
    std::string line = fmt::format("{}: {}{}\n", the_state_cai().plugin_name, level_tag_cai(lvl), message);
    if (g_mirror_main_only.load() && std::this_thread::get_id() != g_main_thread) {
        pending_data& pending = the_pending_cai();
        std::lock_guard<std::mutex> lock(pending.mutex);
        if (pending.lines.size() < k_max_pending)
            pending.lines.push_back(std::move(line));
        else
            ++pending.dropped;
        return;
    }
    sink(line.c_str());
}

// <base>.<copy_number>
fs::path numbered_cai(const fs::path& base, int copy_number)
{
    fs::path numbered = base;
    numbered += "." + std::to_string(copy_number);
    return numbered;
}

// <plugin>.log.1 -> .2, <plugin>.log -> .1 (the oldest copy is dropped).
void rotate_files_cai(const fs::path& base)
{
    std::error_code ec;
    fs::remove(numbered_cai(base, k_log_kept_copies), ec);
    for (int i = k_log_kept_copies - 1; i >= 1; --i) {
        if (fs::exists(numbered_cai(base, i), ec))
            fs::rename(numbered_cai(base, i), numbered_cai(base, i + 1), ec);
    }
    if (fs::exists(base, ec) && fs::file_size(base, ec) > 0)
        fs::rename(base, numbered_cai(base, 1), ec);
}

// Opens the log file for writing. The caller holds the_state_cai().mutex.
bool open_file_cai()
{
    state_data& state = the_state_cai();
#if defined(_WIN32)
    state.file = _wfopen(state.path.c_str(), L"w");        // wide path: non-ASCII folders work
#else
    state.file = std::fopen(state.path.c_str(), "w");
#endif
    state.size = 0;
    return state.file != nullptr;
}

// loguru sink: appends a message to the log file, rotating it when too big.
void file_sink_cai(void*, const loguru::Message& message)
{
    state_data& state = the_state_cai();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.file)
        return;
    const std::string line = fmt::format("{}{}{}{}\n", message.preamble, message.indentation, message.prefix,
                                         message.message);
    std::fwrite(line.data(), 1, line.size(), state.file);
    std::fflush(state.file);                       // keep the log complete if X-Plane crashes
    state.size += line.size();
    if (state.size >= k_log_max_file_size) {
        std::fclose(state.file);
        state.file = nullptr;
        rotate_files_cai(state.path);
        open_file_cai();
    }
}

// loguru sink: flushes the log file.
void file_sink_flush_cai(void*)
{
    state_data& state = the_state_cai();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.file)
        std::fflush(state.file);
}

// loguru sink: closes the log file.
void file_sink_close_cai(void*)
{
    state_data& state = the_state_cai();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.file) {
        std::fclose(state.file);
        state.file = nullptr;
    }
}

// loguru: the name shown for the Debug / Trace levels ("DBG" / "TRC"); nullptr = loguru's default.
const char* verbosity_name_cai(loguru::Verbosity verbosity)
{
    if (verbosity == static_cast<loguru::Verbosity>(level::debug))
        return "DBG";
    if (verbosity == static_cast<loguru::Verbosity>(level::trace))
        return "TRC";
    return nullptr;
}

// loguru sink: copies a message to X-Plane's Log.txt when mirroring is on.
void xplane_sink_cai(void*, const loguru::Message& message)
{
    if (g_mirror_to_xplane.load() && message.verbosity <= g_mirror_level.load())
        xplane_line_cai(static_cast<level>(message.verbosity), message.message);
}

} // namespace

// Starts logging into <directory>/<plugin_name>.log.
bool init_cai(std::string_view plugin_name, const fs::path& directory)
{
    state_data& state = the_state_cai();
    if (state.active)
        shutdown_cai();
    state.plugin_name = std::string(plugin_name);

    // loguru without loguru::init(): no signal handlers inside X-Plane, no argv parsing.
    loguru::g_stderr_verbosity = loguru::Verbosity_OFF;
    loguru::g_preamble_header  = false;
    loguru::g_preamble_date    = true;
    loguru::g_preamble_time    = true;
    loguru::g_preamble_uptime  = false;
    loguru::g_preamble_thread  = false;
    loguru::g_preamble_file    = true;
    loguru::g_preamble_verbose = true;
    loguru::g_preamble_pipe    = true;
    loguru::set_verbosity_to_name_callback(verbosity_name_cai);

    {
        std::lock_guard<std::mutex> lock(state.mutex);
        std::error_code ec;
        fs::create_directories(directory, ec);
        state.path = directory / (state.plugin_name + ".log");
        rotate_files_cai(state.path);
        if (!open_file_cai()) {
            xplane_line_cai(level::error, fmt::format("[{}] cannot open log file {}", __func__, mx::util::to_utf8_cai(state.path)));
            return false;
        }
    }
    loguru::add_callback(k_file_sink_id,   file_sink_cai,   nullptr, loguru::Verbosity_MAX, file_sink_close_cai, file_sink_flush_cai);
    loguru::add_callback(k_xplane_sink_id, xplane_sink_cai, nullptr, loguru::Verbosity_MAX);
    state.active = true;
    return true;
}

// Flushes and closes the log file.
void shutdown_cai()
{
    state_data& state = the_state_cai();
    if (!state.active)
        return;
    loguru::remove_callback(k_xplane_sink_id);
    loguru::remove_callback(k_file_sink_id);     // calls file_sink_close_cai
    state.active = false;
}

// Where mirrored lines go (XPLMDebugString in the plugin). With main_thread_only the calling thread is the
// only one that calls the sink; other threads' lines wait for flush_mirror_cai.
void set_mirror_sink_cai(mirror_sink sink, bool main_thread_only)
{
    g_main_thread = std::this_thread::get_id();
    g_mirror_main_only.store(main_thread_only);
    g_mirror_sink.store(sink);
}

// Writes the lines other threads left for the mirror. Call it on the main thread.
void flush_mirror_cai()
{
    const mirror_sink sink = g_mirror_sink.load();
    if (!sink || std::this_thread::get_id() != g_main_thread)
        return;
    std::vector<std::string> lines;
    std::size_t dropped = 0;
    {
        pending_data& pending = the_pending_cai();
        std::lock_guard<std::mutex> lock(pending.mutex);
        if (pending.lines.empty() && pending.dropped == 0)
            return;
        lines.swap(pending.lines);
        dropped = std::exchange(pending.dropped, 0);
    }
    for (const std::string& line : lines)
        sink(line.c_str());
    if (dropped > 0)
        sink(fmt::format("{}: WARN {} more lines were dropped, see the plugin log\n", the_state_cai().plugin_name, dropped).c_str());
}
// Also writes every message to X-Plane's Log.txt.
void set_mirror_to_xplane_cai(bool enabled) { g_mirror_to_xplane.store(enabled); }

// Only messages of this level and more important go to the mirror.
void set_mirror_level_cai(level lvl) { g_mirror_level.store(static_cast<int>(lvl)); }

// One line straight to the mirror (the plugin log gets it through the normal LOG_ macros).
void mirror_cai(std::string_view line) { xplane_line_cai(level::info, line); }
// Messages above this level are dropped.
void set_level_cai(level lvl) { g_level.store(static_cast<int>(lvl)); }

// The build's level.
level default_level_cai()
{
#ifdef NDEBUG
    return level::info;
#else
    return level::debug;
#endif
}
// True when messages of `level` are written.
bool is_enabled_cai(level lvl) { return static_cast<int>(lvl) <= g_level.load(); }

// --- trace categories ------------------------------------------------------------------
namespace
{
std::atomic<unsigned> g_trace_mask{ k_trace_all };
} // namespace

void     set_trace_categories_cai(unsigned mask) { g_trace_mask.store(mask & k_trace_all); }
unsigned trace_categories_cai() { return g_trace_mask.load(); }

bool trace_on_cai(trace_cat cat)
{
    return g_level.load(std::memory_order_relaxed) >= static_cast<int>(level::trace)
           && (g_trace_mask.load(std::memory_order_relaxed) & static_cast<unsigned>(cat)) != 0;
}

const char* trace_cat_name_cai(trace_cat cat)
{
    switch (cat)
    {
        case trace_cat::objects:       return "3D objects";
        case trace_cat::mission_files: return "Mission files";
        case trace_cat::engine:        return "Flight engine";
        case trace_cat::sound:         return "Sound";
        case trace_cat::map_cues:      return "Map cues";
        case trace_cat::network:       return "Networking";
        case trace_cat::ui:            return "UI and windows";
        case trace_cat::database:      return "Database";
        case trace_cat::weather:       return "Weather";
        case trace_cat::generate:      return "Generate";
    }
    return "?";
}

const char* trace_cat_key_cai(trace_cat cat)
{
    switch (cat)
    {
        case trace_cat::objects:       return "objects";
        case trace_cat::mission_files: return "mission_files";
        case trace_cat::engine:        return "engine";
        case trace_cat::sound:         return "sound";
        case trace_cat::map_cues:      return "map_cues";
        case trace_cat::network:       return "network";
        case trace_cat::ui:            return "ui";
        case trace_cat::database:      return "database";
        case trace_cat::weather:       return "weather";
        case trace_cat::generate:      return "generate";
    }
    return "?";
}

const char* level_key_cai(level lvl)
{
    switch (lvl)
    {
        case level::error:   return "error";
        case level::warning: return "warning";
        case level::info:    return "info";
        case level::debug:   return "debug";
        case level::trace:   return "trace";
    }
    return "info";
}

level level_from_key_cai(const std::string& key)
{
    for (const level l : { level::error, level::warning, level::info, level::debug, level::trace })
        if (key == level_key_cai(l))
            return l;
    return level::info;
}

// The log file in use.
fs::path log_file_path_cai()
{
    state_data& state = the_state_cai();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.path;
}

// Writes an already formatted message (to X-Plane's Log.txt before Init / after Shutdown).
void write_cai(level lvl, const char* file, unsigned line, std::string_view message)
{
    if (!the_state_cai().active) {
        xplane_line_cai(lvl, message);
        return;
    }
    const std::string text(message);
    loguru::log(static_cast<loguru::Verbosity>(lvl), file, line, "%s", text.c_str());
}

} // namespace mx::log
