# -----------------------------------------------------------------------------
#  missionx_v4 - Mission-X v4 X-Plane plugin (Dear ImGui via ImgWindow)
#  Developer: Snagar.Dev
#
#  Layout:
#     CMakeLists.txt
#     cmake/               CMake helper scripts (embed_text.cmake)
#     schema/              mission.schema.json (copied next to the plugin, also built in)
#     examples/            example missions
#     src/plugin/          entry points, menus, flight loop, main-thread job queue
#     src/ui/<screen>/     one folder per screen; src/ui/common/ for shared UI parts
#     src/core/            all logic, no UI and no X-Plane (only core/sim/xplane calls XPLM)
#     tests/               automatic tests (doctest), run with the fake sim
#     tools/test_app/      standalone GUI test program (ImGui + GLFW)
#     libs/xpsdk/          X-Plane SDK 4.x
#     libs/imgui/          Dear ImGui            libs/ImgWindow/  ImgWindow
#     libs/fmt/            {fmt}                 libs/loguru/     loguru
#     libs/json/           nlohmann/json         libs/json-schema-validator/
#     libs/sqlite/         SQLite amalgamation   libs/curl/       static curl (include/, include_win/, libs/x64/<os>/)
#     libs/doctest/        doctest (tests)       libs/glfw/       GLFW (test app)
#     libs/fonts/          IconsFontAwesome5.h + fa-solid-900.inc
#     libs/GL/             glext.h for Windows
#
#  Build (Linux, Windows, macOS - the same commands):
#     cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#     cmake --build build --config Release -j
#  Result: <out>/missionx_v4/<lin_x64|win_x64|mac_x64>/missionx_v4.xpl
#          <out>/missionx_v4/assets/schema/mission.schema.json
#          <out>/missionx_v4/assets/fonts/NotoSans-*.ttf
#          X-Plane loads <folder>/<platform>/<folder>.xpl, so the folder and the .xpl both use the
#          project name. "missionx_v4" keeps Mission-X v3 (folder "missionx") untouched.
#          <out>/tools/missionx_tests, <out>/tools/missionx_test_app
#          <out> = the build folder (Makefiles / Ninja), or build/<config> (Visual Studio / Xcode)
#  Tests:    <out>/tools/missionx_tests      (or: ctest --test-dir build -C Release)
#  Install:  cmake --install build --prefix "<X-Plane>/Resources/plugins"
# -----------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.20)

# macOS: one plugin file for Apple Silicon and Intel Macs.
set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS: architectures in the plugin")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS: oldest supported macOS version")

# Windows: link the C/C++ runtime into the plugin (/MT): no Visual C++ redistributable needed.
# The static curl and zlib in libs/curl are built with /MT (release) and /MTd (debug) too.
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The project name is the plugin id: the folder name AND the .xpl name (X-Plane needs both to match).
project(missionx_v4
    DESCRIPTION "Mission-X v4 - X-Plane plugin"
    LANGUAGES C CXX)

if(WIN32)
    set(MX_PLATFORM_DIR "win_x64")
elseif(APPLE)
    set(MX_PLATFORM_DIR "mac_x64")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(MX_PLATFORM_DIR "lin_x64")
