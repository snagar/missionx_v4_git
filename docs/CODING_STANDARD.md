# Mission-X Coding Standard

Simple English. This file is the rule book for all Mission-X code.

---

## 1. The project

- Mission-X is an X-Plane 12 plugin in C++20.
- It runs on Linux, Windows and macOS.
- It must build with GCC (Linux), MSVC (Windows) and Clang (macOS).
- One binary is shipped. Everything is open to everybody except the Designer screens, which open with a Designer access code (build 100). The developer's internal build (CMake `MX_INTERNAL=ON`) opens them without a code and is never published.
- The developer name is "Snagar.Dev" only. Do not write any country or legal origin in any file.

---

## 2. Libraries (in `libs/`)

| Library | Use |
|---|---|
| X-Plane SDK 4.x (`libs/xpsdk`) | Talking to X-Plane |
| Dear ImGui + ImgWindow | All windows and widgets |
| {fmt} | All text building: `fmt::format(...)` |
| loguru | All logging |
| nlohmann/json | Mission files, templates, settings, saved progress |
| json-schema-validator 2.4.x (pboettch) | Checks JSON files against their schema (draft 7) |
| Lua 5.4 + sol2 | Mission scripts |
| SQLite | OSM and airport databases |
| libcurl + zlib (TLS: OpenSSL on Linux, Schannel on Windows, the system on macOS) | HTTP (`mx::util::http_get_cai`: weather, later Overpass, Designer access codes are checked offline) |
| minizip | Reading zipped mission packages |
| stb_image | Loading images |
| miniaudio | Sound: decoding (MP3, WAV, FLAC) and, optionally, playback |
| ENet 1.3.18 [optional] | Network (UDP) |
| ed25519 | Checking Designer access codes, offline |
| Font Awesome 5 | Icons in the windows |
| doctest 2.5.x (tests only) | Unit tests (`tests/`, `missionx_tests`); not linked into the plugin |
| GLFW (test program only) | Window for the standalone test program; not linked into the plugin |

Do not add a new library without asking first.