else()
    message(FATAL_ERROR "${PROJECT_NAME} builds on Linux, Windows and macOS only.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --- Where the results go -------------------------------------------------------------
# Single-config generators (Makefiles, Ninja): straight inside the build folder.
# Multi-config (Visual Studio, Xcode): a subfolder per type (build/Debug/...).
get_property(_mx_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_mx_multi_config)
    set(MX_OUT_DIR "${CMAKE_BINARY_DIR}/$<CONFIG>")
else()
    set(MX_OUT_DIR "${CMAKE_BINARY_DIR}")
endif()
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${MX_OUT_DIR}/lib")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)       # everything ends up in a shared object
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

option(MX_BUILD_PLUGIN   "Build the X-Plane plugin (missionx_v4.xpl)"            ON)
option(MX_BUILD_TESTS    "Build the automatic tests (tools/missionx_tests)"    ON)
option(MX_BUILD_TEST_APP "Build the GUI test program (tools/missionx_test_app)" ON)
# build 100: access to the Designer screens (docs/DESIGNER_ACCESS.md).
#   One build for everybody: the Designer screens open with a Designer access code (an e-mail
#   and an MX-... code, or the file designer.key in the plugin folder).
#   MX_INTERNAL=ON: the developer's own build; the Designer is always open and the build says
#   "INTERNAL BUILD" (About, the window title, the log). Never published: OFF by default, and a
#   CI build (GITHUB_ACTIONS / CI set) stops when it is ON.
option(MX_INTERNAL       "Internal build: the Designer screens open without a code (never publish)" OFF)
# The public key that checks Designer access codes (64 hex digits; public: every plugin holds it).
# Make the pair once with: tools/mx_activation --new-keys <seed file>  (keep the seed file private).
set(MX_ACTIVATION_PUBKEY_BUILTIN "")   # paste the public key here once it is made
set(MX_ACTIVATION_PUBKEY "${MX_ACTIVATION_PUBKEY_BUILTIN}" CACHE STRING "Designer access: the public key (64 hex digits)")
if(MX_ACTIVATION_PUBKEY STREQUAL "")
    set(MX_ACTIVATION_PUBKEY "${MX_ACTIVATION_PUBKEY_BUILTIN}")   # an empty -D (a CI variable not set) keeps the built-in one
endif()
if(NOT MX_ACTIVATION_PUBKEY STREQUAL "" AND NOT MX_ACTIVATION_PUBKEY MATCHES "^[0-9a-fA-F]+$")
    message(FATAL_ERROR "MX_ACTIVATION_PUBKEY must be 64 hex digits")
endif()
string(LENGTH "${MX_ACTIVATION_PUBKEY}" _mx_pubkey_length)
if(NOT _mx_pubkey_length EQUAL 0 AND NOT _mx_pubkey_length EQUAL 64)
    message(FATAL_ERROR "MX_ACTIVATION_PUBKEY must be 64 hex digits (it has ${_mx_pubkey_length})")
endif()
if(MX_INTERNAL)
    if(DEFINED ENV{GITHUB_ACTIONS} OR DEFINED ENV{CI})
        message(FATAL_ERROR "MX_INTERNAL=ON in a CI build: internal builds are never built or published by CI")
    endif()
    message(WARNING "Mission-X INTERNAL BUILD: the Designer screens open without a code. Never publish this build.")
elseif(_mx_pubkey_length EQUAL 0)
    message(STATUS "Mission-X: no MX_ACTIVATION_PUBKEY - Designer access codes cannot be checked in this build")
endif()

if(MSVC)
    add_compile_options(/utf-8 /MP)
    # Windows macros: keep min/max and other short names usable (CODING_STANDARD 5).
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()
if(APPLE)
    add_compile_definitions(GL_SILENCE_DEPRECATION)
endif()

# Warnings for our own code only. Libraries are SYSTEM includes and build with warnings off.
set(MX_WARNINGS_MSVC /W4 /permissive- /Zc:__cplusplus /Zc:preprocessor /external:W0)
set(MX_WARNINGS_GCC  -Wall -Wextra -Wpedantic -Wshadow)
function(mx_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE ${MX_WARNINGS_MSVC})
    else()
        target_compile_options(${target} PRIVATE ${MX_WARNINGS_GCC})
    endif()
endfunction()

# --- Paths ------------------------------------------------------------------------
set(MX_LIBS_DIR    "${CMAKE_CURRENT_SOURCE_DIR}/libs"     CACHE PATH "Third-party libraries root")
set(IMGUI_DIR      "${MX_LIBS_DIR}/imgui"                 CACHE PATH "Dear ImGui root")
set(IMGWINDOW_DIR  "${MX_LIBS_DIR}/ImgWindow"             CACHE PATH "ImgWindow root")
set(LOGURU_DIR     "${MX_LIBS_DIR}/loguru"                CACHE PATH "loguru root")
set(FMT_DIR        "${MX_LIBS_DIR}/fmt"                   CACHE PATH "{fmt} root (include/ and src/)")
set(JSON_DIR       "${MX_LIBS_DIR}/json"                  CACHE PATH "nlohmann/json root (include/)")
set(JSV_DIR        "${MX_LIBS_DIR}/json-schema-validator" CACHE PATH "json-schema-validator root (src/)")
set(SQLITE_DIR     "${MX_LIBS_DIR}/sqlite"                CACHE PATH "SQLite amalgamation (sqlite3.c)")
set(CURL_DIR       "${MX_LIBS_DIR}/curl"                  CACHE PATH "Static curl (include/, include_win/, libs/x64/<os>/)")
set(FONTS_DIR      "${MX_LIBS_DIR}/fonts"                 CACHE PATH "Embedded fonts")
set(DOCTEST_DIR    "${MX_LIBS_DIR}/doctest"               CACHE PATH "doctest root")
set(GLFW_DIR       "${MX_LIBS_DIR}/glfw"                  CACHE PATH "GLFW source root")

foreach(_check
        "${FMT_DIR}/include/fmt/format.h"
        "${FMT_DIR}/src/format.cc"
        "${JSON_DIR}/include/nlohmann/json.hpp"
        "${JSV_DIR}/src/json-validator.cpp"
        "${SQLITE_DIR}/sqlite3.c"
        "${LOGURU_DIR}/loguru.cpp")
    if(NOT EXISTS "${_check}")
        message(FATAL_ERROR "Missing dependency: ${_check}")
    endif()
endforeach()

# --- {fmt} (static) -----------------------------------------------------------------
add_library(mx_fmt STATIC "${FMT_DIR}/src/format.cc" "${FMT_DIR}/src/os.cc")
target_include_directories(mx_fmt SYSTEM PUBLIC "${FMT_DIR}/include")
target_compile_options(mx_fmt PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)

# --- nlohmann/json (header only) ---------------------------------------------------
add_library(mx_json INTERFACE)
target_include_directories(mx_json SYSTEM INTERFACE "${JSON_DIR}/include")

# --- json-schema-validator (static) -------------------------------------------------
add_library(mx_json_schema STATIC
    "${JSV_DIR}/src/json-validator.cpp"
    "${JSV_DIR}/src/json-patch.cpp"
    "${JSV_DIR}/src/json-uri.cpp"
    "${JSV_DIR}/src/json-schema-draft7.json.cpp"
    "${JSV_DIR}/src/string-format-check.cpp"
    "${JSV_DIR}/src/smtp-address-validator.cpp")
target_include_directories(mx_json_schema SYSTEM PUBLIC "${JSV_DIR}/src")
target_link_libraries(mx_json_schema PUBLIC mx_json)
target_compile_options(mx_json_schema PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)

# --- SQLite (static, with R*Tree) ---------------------------------------------------
add_library(mx_sqlite STATIC "${SQLITE_DIR}/sqlite3.c")
target_include_directories(mx_sqlite SYSTEM PUBLIC "${SQLITE_DIR}")
target_compile_definitions(mx_sqlite PRIVATE SQLITE_ENABLE_RTREE=1 SQLITE_ENABLE_MATH_FUNCTIONS=1 SQLITE_THREADSAFE=1)   # math: radians(), acos() ... as in v3
target_compile_options(mx_sqlite PRIVATE $<IF:$<C_COMPILER_ID:MSVC>,/w,-w>)

# --- loguru (static) ----------------------------------------------------------------
add_library(mx_loguru STATIC "${LOGURU_DIR}/loguru.cpp")
target_include_directories(mx_loguru SYSTEM PUBLIC "${LOGURU_DIR}")
target_compile_definitions(mx_loguru PUBLIC LOGURU_WITH_STREAMS=0 LOGURU_USE_FMTLIB=0)
target_compile_options(mx_loguru PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
find_package(Threads REQUIRED)
target_link_libraries(mx_loguru PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# --- curl (pre-built static, with zlib; Linux: OpenSSL; Windows: Schannel; macOS: system TLS) ----
# Windows uses include_win/, the others include/.
add_library(mx_curl INTERFACE)
if(WIN32)
    set(_mx_curl_lib "${CURL_DIR}/libs/x64/win")
    target_include_directories(mx_curl SYSTEM INTERFACE "${CURL_DIR}/include_win")
    target_compile_definitions(mx_curl INTERFACE CURL_STATICLIB)
    target_link_libraries(mx_curl INTERFACE
        "$<IF:$<CONFIG:Debug>,${_mx_curl_lib}/debug/libcurl-d.lib,${_mx_curl_lib}/libcurl.lib>"
        "$<IF:$<CONFIG:Debug>,${_mx_curl_lib}/debug/zsd.lib,${_mx_curl_lib}/zs.lib>"
        ws2_32 crypt32 wldap32 normaliz secur32 bcrypt iphlpapi)
elseif(APPLE)
    # 102 fix23: the system's curl (/usr/lib/libcurl.4.dylib, on every Mac), as Mission-X v3 does:
    # it brings its own dependencies (LDAP, TLS). The static libs/curl/libs/x64/mac is not used.
    find_package(CURL REQUIRED)
    find_package(ZLIB REQUIRED)
    target_link_libraries(mx_curl INTERFACE CURL::libcurl ZLIB::ZLIB
        "-framework CoreFoundation" "-framework SystemConfiguration" "-framework Security")
else()
    set(_mx_curl_lib "${CURL_DIR}/libs/x64/lin")
    target_include_directories(mx_curl SYSTEM INTERFACE "${CURL_DIR}/include")
    target_link_libraries(mx_curl INTERFACE
        "${_mx_curl_lib}/libcurl.a" "${_mx_curl_lib}/libnghttp2.a"
        "${_mx_curl_lib}/libssl.a" "${_mx_curl_lib}/libcrypto.a" "${_mx_curl_lib}/libz.a"
        Threads::Threads ${CMAKE_DL_LIBS})
endif()

# --- Generated files (build folder, never in src/) ------------------------------------
set(MX_GEN_DIR "${CMAKE_BINARY_DIR}/generated")

# Git SHA: core/sha.hpp in the build folder (updated when CMake runs).
find_package(Git QUIET)
set(MX_GIT_SHA "UNKNOWN")
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE _mx_sha OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(_mx_sha)
        set(MX_GIT_SHA "${_mx_sha}")
    endif()
endif()
file(CONFIGURE OUTPUT "${MX_GEN_DIR}/core/sha.hpp"
    CONTENT "#pragma once\n// Generated by CMake. Do not edit.\n#define MX_GIT_SHA \"@MX_GIT_SHA@\"\n" @ONLY)

# Build time: core/build_time.hpp in the build folder, written on every build (the UI and
# the log show it, so the running build is always known).
set(MX_BUILD_TIME_HPP "${MX_GEN_DIR}/core/build_time.hpp")
add_custom_target(mx_build_time ALL
    COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${MX_BUILD_TIME_HPP}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_time.cmake"
    BYPRODUCTS "${MX_BUILD_TIME_HPP}"
    COMMENT "Writing the build time"
    VERBATIM)

# The built-in copy of the mission schema (regenerated when the schema changes).
set(MX_SCHEMA_FILE "${CMAKE_CURRENT_SOURCE_DIR}/schema/mission.schema.json")
set(MX_SCHEMA_CPP  "${MX_GEN_DIR}/schema_builtin.cpp")
add_custom_command(OUTPUT "${MX_SCHEMA_CPP}"
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=${MX_SCHEMA_FILE}" "-DOUTPUT=${MX_SCHEMA_CPP}"
            "-DNAMESPACE=mx::mission::io" "-DSYMBOL=k_builtin_mission_schema"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_text.cmake"
    DEPENDS "${MX_SCHEMA_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_text.cmake"
    COMMENT "Embedding mission.schema.json"
    VERBATIM)

# --- The core: no UI and no X-Plane; shared by the plugin and the test programs --------
# core/sim/xplane/ calls XPLM, so it is built into the plugin target, not into mx_core.
# build 100: Ed25519 signatures (Snagar.Dev's, public domain, after TweetNaCl): Designer access codes
add_library(mx_ed25519 STATIC "${MX_LIBS_DIR}/ed25519/Ed25519.cpp" "${MX_LIBS_DIR}/ed25519/Ed25519.h")
target_include_directories(mx_ed25519 SYSTEM PUBLIC "${MX_LIBS_DIR}/ed25519")
set_target_properties(mx_ed25519 PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(mx_ed25519 PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)

add_library(mx_core STATIC
    src/core/mission/types.hpp
    src/core/mission/defaults.hpp
    src/core/mission/io/report.hpp
    src/core/mission/io/json_read.cpp
    src/core/mission/io/json_read.hpp
    src/core/mission/io/json_write.cpp
    src/core/mission/io/json_write.hpp
    src/core/mission/io/schema_check.cpp
    src/core/mission/io/schema_check.hpp
    src/core/mission/io/mission_io.cpp
    src/core/mission/io/mission_io.hpp
    src/core/mission/io/paths.cpp
    src/core/mission/io/random_pack.cpp
    src/core/mission/io/random_pack.hpp
    src/core/mission/io/paths.hpp
    src/core/mission/io/checks.cpp
    src/core/mission/io/checks.hpp
    src/core/util/utf8_path.hpp
    src/core/util/number_parse.cpp
    src/core/util/position_text.cpp
    src/core/util/status_board.cpp
    src/core/about.cpp
    src/core/activation/activation.cpp
    src/core/activation/activation.hpp
    src/core/activation/features.hpp
    src/core/about.hpp
    src/core/util/assets.cpp
    src/core/util/assets.hpp
    src/core/util/zip_reader.cpp
    src/core/util/http.cpp
    src/core/util/http.hpp
    src/core/weather/metar_area.cpp
    src/core/weather/metar_area.hpp
    src/core/weather/metar_service.cpp
    src/core/weather/metar_service.hpp
    src/core/weather/weather_sets.cpp
    src/core/weather/weather_sets.hpp
    src/core/util/zip_reader.hpp
    src/core/util/number_parse.hpp
    src/core/util/position_text.hpp
    src/core/util/status_board.hpp
    src/core/db/sqlite_db.cpp
    src/core/db/sqlite_db.hpp
    src/core/db/sql_functions.cpp
    src/core/db/sql_functions.hpp
    src/core/db/text_lines.cpp
    src/core/db/text_lines.hpp
    src/core/db/apt_dat_reader.cpp
    src/core/db/apt_dat_reader.hpp
    src/core/db/nav_dat_reader.cpp
    src/core/db/nav_dat_reader.hpp
    src/core/db/xp_schema.cpp
    src/core/db/xp_schema.hpp
    src/core/db/xp_data_writer.cpp
    src/core/db/xp_data_writer.hpp
    src/core/db/xp_sources.cpp
    src/core/db/xp_sources.hpp
    src/core/db/xp_db_service.cpp
    src/core/db/xp_db_service.hpp
    src/core/db/xp_queries.cpp
    src/core/db/xp_queries.hpp
    src/core/generate/place.cpp
    src/core/generate/place.hpp
    src/core/generate/place_source.cpp
    src/core/generate/place_source.hpp
    src/core/generate/place_pick.cpp
    src/core/generate/place_pick.hpp
    src/core/generate/recipe.cpp
    src/core/generate/recipe.hpp
    src/core/generate/leg_target.cpp
    src/core/generate/leg_target.hpp
    src/core/generate/next_leg_service.cpp
    src/core/generate/next_leg_service.hpp
    src/core/generate/query_texts.cpp
    src/core/generate/query_texts.hpp
    src/core/generate/osm_db_source.cpp
    src/core/generate/osm_db_source.hpp
    src/core/generate/overpass_source.cpp
    src/core/generate/overpass_servers.cpp
    src/core/generate/safe_spot.cpp
    src/core/generate/safe_spot.hpp
    src/core/generate/overpass_servers.hpp
    src/core/generate/overpass_source.hpp
    src/core/generate/point_checks.cpp
    src/core/generate/point_checks.hpp
    src/core/generate/scenario_data.cpp
    src/core/generate/scenario_data.hpp
    src/core/generate/leg_builder.cpp
    src/core/generate/leg_builder.hpp
    src/core/generate/generated_session.cpp
    src/core/generate/generated_session.hpp
    src/core/generate/start_finder.cpp
    src/core/generate/start_finder.hpp
    src/core/generate/template_check.cpp
    src/core/generate/template_check.hpp
    src/core/flightplan/flight_plan.cpp
    src/core/flightplan/flight_plan.hpp
    src/core/flightplan/route_parser.cpp
    src/core/flightplan/route_parser.hpp
    src/core/flightplan/fms_export.cpp
    src/core/flightplan/fms_export.hpp
    src/core/flightplan/plan_advanced.cpp
    src/core/flightplan/plan_advanced.hpp
    src/core/flightplan/plan_mission.cpp
    src/core/flightplan/plan_mission.hpp
    src/core/flightplan/simbrief.cpp
    src/core/flightplan/simbrief.hpp
    src/core/flightplan/vfr_data.cpp
    src/core/flightplan/vfr_data.hpp
    src/core/flightplan/vfr_route.cpp
    src/core/flightplan/ifr_route.cpp
    src/core/flightplan/ifr_route.hpp
    src/core/flightplan/vfr_route.hpp
    src/core/flightplan/runway_wind.cpp
    src/core/flightplan/runway_wind.hpp
    src/core/nav/cifp_reader.cpp
    src/core/nav/cifp_reader.hpp
    src/core/nav/nav_index.cpp
    src/core/nav/airways.cpp
    src/core/nav/airways.hpp
    src/core/nav/nav_index.hpp
    src/core/nav/nav_source.cpp
    src/core/nav/nav_source.hpp
    src/core/nav/proc_path.cpp
    src/core/nav/proc_profile.cpp
    src/core/nav/proc_profile.hpp
    src/core/nav/proc_path.hpp
    src/core/nav/procedures.cpp
    src/core/nav/procedures.hpp
    src/core/sim/sim_interface.hpp
    src/core/sim/fake/fake_sim.hpp
    src/core/sim/fake/fake_datarefs.hpp
    src/core/sim/dataref.cpp
    src/core/sim/dataref.hpp
    src/core/util/main_queue.hpp
    src/core/engine/geo.cpp
    src/core/engine/plane_move.cpp
    src/core/engine/plane_move.hpp
    src/core/engine/geo.hpp
    src/core/engine/runner.cpp
    src/core/engine/runner.hpp
    src/core/engine/flight_session.hpp
    src/core/engine/scene.cpp
    src/core/engine/checkpoint.cpp
    src/core/engine/checkpoint.hpp
    src/core/engine/scene.hpp
    src/core/sim/object_backend.hpp
    src/core/sim/fake/fake_objects.hpp
    src/core/sound/wav.cpp
    src/core/sound/wav.hpp
    src/core/sound/sound_backend.hpp
    src/core/sound/sound_player.cpp
    src/core/sound/sound_player.hpp
    src/core/map/map_cues.cpp
    src/core/map/map_cues.hpp
    src/core/map/world_data.cpp
    src/core/map/world_data.hpp
    src/core/map/airport_start.cpp
    src/core/map/search_sketch.cpp
    src/core/map/airport_start.hpp
    src/core/map/world_convert.cpp
    src/core/map/world_convert.hpp
    src/core/map/map_cue_source.hpp
    src/core/objects/obj8_reader.cpp
    src/core/objects/obj8_reader.hpp
    src/core/objects/soft_render.cpp
    src/core/objects/soft_render.hpp
    src/core/objects/preview_service.cpp
    src/core/objects/preview_service.hpp
    src/core/objects/object_library.cpp
    src/core/objects/object_library.hpp
    src/core/objects/object_browser.cpp
    src/core/objects/object_browser.hpp
    src/core/designer/item_ref.cpp
    src/core/designer/item_ref.hpp
    src/core/designer/document.cpp
    src/core/designer/document.hpp
    src/core/designer/edit_ops.cpp
    src/core/designer/edit_ops.hpp
    src/core/designer/mission_list.cpp
    src/core/designer/mission_list.hpp
    src/core/designer/rename_ops.cpp
    src/core/designer/rename_ops.hpp
    src/core/activation/features.hpp
    src/core/log/log.cpp
    src/core/log/log.hpp
    src/core/settings/settings.cpp
    src/core/settings/settings.hpp
    src/core/info.cpp
    src/core/info.hpp
    "${MX_SCHEMA_CPP}")
add_dependencies(mx_core mx_build_time)
# build 100: the internal build and the access codes' public key
target_compile_definitions(mx_core PUBLIC MX_INTERNAL=$<IF:$<BOOL:${MX_INTERNAL}>,1,0>
                                      PRIVATE MX_ACTIVATION_PUBKEY="${MX_ACTIVATION_PUBKEY}")
target_link_libraries(mx_core PRIVATE mx_ed25519)
target_include_directories(mx_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src" "${MX_GEN_DIR}")
target_link_libraries(mx_core PUBLIC mx_json mx_fmt mx_loguru PRIVATE mx_json_schema mx_sqlite mx_curl)
mx_set_warnings(mx_core)
if(MSVC)
    # The LOG_* macros use __VA_OPT__: every target that logs needs the standard preprocessor.
    target_compile_options(mx_core PUBLIC /Zc:preprocessor)
endif()

# --- Automatic tests (doctest) -----------------------------------------------------------
if(MX_BUILD_TESTS)
    # Accepts libs/doctest/doctest/doctest.h (the repository) or libs/doctest/doctest.h.
    if(EXISTS "${DOCTEST_DIR}/doctest/doctest.h")
        set(_mx_doctest_inc "${DOCTEST_DIR}")
    elseif(EXISTS "${DOCTEST_DIR}/doctest.h")
        set(_mx_doctest_inc "${MX_GEN_DIR}/doctest_inc")
        file(MAKE_DIRECTORY "${_mx_doctest_inc}/doctest")
        configure_file("${DOCTEST_DIR}/doctest.h" "${_mx_doctest_inc}/doctest/doctest.h" COPYONLY)
    else()
        message(FATAL_ERROR "Missing dependency: doctest.h in ${DOCTEST_DIR} (or turn off MX_BUILD_TESTS)")
    endif()

    add_executable(missionx_tests tests/test_main.cpp tests/test_mission_io.cpp tests/test_designer.cpp tests/test_edit_ops.cpp tests/test_dataref.cpp tests/test_engine.cpp tests/test_sound.cpp tests/test_objects.cpp tests/test_map_cues.cpp tests/test_preview.cpp tests/test_db.cpp tests/test_world.cpp tests/test_pack_layout.cpp tests/test_nav.cpp tests/test_weather.cpp tests/test_position_text.cpp tests/test_status_board.cpp tests/test_generate.cpp tests/test_plane_move.cpp tests/test_safe_spot.cpp tests/test_activation.cpp tests/test_template_check.cpp tests/test_flight_plan.cpp tests/test_vfr_route.cpp tests/test_simbrief.cpp tests/test_plan_advanced.cpp tests/test_loop.cpp tests/test_weather_sets.cpp tests/test_ifr_route.cpp)
    target_include_directories(missionx_tests SYSTEM PRIVATE "${_mx_doctest_inc}")
    target_compile_definitions(missionx_tests PRIVATE MX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(missionx_tests PRIVATE mx_core)
    mx_set_warnings(missionx_tests)
    set_target_properties(missionx_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")

    enable_testing()
    add_test(NAME missionx_tests COMMAND missionx_tests)

    # 102 fix20: without the test app (no GLFW, as on the CI): the template check tool's command line
    if(NOT MX_BUILD_TEST_APP)
        add_executable(missionx_template_check tools/template_check/main.cpp)
        target_link_libraries(missionx_template_check PRIVATE mx_core)
        mx_set_warnings(missionx_template_check)
        set_target_properties(missionx_template_check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")
        add_test(NAME missionx_template_check COMMAND missionx_template_check --validate "${CMAKE_CURRENT_SOURCE_DIR}/assets/templates/medevac.json")
    endif()
endif()

# --- world map converter (step M1a-1): Natural Earth GeoPackage -> assets/world/world.bin
# build 100: tools/mx_activation: makes the key pair (once) and Designer access codes (the developer)
option(MX_BUILD_ACTIVATION_TOOL "Build tools/mx_activation (makes Designer access codes)" ON)
if(MX_BUILD_ACTIVATION_TOOL)
    add_executable(mx_activation tools/mx_activation/main.cpp)
    target_link_libraries(mx_activation PRIVATE mx_core mx_ed25519)
    mx_set_warnings(mx_activation)
    set_target_properties(mx_activation PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")
endif()

option(MX_BUILD_WORLD_CONVERT "Build tools/missionx_world_convert" ON)
if(MX_BUILD_WORLD_CONVERT)
    add_executable(missionx_world_convert tools/world_convert/main.cpp)
    target_link_libraries(missionx_world_convert PRIVATE mx_core)
    mx_set_warnings(missionx_world_convert)
    set_target_properties(missionx_world_convert PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")
endif()

# --- Dear ImGui (plugin, test app, UI tests) ------------------------------------------
# build 63 fix3: the UI tests (tools/missionx_ui_tests) run ImGui without a window or OpenGL
if(MX_BUILD_PLUGIN OR MX_BUILD_TEST_APP OR MX_BUILD_TESTS)
    foreach(_check "${IMGUI_DIR}/imgui.h" "${FONTS_DIR}/IconsFontAwesome5.h" "${FONTS_DIR}/fa-solid-900.inc")
        if(NOT EXISTS "${_check}")
            message(FATAL_ERROR "Missing dependency: ${_check}")
        endif()
    endforeach()

    add_library(mx_imgui STATIC
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
        "${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp")
    target_include_directories(mx_imgui SYSTEM PUBLIC "${IMGUI_DIR}" "${IMGUI_DIR}/misc/cpp")
    target_compile_options(mx_imgui PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
    if(APPLE)
        target_compile_definitions(mx_imgui PUBLIC IMGUI_ENABLE_OSX_DEFAULT_CLIPBOARD_FUNCTIONS)
        target_link_libraries(mx_imgui PUBLIC "-framework ApplicationServices")
    endif()

    add_library(mx_fonts INTERFACE)
    target_include_directories(mx_fonts SYSTEM INTERFACE "${FONTS_DIR}")

    # build 63 fix3: the map and its procedure layer, plain ImGui without OpenGL (so the UI
    # tests can link them). Part of mx_ui.
    add_library(mx_ui_map STATIC
        src/ui/common/theme.hpp
        src/ui/common/widgets.cpp
        src/ui/common/widgets.hpp
        src/ui/common/clipboard.cpp
        src/ui/common/clipboard.hpp
        src/ui/common/links.cpp
        src/ui/common/links.hpp
        src/ui/common/designer_access.cpp
        src/ui/common/designer_access.hpp
        src/ui/common/world_map_view.cpp
        src/ui/common/tool_row.cpp
        src/ui/common/tool_row.hpp
        src/ui/common/world_map_view.hpp
        src/ui/common/map_layer.cpp
        src/ui/common/map_layer.hpp
        src/ui/common/airway_layer.cpp
        src/ui/common/airway_layer.hpp
        src/ui/common/navaid_layer.cpp
        src/ui/common/navaid_layer.hpp
        src/ui/common/procedure_layer.cpp
        src/ui/common/procedure_layer.hpp
        src/ui/common/weather_layer.cpp
        src/ui/common/weather_layer.hpp
        src/ui/common/notes_panel.cpp
        src/ui/common/status_bar.cpp
        src/ui/common/status_bar.hpp
        src/ui/common/notes_panel.hpp)
    target_link_libraries(mx_ui_map PUBLIC mx_core mx_imgui mx_fonts)
    # build 54: ImGee TimedTooltip (header only, BSD 3-Clause), part of ImgWindow's contrib
    target_include_directories(mx_ui_map SYSTEM PRIVATE "${IMGWINDOW_DIR}/contrib/ImGee/extensions/TimedTooltip")
    # build 79: ImGee Markdown (header only, BSD 3-Clause): the Notes card's preview
    target_include_directories(mx_ui_map SYSTEM PRIVATE "${IMGWINDOW_DIR}/contrib/ImGee/extensions/Markdown")
    mx_set_warnings(mx_ui_map)
    if(WIN32)
        target_link_libraries(mx_ui_map PRIVATE shell32)   # links.cpp: ShellExecute (Donate opens the browser)
    endif()

    # 102 fix20: the template check tool's window (plain ImGui: the UI tests run it too)
    add_library(mx_ui_tools STATIC
        src/ui/tools/template_check_panel.cpp
        src/ui/tools/template_check_panel.hpp)
    target_link_libraries(mx_ui_tools PUBLIC mx_core mx_imgui)
    mx_set_warnings(mx_ui_tools)
endif()

# --- OpenGL and the UI (plugin and test app) ------------------------------------------
if(MX_BUILD_PLUGIN OR MX_BUILD_TEST_APP)
    if(MX_PLATFORM_DIR STREQUAL "lin_x64")
        set(OpenGL_GL_PREFERENCE GLVND)
    endif()
    find_package(OpenGL REQUIRED)              # Ubuntu/Debian: apt install libgl-dev

    # --- Shared UI parts (ui/common) and developer screens: plain ImGui, no X-Plane -----
    # Used by the plugin and the test app. ui/common/xp_window.cpp (ImgWindow) is plugin only.
    add_library(mx_ui STATIC
        src/ui/common/panel.hpp
        src/ui/common/test_host.hpp
        src/ui/common/fields.cpp
        src/ui/common/fields.hpp
        src/ui/common/fonts.cpp
        src/ui/common/fonts.hpp
        src/ui/ui_check/ui_check_panel.cpp
        src/ui/ui_check/ui_check_panel.hpp
        src/ui/common/window_list.hpp
        src/ui/designer/designer_session.cpp
        src/ui/designer/designer_session.hpp
        src/ui/designer/outline_panel.cpp
        src/ui/designer/outline_panel.hpp
        src/ui/designer/inspector_parts.cpp
        src/ui/designer/inspector_parts.hpp
        src/ui/designer/inspector_panel.cpp
        src/ui/designer/inspector_panel.hpp
        src/ui/common/gl_texture.cpp
        src/ui/common/gl_texture.hpp
        src/ui/common/object_preview.cpp
        src/ui/common/airport_layer.cpp
        src/ui/common/airport_layer.hpp
        src/ui/designer/map_panel.cpp
        src/ui/designer/map_panel.hpp
        src/ui/common/object_preview.hpp
        src/ui/common/settings_panel.cpp
        src/ui/common/settings_panel.hpp
        src/ui/designer/start_page.cpp
        src/ui/designer/start_page.hpp
        src/ui/designer/object_browser_panel.cpp
        src/ui/designer/map_cues_panel.cpp
        src/ui/designer/map_cues_panel.hpp
        src/ui/designer/object_browser_panel.hpp
        src/ui/flight/flight_panel.cpp
        src/ui/flight/flight_panel.hpp
        src/ui/user/mission_cards.cpp
        src/ui/user/mission_cards.hpp
        src/ui/user/user_panel.cpp
        src/ui/user/flight_plan_page.cpp
        src/ui/user/flight_plan_page.hpp
        src/ui/common/advanced_panel.cpp
        src/ui/common/advanced_panel.hpp
        src/ui/user/flight_plan_wiring.cpp
        src/ui/user/flight_plan_wiring.hpp
        src/ui/user/user_panel.hpp)
    # build 90: the mission pictures (stb_image, public domain; CODING_STANDARD's library list)
    add_library(mx_stb STATIC "${MX_LIBS_DIR}/stb/stb_image.cpp")
    target_include_directories(mx_stb SYSTEM PUBLIC "${MX_LIBS_DIR}/stb")
    set_target_properties(mx_stb PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(MSVC)
        target_compile_definitions(mx_stb PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    target_link_libraries(mx_ui PUBLIC mx_ui_map mx_core mx_imgui mx_fonts mx_stb OpenGL::GL)   # gl_texture: OpenGL 1.1 calls
    mx_set_warnings(mx_ui)

    # The fonts shipped next to the plugin (Noto Sans; Font Awesome is built in).
    set(MX_FONT_FILES
        "${FONTS_DIR}/NotoSans-Regular.ttf"
        "${FONTS_DIR}/NotoSans-Bold.ttf"
        "${FONTS_DIR}/NotoSans-BoldItalic.ttf")
    foreach(_font IN LISTS MX_FONT_FILES)
        if(NOT EXISTS "${_font}")
            message(WARNING "Font not found: ${_font} (the plugin falls back to X-Plane's DejaVu Sans)")
            list(REMOVE_ITEM MX_FONT_FILES "${_font}")
        endif()
    endforeach()
endif()

# --- build 63 fix3: UI tests (doctest): ImGui without a window, mouse input frame by frame
if(MX_BUILD_TESTS)
    add_executable(missionx_ui_tests tests/test_ui_main.cpp tests/ui_harness.cpp tests/test_ui_plate.cpp tests/test_ui_notes.cpp tests/test_ui_shell.cpp
                   tests/test_ui_template_check.cpp tests/ui_snapshot.cpp
                   tests/test_ui_flight_plan.cpp src/ui/user/flight_plan_page.cpp src/ui/common/advanced_panel.cpp)
    target_include_directories(missionx_ui_tests SYSTEM PRIVATE "${_mx_doctest_inc}")
    target_include_directories(missionx_ui_tests PRIVATE tests)
    target_link_libraries(missionx_ui_tests PRIVATE mx_ui_map mx_ui_tools)
    target_compile_definitions(missionx_ui_tests PRIVATE MX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    mx_set_warnings(missionx_ui_tests)
    set_target_properties(missionx_ui_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")
    add_test(NAME missionx_ui_tests COMMAND missionx_ui_tests)
endif()

# --- X-Plane SDK, ImgWindow and the plugin --------------------------------------------
if(MX_BUILD_PLUGIN)
    set(XPSDK_DIR "${MX_LIBS_DIR}/xpsdk" CACHE PATH "X-Plane SDK folder (holds CHeaders/ and Libraries/)")
    message(STATUS "${PROJECT_NAME}: X-Plane SDK ${XPSDK_DIR}")
    if(NOT EXISTS "${XPSDK_DIR}/CHeaders/XPLM/XPLMDefs.h")
        message(FATAL_ERROR "No X-Plane SDK in ${XPSDK_DIR} (CHeaders/XPLM/XPLMDefs.h is missing), or pass -DXPSDK_DIR=<folder>.")
    endif()
    if(NOT EXISTS "${IMGWINDOW_DIR}/ImgWindow.h")
        message(FATAL_ERROR "Missing dependency: ${IMGWINDOW_DIR}/ImgWindow.h")
    endif()

    add_library(mx_xpsdk INTERFACE)
    target_include_directories(mx_xpsdk SYSTEM INTERFACE
        "${XPSDK_DIR}/CHeaders/XPLM"
        "${XPSDK_DIR}/CHeaders/Widgets")
    # API levels up to 4.3 (XPLMSound etc.). Do NOT add XPLM440: ImgWindow's Panel Graphics
    # bridge relies on it being undefined (it finds X-Plane 12.4's functions at run time).
    target_compile_definitions(mx_xpsdk INTERFACE
        XPLM200=1 XPLM210=1 XPLM300=1 XPLM301=1 XPLM303=1 XPLM400=1 XPLM410=1 XPLM420=1 XPLM430=1
        APL=$<BOOL:${APPLE}> IBM=$<BOOL:${WIN32}> LIN=$<STREQUAL:${MX_PLATFORM_DIR},lin_x64>)
    if(WIN32)
        set(_mx_xplm_lib "${XPSDK_DIR}/Libraries/Win/XPLM_64.lib")
        if(NOT EXISTS "${_mx_xplm_lib}")
            message(FATAL_ERROR "Missing ${_mx_xplm_lib} (is it in the SDK zip?)")
        endif()
        target_link_libraries(mx_xpsdk INTERFACE "${_mx_xplm_lib}")
    elseif(APPLE)
        # Linked by its binary, so a zip that stored the framework's symlinks as files still works.
        file(GLOB _mx_xplm_bins "${XPSDK_DIR}/Libraries/Mac/XPLM.framework/Versions/*/XPLM")
        set(_mx_xplm_lib "")
        foreach(_bin IN LISTS _mx_xplm_bins)
            if(NOT IS_SYMLINK "${_bin}" AND NOT IS_DIRECTORY "${_bin}")
                file(SIZE "${_bin}" _size)
                if(_size GREATER 1000)
                    set(_mx_xplm_lib "${_bin}")
                endif()
            endif()
        endforeach()
        if(NOT _mx_xplm_lib)
            message(FATAL_ERROR "No XPLM framework binary under ${XPSDK_DIR}/Libraries/Mac")
        endif()
        target_link_libraries(mx_xpsdk INTERFACE "${_mx_xplm_lib}")
    endif()
    # Linux: XPLM symbols stay undefined; X-Plane resolves them when it loads the plugin.

    add_library(mx_imgwindow STATIC "${IMGWINDOW_DIR}/ImgWindow.cpp" "${IMGWINDOW_DIR}/ImgFontAtlas.cpp")
    target_include_directories(mx_imgwindow SYSTEM PUBLIC "${IMGWINDOW_DIR}")
    target_compile_definitions(mx_imgwindow PUBLIC IMGWINDOW_USE_PANEL_GRAPHICS)
    target_compile_options(mx_imgwindow PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
    target_link_libraries(mx_imgwindow PUBLIC mx_imgui mx_xpsdk OpenGL::GL)
    if(APPLE)
        target_link_libraries(mx_imgwindow PUBLIC "-framework CoreGraphics")
    endif()
    if(WIN32)
        # The SDK has GL/gl.h but no GL/glext.h, which ImgWindow includes: libs/GL supplies it.
        set(MX_GLEXT_DIR "${MX_LIBS_DIR}" CACHE PATH "Windows: folder that holds GL/glext.h")
        target_include_directories(mx_imgwindow SYSTEM PUBLIC "${MX_GLEXT_DIR}" "${MX_GLEXT_DIR}/GL")
    endif()

    add_library(${PROJECT_NAME} MODULE
        src/plugin/plugin.cpp
        src/plugin/xp_map_layer.cpp
        src/plugin/xp_map_layer.hpp
        src/core/sim/xplane/xplane_sim.cpp
        src/core/sim/xplane/xplane_datarefs.cpp
        src/core/sim/xplane/xplane_datarefs.hpp
        src/core/sim/xplane/xplane_objects.cpp
        src/core/sim/xplane/xplane_objects.hpp
        src/core/sound/xplane_sound.cpp
        src/core/sound/xplane_sound.hpp
        src/core/sim/xplane/xplane_sim.hpp
        src/ui/common/xp_window.cpp
        src/ui/common/xp_window.hpp)
    target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(${PROJECT_NAME} PRIVATE mx_core mx_ui mx_imgwindow mx_fonts)
    mx_set_warnings(${PROJECT_NAME})

    if(MX_PLATFORM_DIR STREQUAL "lin_x64")
        # Static C++ runtime; export only the five X-Plane entry points.
        set(MX_EXPORTS "${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/missionx.sym")
        set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${MX_EXPORTS}")
        target_link_options(${PROJECT_NAME} PRIVATE
            -static-libgcc -static-libstdc++ -Wl,--exclude-libs,ALL "-Wl,--version-script=${MX_EXPORTS}"
            -Wl,-Bsymbolic -Wl,-O1 -Wl,--as-needed)
    elseif(APPLE)
        target_link_options(${PROJECT_NAME} PRIVATE -Wl,-dead_strip)
    endif()

    set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        SUFFIX ".xpl"
        OUTPUT_NAME "${PROJECT_NAME}"
        LIBRARY_OUTPUT_DIRECTORY "${MX_OUT_DIR}/${PROJECT_NAME}/${MX_PLATFORM_DIR}")
    install(TARGETS ${PROJECT_NAME} LIBRARY DESTINATION "${PROJECT_NAME}/${MX_PLATFORM_DIR}")

    # --- schema/ next to the plugin (the external schema, read first) ----------------
    set(_mx_schema_out "${MX_OUT_DIR}/${PROJECT_NAME}/assets/schema/mission.schema.json")
    add_custom_command(OUTPUT "${_mx_schema_out}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MX_SCHEMA_FILE}" "${_mx_schema_out}"
        DEPENDS "${MX_SCHEMA_FILE}"
        COMMENT "Copying mission.schema.json next to the plugin"
        VERBATIM)
    add_custom_target(${PROJECT_NAME}_schema ALL DEPENDS "${_mx_schema_out}")
    add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_schema)
    install(FILES "${MX_SCHEMA_FILE}" DESTINATION "${PROJECT_NAME}/assets/schema")

    # --- fonts/ next to the plugin ----------------------------------------------------
    set(_mx_fonts_out "")
    foreach(_font IN LISTS MX_FONT_FILES)
        get_filename_component(_font_name "${_font}" NAME)
        set(_out "${MX_OUT_DIR}/${PROJECT_NAME}/assets/fonts/${_font_name}")
        add_custom_command(OUTPUT "${_out}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_font}" "${_out}"
            DEPENDS "${_font}"
            COMMENT "Copying ${_font_name} next to the plugin"
            VERBATIM)
        list(APPEND _mx_fonts_out "${_out}")
    endforeach()
    add_custom_target(${PROJECT_NAME}_fonts ALL DEPENDS ${_mx_fonts_out})
    add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_fonts)
    install(FILES ${MX_FONT_FILES} DESTINATION "${PROJECT_NAME}/assets/fonts")

    # --- assets/world/world.bin next to the plugin (step M1a-1) -------------------------
    # The repository keeps it at assets/world/world.bin (or assets/world.bin); the plugin
    # always reads <plugin>/assets/world/world.bin.
    set(MX_WORLD_FILE "")
    foreach(_cand "${CMAKE_CURRENT_SOURCE_DIR}/assets/world/world.bin" "${CMAKE_CURRENT_SOURCE_DIR}/assets/world.bin")
        if(NOT MX_WORLD_FILE AND EXISTS "${_cand}")
            set(MX_WORLD_FILE "${_cand}")
        endif()
    endforeach()
    if(MX_WORLD_FILE)
        set(_mx_world_out "${MX_OUT_DIR}/${PROJECT_NAME}/assets/world/world.bin")
        add_custom_command(OUTPUT "${_mx_world_out}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MX_WORLD_FILE}" "${_mx_world_out}"
            DEPENDS "${MX_WORLD_FILE}"
            COMMENT "Copying world.bin next to the plugin"
            VERBATIM)
        add_custom_target(${PROJECT_NAME}_world ALL DEPENDS "${_mx_world_out}")
        add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_world)
        install(FILES "${MX_WORLD_FILE}" DESTINATION "${PROJECT_NAME}/assets/world")
        message(STATUS "world map: ${MX_WORLD_FILE}")
    else()
        message(STATUS "world map: no assets/world/world.bin yet (run missionx_world_convert); the Map window will say so")
    endif()

    # --- assets/random_pack.zip next to the plugin (build 33) ----------------------------
    # The required "random" pack. The plugin unpacks it into Custom Scenery/missionx_v4/random
    # when a key part is missing (never overwriting a file).
    set(MX_RANDOM_PACK_ZIP "${CMAKE_CURRENT_SOURCE_DIR}/assets/random_pack.zip")
    if(EXISTS "${MX_RANDOM_PACK_ZIP}")
        set(_mx_pack_out "${MX_OUT_DIR}/${PROJECT_NAME}/assets/random_pack.zip")
        add_custom_command(OUTPUT "${_mx_pack_out}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MX_RANDOM_PACK_ZIP}" "${_mx_pack_out}"
            DEPENDS "${MX_RANDOM_PACK_ZIP}"
            COMMENT "Copying random_pack.zip next to the plugin"
            VERBATIM)
        add_custom_target(${PROJECT_NAME}_random_pack ALL DEPENDS "${_mx_pack_out}")
        add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_random_pack)
        install(FILES "${MX_RANDOM_PACK_ZIP}" DESTINATION "${PROJECT_NAME}/assets")
    else()
        set(MX_RANDOM_PACK_ZIP "")
        message(STATUS "random pack: no assets/random_pack.zip (markers will be missing)")
    endif()

    # --- assets/templates/ next to the plugin (build 84; fix1 of 86: always copied) -------
    # Generate's data (the Medevac scenarios, scenes and object pools, made from the v3
    # template by tools/convert_v3_medevac.py). Copied after every build of the plugin (a
    # file(GLOB) at configure time missed files added later).
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/templates")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${MX_OUT_DIR}/${PROJECT_NAME}/assets/templates"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/templates" "${MX_OUT_DIR}/${PROJECT_NAME}/assets/templates"
            COMMENT "Copying assets/templates next to the plugin"
            VERBATIM)
        install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/templates/" DESTINATION "${PROJECT_NAME}/assets/templates")
    endif()

    # --- assets/certs/cacert.pem next to the plugin (build 69 fix1) ----------------------
    # Optional CA bundle for HTTPS (the internet METAR): the Mozilla bundle from
    # https://curl.se/ca/cacert.pem (MPL 2.0). Without it the system's certificates are used.
    set(MX_CA_FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/certs/cacert.pem")
    if(EXISTS "${MX_CA_FILE}")
        set(_mx_ca_out "${MX_OUT_DIR}/${PROJECT_NAME}/assets/certs/cacert.pem")
        add_custom_command(OUTPUT "${_mx_ca_out}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MX_CA_FILE}" "${_mx_ca_out}"
            DEPENDS "${MX_CA_FILE}"
            COMMENT "Copying cacert.pem next to the plugin"
            VERBATIM)
        add_custom_target(${PROJECT_NAME}_certs ALL DEPENDS "${_mx_ca_out}")
        add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_certs)
        install(FILES "${MX_CA_FILE}" DESTINATION "${PROJECT_NAME}/assets/certs")
        message(STATUS "certificates: ${MX_CA_FILE}")
    else()
        set(MX_CA_FILE "")
        message(STATUS "certificates: no assets/certs/cacert.pem (HTTPS uses the system's certificates)")
    endif()

    # --- Deploy into local X-Plane installations (after every build) ----------------
    # Copies the plugin and assets/ (schema, fonts, world.bin, random_pack.zip, certs, templates/*.json) to <XP root>/Resources/plugins/${PROJECT_NAME}/ for each root in
    # MX_DEPLOY_XP_ROOTS that exists. -DMX_DEPLOY=OFF to disable.
    option(MX_DEPLOY "Copy the plugin into local X-Plane installations after each build" ON)
    if(WIN32)
        set(MX_DEPLOY_HOME "C:" CACHE PATH "Folder that holds the X-Plane installations (C: = C:/xp12)")
    else()
        set(MX_DEPLOY_HOME "$ENV{HOME}" CACHE PATH "Folder that holds the X-Plane installations")
    endif()
    string(REGEX REPLACE "[/\\]+$" "" _mx_home "${MX_DEPLOY_HOME}")

    if(WIN32)
        set(MX_DEPLOY_XP_ROOTS
            "${_mx_home}/xp12" "${_mx_home}/xp12b" "${_mx_home}/xp12d"
            CACHE STRING "X-Plane root folders to deploy the plugin into (; separated)")
    else()
        set(MX_DEPLOY_XP_ROOTS
            "${_mx_home}/xp12" "${_mx_home}/xp12d" "${_mx_home}/xp12b" "${_mx_home}/xp12steam"
            CACHE STRING "X-Plane root folders to deploy the plugin into (; separated)")
    endif()

    if(MX_DEPLOY)
        set(_mx_deploy_script "${CMAKE_BINARY_DIR}/deploy_plugin.cmake")
        file(WRITE "${_mx_deploy_script}" [=[
string(REPLACE "|" ";" XP_ROOTS "${XP_ROOTS}")
get_filename_component(_name "${PLUGIN_FILE}" NAME)
foreach(_root IN LISTS XP_ROOTS)
    set(_plugins "${_root}/Resources/plugins")
    if(IS_DIRECTORY "${_plugins}")
        set(_dest "${_plugins}/${PLUGIN_NAME}/${PLATFORM_DIR}")
        file(MAKE_DIRECTORY "${_dest}")
        configure_file("${PLUGIN_FILE}" "${_dest}/${_name}.tmp" COPYONLY)
        file(RENAME "${_dest}/${_name}.tmp" "${_dest}/${_name}")
        configure_file("${SCHEMA_FILE}" "${_plugins}/${PLUGIN_NAME}/assets/schema/mission.schema.json" COPYONLY)
        string(REPLACE "|" ";" _fonts "${FONT_FILES}")
        foreach(_font IN LISTS _fonts)
            get_filename_component(_font_name "${_font}" NAME)
            configure_file("${_font}" "${_plugins}/${PLUGIN_NAME}/assets/fonts/${_font_name}" COPYONLY)
        endforeach()
        if(RANDOM_PACK_ZIP AND EXISTS "${RANDOM_PACK_ZIP}")   # build 33
            configure_file("${RANDOM_PACK_ZIP}" "${_plugins}/${PLUGIN_NAME}/assets/random_pack.zip" COPYONLY)
        endif()
        if(WORLD_FILE AND EXISTS "${WORLD_FILE}")   # step M1a-1: the world map, once made by missionx_world_convert
            configure_file("${WORLD_FILE}" "${_plugins}/${PLUGIN_NAME}/assets/world/world.bin" COPYONLY)
        endif()
        if(CA_FILE AND EXISTS "${CA_FILE}")   # build 69 fix1: the HTTPS CA bundle
            configure_file("${CA_FILE}" "${_plugins}/${PLUGIN_NAME}/assets/certs/cacert.pem" COPYONLY)
        endif()
        if(TEMPLATES_DIR AND IS_DIRECTORY "${TEMPLATES_DIR}")   # build 86 fix2: Generate's templates (custom_*.json there are never touched; 102 fix19: was generate/)
            file(GLOB _template_files "${TEMPLATES_DIR}/*.json")
            foreach(_template_file IN LISTS _template_files)
                get_filename_component(_template_name "${_template_file}" NAME)
                configure_file("${_template_file}" "${_plugins}/${PLUGIN_NAME}/assets/templates/${_template_name}" COPYONLY)
            endforeach()
        endif()
        message(STATUS "${PLUGIN_NAME}: deployed to ${_dest}")
    endif()
endforeach()
]=])
        string(REPLACE ";" "|" _mx_roots_arg "${MX_DEPLOY_XP_ROOTS}")
        string(REPLACE ";" "|" _mx_fonts_arg "${MX_FONT_FILES}")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND "${CMAKE_COMMAND}"
                "-DXP_ROOTS=${_mx_roots_arg}"
                "-DPLUGIN_FILE=$<TARGET_FILE:${PROJECT_NAME}>"
                "-DPLUGIN_NAME=${PROJECT_NAME}"
                "-DPLATFORM_DIR=${MX_PLATFORM_DIR}"
                "-DSCHEMA_FILE=${MX_SCHEMA_FILE}"
                "-DFONT_FILES=${_mx_fonts_arg}"
                "-DWORLD_FILE=${MX_WORLD_FILE}"
                "-DRANDOM_PACK_ZIP=${MX_RANDOM_PACK_ZIP}"
                "-DCA_FILE=${MX_CA_FILE}"
                "-DTEMPLATES_DIR=${CMAKE_CURRENT_SOURCE_DIR}/assets/templates"
                -P "${_mx_deploy_script}"
            COMMENT "Deploying ${PROJECT_NAME} to local X-Plane installations"
            VERBATIM)
    endif()
endif()

# --- GUI test program (ImGui + GLFW + OpenGL 3, no X-Plane) ------------------------------
if(MX_BUILD_TEST_APP)
    if(NOT EXISTS "${GLFW_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Missing dependency: ${GLFW_DIR}/CMakeLists.txt (or turn off MX_BUILD_TEST_APP)")
    endif()
    # Linux needs the X11 / Wayland development packages for GLFW, for example on Ubuntu:
    #   apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libwayland-dev libxkbcommon-dev
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
    add_subdirectory("${GLFW_DIR}" "${CMAKE_BINARY_DIR}/glfw" EXCLUDE_FROM_ALL)

    # ImGui's GLFW + OpenGL 3 backends: library code, so warnings off.
    add_library(mx_imgui_backend STATIC
        "${IMGUI_DIR}/backends/imgui_impl_glfw.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp")
    target_include_directories(mx_imgui_backend SYSTEM PUBLIC "${IMGUI_DIR}/backends")
    target_compile_options(mx_imgui_backend PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
    target_link_libraries(mx_imgui_backend PUBLIC mx_imgui glfw OpenGL::GL)

    add_executable(missionx_test_app tools/test_app/main.cpp tools/test_app/fake_sim_panel.hpp)
    target_compile_definitions(missionx_test_app PRIVATE MX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(missionx_test_app PRIVATE mx_core mx_ui mx_imgui_backend mx_fonts)
    mx_set_warnings(missionx_test_app)
    set_target_properties(missionx_test_app PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")

    # 102 fix20: the template check tool, with its window
    add_executable(missionx_template_check tools/template_check/main.cpp)
    target_compile_definitions(missionx_template_check PRIVATE MX_TEMPLATE_CHECK_GUI MX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(missionx_template_check PRIVATE mx_core mx_ui_tools mx_imgui_backend)
    mx_set_warnings(missionx_template_check)
    set_target_properties(missionx_template_check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MX_OUT_DIR}/tools")

    # build 39: the test app's folder (tools/) is laid out like the plugin root, filled from
    # the repository:
    #   tools/assets/  (assets/ as it is: world/world.bin, random_pack.zip)
    #   tools/assets/schema/mission.schema.json, tools/assets/fonts/*.ttf
    # tools/db/ is made at run time. The test app reads everything from here, like the plugin.
    set(_mx_ta_plugin "$<TARGET_FILE_DIR:missionx_test_app>")
    add_custom_command(TARGET missionx_test_app POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_mx_ta_plugin}/assets/schema" "${_mx_ta_plugin}/assets/fonts"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${_mx_ta_plugin}/assets"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${MX_SCHEMA_FILE}" "${_mx_ta_plugin}/assets/schema/"
        COMMENT "Filling the test app's assets/ from the repository"
        VERBATIM)
    if(MX_FONT_FILES)
        add_custom_command(TARGET missionx_test_app POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${MX_FONT_FILES} "${_mx_ta_plugin}/assets/fonts/"
            VERBATIM)
    endif()
endif()