Not used for now: FreeType (ImGui's built-in font rasterizer is used; FreeType is added only if needed).

Mission-X and Shared Cockpit should use the same copies of shared libraries (ImGui, ImgWindow, fmt, loguru, json), so their versions do not drift apart.

---

## 3. Folders

```
src/
  plugin/           entry points (XPlugin*), menus, flight loop, main-thread job queue
  ui/
    home/           mission picker
    briefer/        briefer screen
    mxpad/          in-flight MX-Pad
    generator/      random and template mission screens
    flight_plans/   external flight-plan database screen
    stats/          statistics screen
    settings/       settings screen
    designer/       Designer screens (need a Designer access code)
    ui_check/       developer screen: every shared UI part once (not for users)
    common/         shared widgets, popups, fonts, theme
  core/
    sim/            DataRef, registry, SimState, commands (the interface)
    sim/xplane/     real implementation: the ONLY code that calls XPLM
    sim/fake/       fake implementation for tests: recorded SimState, fake datarefs, fixed terrain
    geo/            points, distance, bearing, polygons
    mission/        mission model + types.hpp
    mission/io/     JSON read/write, schema checks, legacy XML import
    engine/         triggers, tasks, timers, mission flow
    designer/       Designer editing session: document, undo/redo, selection (no UI)
    script/         Lua binding and sandbox
    gen/            mission generator, OSM, Overpass
    sound/          sound interface + backends (miniaudio, X-Plane)
    net/            HTTP (curl)
    sync/           mission sharing over the network
    settings/       settings model, JSON read/write
    activation/     Designer access code, feature list
    log/            logging helpers
    util/           strings, UTF-8, files, time
tests/              automatic tests, run with the fake sim
tools/test_app/     standalone GUI test program (ImGui + GLFW + fake sim)
schema/             mission.schema.json and other JSON Schemas
```

Rules:
- Each screen and its own content lives in its own folder under `ui/`.
- Code used by more than one screen goes in `ui/common/`.
- All logic goes in `core/`. Screen folders hold UI code only.
- **`core/` never includes anything from `ui/`.** This keeps the engine testable without windows.
- **Only `core/sim/xplane/` calls XPLM.** All other code uses the `core/sim/` interface. This lets the same code run in X-Plane and in the test program.
- The screen list will be confirmed in the UI/UX discussion.

### 3.1 Shared UI code
- When the same UI pattern appears in a second screen, it moves to `ui/common/` as a generic function. Example: `ui_confirm_popup_cai(title, text, buttons)` for quit, cancel and confirm.
- Each new shared UI function is listed in the delivery report, for approval.

### 3.2 Screens and the test program
- A screen draws with plain ImGui calls inside its own draw function.
- ImgWindow is only a thin host that calls this draw function inside X-Plane. The test program hosts the same function in a GLFW window.
- Screens never call XPLM directly; they call `core/` services.
- Things that can only be tested inside X-Plane: 3D objects, the 2D map layer, sounds, Panel Graphics rendering.
- SQLite databases are read from their normal location in both X-Plane and the test program.

### 3.3 Designer mode (Designer access code)
- There is one plugin for users and designers.
- The Designer screen is hidden until "Designer mode" is turned on in the settings, and it needs a Designer access code (About > Access to the Designer screens).
- The Designer screen builds missions inside the X-Plane world: it picks locations from the plane or the camera, shows areas on the 2D map, and (later) places 3D objects and saves them as `object_set` templates.
- Designers can still write missions by hand in any text editor, helped by the JSON Schema.

---

## 4. Namespaces

- The root namespace is `mx`.
- Each folder is one namespace:

| Folder | Namespace |
|---|---|
| `core/sim` | `mx::sim` |
| `core/geo` | `mx::geo` |
| `core/mission` | `mx::mission` |
| `core/mission/io` | `mx::mission::io` |
| `core/engine` | `mx::engine` |
| `core/designer` | `mx::designer` |
| `core/script` | `mx::script` |
| `core/gen` | `mx::gen` |
| `core/sound` | `mx::sound` |
| `core/net` | `mx::net` |
| `core/sync` | `mx::sync` |
| `core/settings` | `mx::settings` |
| `core/activation` | `mx::activation` |
| `core/log` | `mx::log` |
| `core/util` | `mx::util` (may split: `mx::util::str`, `mx::util::fs`, …) |
| `ui/...` | `mx::ui` (may add one level per screen, e.g. `mx::ui::briefer`) |

- Each domain has a `types.hpp` with its structs and enums. Example: `mx::mission::trigger_type` lives in `core/mission/types.hpp`.
- Group by domain, not by kind. Do not create `mx::structs` or `mx::enums`.
- Utility functions are free functions in a namespace. Do not use a class as a base just to get helper functions.
- Small helper functions that only one `.cpp` file uses go in an anonymous namespace in that `.cpp` file, not in the header.

---

## 5. Names

- Use **snake_case** for everything: types, functions, variables, parameters, files, folders and namespaces.
- Class members start with `m` + snake_case: `m_following`. **Plain data structs** (no behavior) do not use `m_`, so fields match their JSON keys: `leg.target.task`.
- Constants start with `k` + snake_case: `k_trial_seconds`.
- Every function written by Claude AI ends with `_cai`. Example: `pilot_axes_cai()`. Functions inside plain data structs do not use `_cai` (for example `value::make_text()`).
- A `std::variant` type alias ends with `_var`. Example: `task_kind_var`.
- **Never use `_cai` in names that Lua scripts see.** The Lua API keeps clean names, for example `mx.get_dref()`.
- Functions that draw UI start with `ui_`. Example: `ui_gap_cai()`. Do not also add `_ui` at the end.
- UI classes start with `ui_` too. Example: `ui_briefer`.
- Lambdas start with `lmbda_`. Example: `auto lmbda_by_rank = [](...) {...};`
- **No single-character names** for parameters, local variables, lambda parameters, structured bindings or loop counters. Every name says what it holds, for easier reading. Examples: `entry` not `e`, `leg` not `l`, `procedure` not `p`, `screen_pos` not `c`, `row_index` not `i`, `[icao, entry]` not `[k, v]`. Short is fine when it is a real word or a known term (`lat`, `lon`, `ppd`, `icao`, `url`). Class / struct members such as `ImVec2::x` are not ours and keep their names. (Snagar.Dev, build 69 fix2; older code is renamed file by file when it is touched.)
- Put the unit at the end of a number's name, in snake_case:

| Unit | Suffix | Example |
|---|---|---|
| meters | `_m` | `gap_m` |
| meters (mission file keys, legacy style) | `_mt` | `length_mt` |
| feet | `_ft` | `elev_ft` |
| nautical miles | `_nm` | `distance_nm` |
| kilograms | `_kg` | `payload_kg` |
| seconds | `_sec` | `hover_time_sec` |
| milliseconds | `_ms` | `delay_ms` |
| degrees | `_deg` | `heading_deg` |
| meters per second | `_ms` is taken, use `_mps` | `ground_speed_mps` |
| knots | `_kt` | `airspeed_kt` |

  The same suffixes are used in JSON keys.
- **Never use these words as names**, because Windows defines them as macros: `far`, `near`, `small`, `interface`, `min`, `max`, `ERROR`, `DELETE`, `IN`, `OUT`, `OPTIONAL`, `TRUE`, `FALSE`, and Win32 API names such as `CreateWindow`, `GetObject`, `SendMessage`.
- CMake defines `NOMINMAX` and `WIN32_LEAN_AND_MEAN` on Windows as an extra guard.

---

## 6. Comments

### 6.1 Classes
Every class has a details comment above it with:
1. What the class does (its role).
2. The role of each public function, in one line each.
3. The call flow: who calls what, and in which order.

Example:
```cpp
// ui_briefer_cai
// Role: shows the mission briefing and starts the mission.
//
// Functions:
//   draw_cai()          - draws the whole window, called every frame by ImgWindow.
//   load_mission_cai()  - fills the screen from a loaded mission.
//   ui_start_button_cai() - draws the start button and sends "start" to the engine.
//
// Flow:
//   home screen -> load_mission_cai() -> (every frame) draw_cai() -> ui_start_button_cai()
//   -> engine::start_mission_cai()
```

### 6.2 Functions
- Every function has a short comment above it that says what it does.

### 6.3 Flow inside a function
- When a function has complex logic, split it into steps with small gaps (empty lines) and a comment per step:
```cpp
// step 1: read the target trigger
...

// step 2: check the plane is inside the radius
...

// step 3: mark the task as done
...
```
- Flow comments are encouraged.

### 6.4 Version comments
- The base version (the first rewrite) has no version comments.
- Any addition or change after the base gets a version comment next to it. This can be a new parameter, function, or code block.
- Format: the version in brackets, at the end of the line or above the block.
```cpp
int retry_count{ 3 }; // (4.0.2)

// (4.0.3) retry when the Overpass server is busy
...
```

---

## 7. Clean code

- Build with **no warnings**: `-Wall -Wextra -Wpedantic -Wshadow` on GCC/Clang, `/W4` on MSVC.
- Third-party code in `libs/` is excluded from warnings: it is added as SYSTEM includes, and MSVC uses `/external:W0`.
- No `-fpermissive`.
- The plugin log is `<plugin folder>/missionx_v4.log`; the two previous logs are kept as `.log.1` and `.log.2`. Warnings and errors are also mirrored to X-Plane's `Log.txt`.
- The test app's log is `<the test app's folder>/logs/missionx_v4_test_app.log` (same rotation); its warnings and errors also go to the terminal. (build 69 fix4, build 70)
- Every log line starts with its area, so logs are easy to search. Example: `mission load: ...`, `overpass: ...`, `activation: ...`.
- More rules: "Logging levels and trace" below.
- Text is UTF-8 everywhere. MSVC builds with `/utf-8`. Do not define `_MBCS`. File paths use `std::filesystem::path` (wide APIs on Windows).

---

## 8. Errors

- **Nothing may throw into an X-Plane callback.** Every XPLM callback (flight loop, draw, menu, message) catches all exceptions at its edge and logs them.
- Functions that can fail return a result type (value or error text). The caller must check it.
- Exceptions are allowed inside `core/` for real errors (for example, a bad JSON file), but they are caught before they reach X-Plane.
- Mission load errors are reported with the JSON path, for example `/flight_plan/0/triggers/2: unknown message 'msg_0'`.

---

## 9. Threads

- **XPLM calls are allowed only on the main thread.**
- The plugin is thread safe. Data shared between threads is protected (mutex or atomic), or is passed by moving it, not by sharing it.
- Worker threads that need an XPLM call use the **main-thread job queue**:
  1. The worker creates a job: a small function to run on the main thread.
  2. The worker puts the job in the queue. The queue is protected by a mutex.
  3. The worker waits for the result on its own `std::future`, with a timeout.
  4. The main thread runs all queued jobs once per flight loop and sets each result.
- Results go back through the job's own future, never through shared static variables.
- Long work (HTTP, mission generation, database queries) never runs on the main thread.

---

## 10. Memory and ownership

- No raw `new` and `delete`. Use values, `std::unique_ptr`, `std::make_unique` and standard containers.
- No global mutable state. Services (mission state, settings, navigation data, UI state) are created at plugin start and passed to the code that needs them.
- Use `std::variant` for "one of several types". Do not write custom unions.
- **A `std::variant` may only hold our own struct types**, never `bool`, numbers, strings or pointers. (A text like `"hello"` can silently become `true` in a variant that holds `bool`.) For primitive values use a small struct with named `make_*` functions, like `mx::mission::value`.
- A variant lives inside a wrapper struct that holds the common fields and the comments.
- `min` and `max` are banned names; JSON keys `"min"`/`"max"` map to struct fields `low`/`high`.

---

## 11. Settings

- Settings are stored as **JSON** in `<X-Plane>/Output/preferences/missionx_v4.json` (survives a plugin reinstall). Keys an older plugin does not know are kept.
- New settings go in `core/settings/settings.h`, are read and written in `core/settings/settings.cpp`, and get a control on the Settings screen with a sensible default.
- The type of control follows the setting: checkbox for on/off, slider or number box for numbers, list for choices.

---

## 11.1 JSON files (missions, templates, settings, saves)

- Files are read and written with **`nlohmann::ordered_json`**, so key order stays as the designer wrote it. Do not use plain `nlohmann::json` for files that people edit.
- The parser accepts `//` and `/* */` comments when reading, but they are **lost when the file is saved**.
- **Comments that must survive saving go in keys that start with `//`:**
  ```json
  {
    "//": "Landing zone near the hospital",
    "//slope": "Check the slope before landing",
    "name": "lz_hospital",
    "lat": 34.916, "lon": -83.458
  }
  ```
  - The plugin ignores every key that starts with `//`.
  - One object cannot have two keys with the same name, so use `"//"`, `"//2"`, `"//slope"` and so on.
  - The schema allows `//` keys in every object.
- This rule is also explained, with an example, in the designer guide.

### 11.2 Mission schema
- The schema is written in **JSON Schema draft 7**.
- The mission file's `format` key is a date number: `YYYYMMDD` (for example `20261209`). No revision part. If we ever need one during development, a separate revision key is added.
- The loader validates a short-lived `nlohmann::json` copy (the validator does not take `ordered_json`); reading and saving use `ordered_json`.

- `schema/mission.schema.json` (JSON Schema) describes the mission file.
- It is used by the plugin to check missions, by editors for autocomplete, and by LLMs to write missions.
- The schema describes the shape of the file. Rules about meaning (for example, "a task must point to a trigger that exists") are checked by the loader, which reports errors with the JSON path.
- The schema ships with a short designer guide for LLMs and a few example missions.

---

## 11.3 Mission model rules

### Structure
- A mission has one flight plan. The flight plan has one or more legs (waypoints). Each leg has one or more tasks.
- There are no objectives. Tasks belong directly to a leg.

### Engine: events -> conditions -> actions
- The engine is built on one mechanism for everything:
  - **Events:** leg started, task done, message ended, choice picked, timer expired, ...
  - **Conditions:** checks on positions, datarefs, variables, inventory, script results.
  - **Actions:** start leg, reveal leg, set leg target, set variable, play message, add inventory item, end mission, ...
- A fixed mission is the simple case: "leg 1 done -> start leg 2".
- Narrative messages use the same mechanism (`on_end` actions, choices, variables).

### Tasks
- A task holds its condition directly.
- `mandatory` tasks must succeed for the leg to succeed (default success rule).
- `depends_on`: a task is not evaluated until the tasks it depends on are done.
- Location tasks have a **subject**: `plane`, `camera`, or (later) `object`.
- Other task types: `script` (Lua), `inventory`, `timer`, `dataref`.
- Standalone triggers stay for things that are not part of success (for example, a message when 2 nm from the target).

### Defaults and leg flow
- Defaults for keys a designer may leave out live in `core/mission/defaults.hpp`, used by both the checks and the engine.
- A task is **mandatory by default** (`"mandatory": false` turns it off). The flag only matters when the leg has no `success` rule.
- The first leg in the list starts the mission.
- `start_leg` starts a leg (and reveals it, when hidden).
- When a leg succeeds and its `on_success` has no `start_leg` and no `end_mission`, the **next leg in the list** starts. After the last leg, the mission ends with success.
- More than one mandatory task in a leg without a `success` rule gives a warning that lists them (all must succeed; the designer checks they do not conflict). Setting `"mandatory": true` on purpose gives no message.
- `end_mission` in any leg ends the mission there, even when more legs follow.
- **Positions** (`at`, and `center` of areas and rings) are one of: a point; `"target"` (the leg's own target, inside a leg only); `{"leg_target": id}`; `{"leg": id, "task": id}` (the center of that task's area; for `land_hover`, its `at`); `{"trigger": id}` (the center of that trigger's area). A polygon's position is its center point.
- **Plane position** (`{"plane": true}`): only in `at` of instances and markers (for example, cargo placed next to the plane). Calculated once when the item is created (mission start for mission-level items, leg start for leg items), then fixed and kept in the save file. Without an offset it gives a warning (the object would be inside the plane).
- **`offset`** works on every position form: `bearing_deg`, `bearing_from` (`"north"` default, or `"plane_heading"`; later `"target_direction"`), `distance_m`, `plus_wing_span` (adds wing spans: 1 = one wing span). This replaces v3's `relative_pos_bearing_deg_distance_mt` expressions.
- Instances have `heading_from` (`"north"` default, or `"plane_heading"`) next to `heading_deg`.
- References use ids, never JSON paths: a JSON path silently points elsewhere when items are reordered.
- A mission-level instance needs a position; `"at": "target"` only works inside a leg.
- **The leg target is a task (build 14, FIXES D30):** `"target": { "task": "<id>", "name": ..., "icao": ..., "park": { "lat", "lon", "heading_deg", "name" } }`, no lat / lon (build 92: "park" is the ramp to park at; the last leg's ramp gives the ways to finish). Build 96: a leg's `"wait_after": { "sec", "text" }` = the pause before the next leg. Build 97: a message's `"text_only": true` = shown, never read aloud. 102 fix2: `"flight_plan": { "legs_shown": "all" | "one_by_one" }` = how the legs are shown on the maps (default all; one_by_one: each leg when it starts, legs done stay); a leg's `"hidden"` and the `reveal_leg` action still apply; Generate writes one_by_one when its "revealed one at a time" choice is on. Build 95: a leg's `"unknown_location": { "lat", "lon" }` = the search marker (the exact spot is not known: no marker or rings at the scene; the pilot's maps and deck point at the search marker). The leg's position = that task's position (a location task: its area's center; `land_hover`: its `at`). A task's area must have its own `center` (it cannot use the leg's target: that would point at itself); `land_hover` has a required `at`. "Own target" (markers, instances, a trigger circle without a center) = the target task's position. A leg without a target task is allowed (for example, tasks from a script): no GPS waypoint, an "info" note, and an error for anything that uses its own target or `{"leg_target"}` to it. Deleting the target task makes the next task the target; renaming it follows.
- **land_hover markers** (build 15): always placed by the plugin (center + a ring at the landing radius); there is no "markers" key.
- **Designer fields** (build 15): optional values stay empty with a grey hint; never write a default value the designer did not choose.
- **Check levels:** error (blocks), warning, and **info** (build 14, FIXES D33): something is not filled in yet (no title, no start position, no briefer text, a message without text, a leg without a target task). Info never blocks and is not shown to the pilot.

### Flow actions (build 13)
- `start_leg` (shown in the Designer as **"go to leg"**) and `end_mission` end an action list: at most one of them per list, and it must be the last action. The checks give an error otherwise; the Designer keeps it last. `play_message`, `reveal_leg`, `set_variable` (and later `run_script`) may repeat. Actions run top to bottom.

### Engine v1 behaviour (core/engine/runner)
- Timers use the sim clock (`sim/time/total_running_time_sec`): pausing X-Plane pauses holds, time limits and messages.
- A leg that fails runs `on_fail`; without `start_leg` / `end_mission` there, the mission fails.
- `start_leg` while another leg is active leaves that leg ("skipped"). A leg started again starts its tasks over.
- A leg with no mandatory tasks and no `success` rule succeeds at once.
- Location tasks: inside the area (+ height bands, + on_ground) for `hold_sec` (leaving resets the timer). The camera subject uses the camera position; `on_ground` always checks the plane.
- `land_hover`: hover = in the air, inside the hover radius (40 m) and 0..30 ft above ground for 10 s; land = on the ground, inside the landing radius (500 m), ground speed under 2 m/s, for 5 s. Either one completes the task.
- Triggers fire when the subject enters the area (once, or each entry with `repeat`), only in their `active_in_legs`.
- Messages play one at a time; without a sound a message shows for max(3 s, 1.5 s + 0.4 s per word). `on_end` runs when it ends. Messages already queued still show after the mission ended.
- Scoring samples pitch, roll and g-force twice a second while in the air; each sample gets the weight of the first band (best, good, average) it falls in; the score is the average weight / the best weight. `center_line_m` is not measured yet.
- `{plane:true}` positions use the plane at leg start (leg items) or mission start (mission items).
- 3D objects (core/engine/scene): leg instances and markers appear when their leg starts and go when it ends; mission instances stay until the Mission window is closed. Height: a point's `elev_ft` (above sea level) or the ground + `above_ground_ft`. Ring markers face outwards. `land_hover` with `"markers": true` uses the object id `marker` (else the first object): a center marker and a ring of 16 at the landing radius. The pilot can hide all markers. Objects load asynchronously. Show distance (FIXES E1): an item exists only while the plane is within its `show_distance_m` (the instance's, else its object's, else 10 nm; 100 m .. 50 nm); nothing is probed or created out of range. "Above ground" = probe the ground (from 10000 m down) each time the item is shown or refreshed, then add `above_ground_ft`; a miss waits (problem after 20 s). After a scenery load the visible items are probed again and moved, at most 30 items per frame.
- Main-thread jobs: `mx::util::main_queue_cai` (worker posts, flight loop runs, std::future result, cancelled at shutdown).

### Leg success groups
- Default (no `success` key): all mandatory tasks.
- Groups use `all_of` (and), `any_of` (or) and `not`, and may nest:
  ```json
  "success": { "any_of": [ { "all_of": ["a", "b"] }, { "all_of": ["c", "d"] } ] }
  ```
- Every task name in a group must exist; the loader checks this.
- Anything more complex uses a `script` task.

### Hidden legs and dynamic targets
- A hidden leg is written in the file but is not shown and not added to the GPS until an action reveals it.
- The engine is designed from day 1 for a real "dynamic next leg"; the full feature comes later.
- A leg target can be resolved at runtime (point list, ICAO search in SQLite, OSM, script).
- **The fallback chain must end with a target that always works** (for example, a fixed point or "return to the start location"). The loader rejects a chain without it.
- Prefer anchoring the search to a known point, so the Designer can resolve and show it in advance.
- `on_resolve_fail` actions are the last safety net: show a message, then skip the leg or end the mission cleanly.
- When a fallback is used, the user is told (for example, "no hospital found, return to base").
- The RandomEngine output is a normal mission file and goes through the same loader and checks.

---

## 11.3.1 Mission folders and files

- Fixed type folders: `sound/`, `obj/`, `images/`, `scripts/`, `text/`. Subfolders are allowed inside them.
- A file path in the mission is written relative to its type folder: `"sound": "leg01/start_message.mp3"` means `sound/leg01/start_message.mp3`.
- Use `/` only, on every platform.
- **Search order for a file:**
  1. the folder of the mission file, in its type folder;
  2. the mission root (where the template lives), in its type folder.
- **Templates:** the template sits in the mission root. Generated missions go in `generated/<name>/mission.json`, and use the root's shared folders.
- **3D objects:** one `file` key. Lookup is always **virtual path first (X-Plane library), then physical** (steps 1-2, then relative paths such as `../../`, then absolute paths with a warning). Log lines: `found virtual file: {path}` / `found physical file: {path}`.
- Sounds and images may point outside the mission folder, with a warning.
- **Lua scripts must stay inside `scripts/`.** The loader refuses paths outside it.
- The loader checks that every referenced file exists, and reports missing files with their JSON path.

---

## 11.3.2 3D objects and instances

- **`objects`**: the files. One entry per file (id + `file`). Nothing is placed from here.
- **`instances`**: things placed in the world. Each points to an object; many instances can use one file.
  - Keys: `id`, `object`, `at` (a point or `"target"`), `heading_deg`, `pitch_deg`, `roll_deg`, `above_ground_ft`, `show_distance_m` (objects may have it too).
  - Mission-level instances exist for the whole mission. Leg-level instances exist only while that leg is active.
- **Markers are instances** in a list the user can hide with one button. A ring creates N instances of one object.
- `object_set` templates (later) are saved groups of instances.

---

## 11.3.3 Mission checks

The loader runs these steps in order. A step runs only if the step before it passed. Steps 3-7 collect all their results in one run.

1. JSON parse (syntax, comments)
2. Schema check (shape, types, unknown keys)
3. Id check (unique per kind)
4. Link check (`depends_on`, success groups, leg actions, messages, `leg_target`, `active_in_legs`, instance -> object)
5. Task check (rules per task type, no `depends_on` loops)
6. Leg flow check (every leg reachable, the mission can end)
7. File check (sounds, images, texts, scripts, 3D objects)

Every result has a **severity** (`error` or `warning`), a JSON path and a text. Moving a check between error and warning is a one-line change.

**Errors** (the mission cannot start):
- JSON syntax errors; any schema error.
- Duplicate ids.
- Broken links (missing task, leg, message or object).
- A `depends_on` loop.
- `land_hover`: hover radius not smaller than the landing radius.
- No reachable `end_mission`.
- A Lua script outside `scripts/`, or a missing script file.
- An unknown `format` number.

**Warnings** (the mission starts):
- Missing sound file (message shown without sound).
- Missing image.
- 3D object file not found (the instance is not placed).
- A sound, image or object path outside the mission folder, or an absolute path.
- A leg that is never started or revealed.
- A message or object that is never used.
- A task that is not mandatory and not used in any success group.
- No briefer text.

**Per mode:**
- User: errors stop the mission from loading and show a short list. Warnings go to the log only.
- Designer: the mission always loads, so it can be fixed. "Start" is disabled while there are errors. Errors and warnings both appear in the error list.

---

## 11.4 Sound

- `core/sound/` is one interface (`play`, `stop`, `volume`, ...) with two backends:
  - **miniaudio:** decodes and plays by itself; supports streaming (background music loops).
  - **X-Plane:** miniaudio decodes, X-Plane plays with `XPLMPlayPCMOnBus`.
- A setting chooses the backend in the plugin. The standalone Designer and the test program always use miniaudio.
- Radio (COM) output is opt-in, and only with the X-Plane backend.
- With the miniaudio backend:
  - volume follows X-Plane's volume datarefs by a ratio, checked every few seconds;
  - sounds pause when X-Plane is paused;
  - output goes to the system default device (a device choice may be added later).
- Decoding runs on a worker thread, never on the main thread.
- **v1 state (build 8):** the X-Plane backend reads `.wav` itself (`core/sound/wav`, PCM 8/16/24/32 bit and float) on the main thread when the message starts (a few ms for a message). `.mp3` / `.ogg`, streaming, and the worker-thread decode come with miniaudio (`miniaudio.h` is not in `libs/` yet; the "miniaudio" setting reports "not available"). Settings: `sound_backend` ("xplane" | "miniaudio"), `sound_on_com`, `sound_volume` (0..1). A message with a sound lasts as long as the sound + 0.5 s; "Next" stops the sound.

---

## 12. Network protocol (if we build network features)

- Any change to the messages raises `k_protocol_version` in `core/sync/protocol.h`, with a note in its history comment.
- A new message needs an entry in the `msg_type` enum, the message variant, and the encode and decode code.

---

## 13. Words used in code and documents

- Build 100: say "access to the Designer screens" and "Designer access code". No "Free" / "Pro" words to users.
- Never say "licence", "license" or "edition" to users.
- A code comes after a donation: the proof goes to snagar.dev@protonmail.com. Never state an amount.
- Code uses the same words: the namespace is `mx::activation`, not `license`.
- Bug reports: snagar.dev at protonmail.com.

---

## 14. Versions and delivery

- Version scheme: **TBD** (keep the date style, for example 26.12.1, or start the rewrite at 4.0.0).
- The build number goes up by 1 with every delivery. `docs/COMPATIBILITY.md` is updated to match.
- A delivery is a zip `missionx_<version>.zip` with only the changed files, under a top folder `missionx/`.
- Each delivery says which files are new, and says **"clean build needed"** when a header or CMake file changed.
- Step zips: `missionx_<yyyymmdd>_step<step>_build<n>_<topic>.zip`. A fix for a delivered step keeps that zip's name and adds `_fix<n>` (`..._designer_wiring_fix1.zip`, then `_fix2`).
- A full source zip (`..._full.zip`) holds all of `src/`, `tests/`, `tools/`, `docs/`, `schema/`, `examples/`, `cmake/` and `CMakeLists.txt` (never `libs/`); it is unpacked over the project and replaces the step zips before it.

---

## 15. How we work

- First explain the plan and the effort (low, medium or high). Wait for "go" before writing code.
- When asked only to analyse, change nothing.
- Any self test needs an explicit confirmation. The designer can also run it, so provide the test command.
- Save credits: keep replies short and in Simple English, read only the needed parts of big files, and do not repeat builds or tests without need.

---

## 16. Documents

- Use Simple English in all documents.
- `README.txt` is for users: plain text, simple English, no technical details. Describe what things do, not what the screen looks like.
- `DEVELOPER.txt` holds the technical details.
- The User Guide master is the `.docx` in `docs/`. The user exports the PDF from it. When the guide changes, update the `.docx` and its Markdown copy.

---

## 17. Open items

- Version scheme (section 14).
- Final screen list (section 3), to be decided in the UI/UX discussion.
- Default sound backend (section 11.4), after testing.
- Standalone Designer map (OSM or other tiles), later.
- Object pools: an instance may pick its object from a pool (for the RandomEngine and dynamic legs).
- `bearing_from: "target_direction"` (v3 `{vec}`), for the RandomEngine.
- Checkpoints (save / load of a running mission): stored in the plugin's own `saves/` folder. A checkpoint keeps the mission state, the plane position, the dataref values at that time and the plane-related datarefs, so loading it continues the flight smoothly. Plane-relative instance positions are kept too.
  - **v1 (build 10, core/engine/checkpoint):** `<plugin>/saves/<mission id>_<yyyymmdd_hhmmss>.json`, format 1. Holds the mission id, title and file, the plane (position, heading, speed, on ground), the plane datarefs in `k_plane_datarefs` (fuel per tank, payload, stations, zulu time, date), and the engine state (`runner_checkpoint`: legs and tasks with hold timers, triggers, variables, message queue, scores, events). Times are stored as seconds since the mission start, so any sim clock works. Loading: plane first (XPLMPlaceUserAtLocation, in the air with its speed), then the datarefs, then the engine; the active leg's 3D objects come back; plane-relative positions use the saved "plane at leg start". "Save checkpoint" is in the Mission window (not for Test fly); "Go on from here" is on the briefing page.

## 18. Work order

1. Mission format v0: schema, model structs, loader with error paths, tests with fake sim data. (medium)
2. Designer screen v1: capture positions, edit points and triggers, save, reload, error list. (medium)
3. Map layer: show areas on the 2D map. (medium)
4. 3D object placement and `object_set` templates. (high, later)

## Logging levels and trace (build 24 fix1)

- Levels: `LOG_ERROR`, `LOG_WARN`, `LOG_INFO`, `LOG_DEBUG`, and `LOG_TRACE(category, ...)`.
  The level is the setting `log_level` (default "info"; Settings > General); a Debug build
  never goes below "debug".
- `LOG_TRACE` writes only when the level is "trace" **and** its category is ticked
  (`trace_categories`): `objects` (3D objects), `mission_files`, `engine`, `sound`,
  `map_cues`, `network`, `ui`. It costs one atomic read when off. Write the category
  without the enum name: `LOG_TRACE(objects, "read {} in {} ms", file, ms);`
- Add trace lines one per step (what was asked, what was found, how long it took), in the
  category of the area. New areas get a new category in `mx::log::trace_cat`.
  Categories since then: `database`, `weather` (METAR; HTTP itself is `network`).

### What each line shows (build 69 fix4, Snagar.Dev)
- **The function it comes from.** The macros add it by themselves: `[read_metar_cai] metar: ...`;
  the log's preamble adds the file and line (`metar_service.cpp:62`), which tells functions of the
  same name apart (`get_cai`). Never write the function name by hand. Inside a lambda `__func__`
  is "operator()", so lambdas use the `*_AS` macros with the lambda's name:
  `LOG_INFO_AS("lmbda_on_click", "designer: clicked {}", id);`, `LOG_TRACE_AS("lmbda_x", ui, ...)`.
- **Its area** first (see section 7): `http: ...`, `metar: ...`, `plate: ...`, `test app: ...`.
- **The facts to act on:** what was asked (the ICAO, the file, the URL), what came back (status,
  size, count, the value), how long it took (ms) when it can be slow, and for a failure the
  error in words with its code.

### What each level is for
| Level | For | Example |
|---|---|---|
| error | something failed and the user loses something | the mission file cannot be saved |
| warning | something failed, the app carries on | the internet METAR could not be read |
| info | each user action that changes something, each outside request, start and end; once, not per frame | `http: GET ... answered 200 after 312 ms (95 bytes)` |
| debug | values that help find a bug | the fit's zoom, a query's row count |
| trace | step by step, per category | each card placement, a cached METAR used |

### Never in the log
- **Secrets:** Designer access codes, keys, passwords, tokens. HTTP requests that carry one use
  `http_get_cai(..., http_log::quiet)`: only the host, the status, the size and the time.
- **Licensed data:** the contents of the user's navigation data (Navigraph or other paid data):
  log counts, file names and errors, never records.
- **Every frame:** drawing code logs only when something changes (an open, a click, a fit,
  a setting), never inside the per-frame drawing; a per-frame value goes to a trace line that
  fires on change.

