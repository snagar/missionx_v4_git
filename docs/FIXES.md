# Mission-X v4 - fixes to do

Developer: Snagar.Dev

Fixes and changes found while testing builds 3-10 (steps 7e-13). We implement them after
the tests of step 11 are finished. Each entry: what, where it was found, decision.
Mark an entry `[x]` when it is done, with the build number.

---

## Designer

- [x] **D1. Remove the "Designer tools" window** (found: step 7e test, 2026-12-10).
  Its parts move:
  - Test fly / Stop and Reload -> the outline toolbar.
  - Units and Larger text -> a settings button (gear) in the outline toolbar.
  - Live plane and camera positions -> a thin bar at the bottom of the Inspector
    (the only place where positions are captured).
  - Map (later) -> its own window.
- [x] **D2. The Designer menu / command opens the outline window only** (step 7e test).
- [x] **D3. The Inspector opens on demand** (step 7e test): on the first selection in the
  outline or a click on a problem; it stays open after that and remembers its position.
  Closing it is fine; the next selection opens it again.
- [x] **D4. The outline is the main Designer window** (step 7e test): the Open / New /
  Save as / Discard / Unsaved popups live there (one ImGui context per X-Plane window).
  Keyboard shortcuts in the Inspector that need a popup must open the outline first.
- [x] **D5. Tools window: "Camera" label runs into the latitude** (step 7e screenshot).
  Goes away with D1; the new Inspector bar must use a fixed label column.
- [x] **D6. Write D1-D4 into UI_GUIDELINES.md section 5** when they are done.

- [x] **D7. Crash: a section title without help text** (step 7f test): `ui_help_marker_cai(nullptr)`
  -> PushID(nullptr). Fixed in step7f fix1, kept in build 11.
- [x] **D8. Problems list rows showed no text** (step 7f test): the text was drawn left of the
  window. Fixed in step7f fix2, kept in build 11.
- [x] **D9. Save as: explain that the name creates a folder** (step 7f test): the popup shows
  the full path, says the folder is created, lists the folders that exist (click = use),
  pre-fills the mission id, refuses reserved names (random, generated, saves, templates,
  names starting with _).
- [x] **D10. Test app: only the outline opens at first** (step 7f test); the other windows
  (Inspector, Missions, UI check, load report, Fake sim) open from the outline's Windows
  button and remember whether they were open.

- [x] **D11. Text size setting did nothing; text looked small** (build 11 test). Cause: the
  size was written to `style.FontSizeBase` after NewFrame; ImGui's next font change put it
  back. Now each window pushes its size (`theme::push_text_size_cai`). The on/off "+2 px"
  became a choice: Small 14, Normal 16 (default), Large 18, Extra large 20 px
  (settings `text_size`; an old `large_text: true` reads as Large).
- [x] **D12. Outline: the top items in two columns** (build 11 test).
- [x] **D13. Outline: sections open / close and scroll** (build 11 test): each section header
  opens and closes (remembered in the settings, `outline_sections`); more than 8 rows scroll
  inside the section; a new selection inside a closed section opens it.
- [x] **D14. How the Inspector opens** (build 11 test): one click (or a double click) on any
  row selects it and opens the Inspector, also when the row was selected already; while
  the Inspector is closed the selected row shows a pencil. The Windows button opens it too.

- [x] **D15. Text sizes** (build 12 test): Noto Sans looks small, so Normal is 17 px:
  Small 15, Normal 17, Large 19, Extra large 21 (help / tooltips / messages + 2).
- [x] **D16. Leg description "file" gave errors at once** (build 12 test): an empty file name.
  Switching to "File in text/" now fills `<leg>_description.txt` (briefer.txt, <message>.txt,
  end_success.txt / end_fail.txt elsewhere); an empty name is never stored.
- [x] **D17. "one text / lines" removed** (build 12 test): the editor offers "Text" or
  "File in text/"; one line is stored as a string, more lines as a list.
- [x] **D18. "hidden" on the first leg** (build 12 test): "(ignored for the first leg)" next to
  it (legs can be moved, so it is not disabled); help mark explains.
- [x] **D19. Target fields help** (build 12 test): ICAO, name (shown to the pilot only), ramp.
- [x] **D20. Elevation: "on the ground" check box** (build 12 test): ticked = the plugin finds
  the ground; unticked shows the height above sea level (0 = sea level).
- [x] **D21. Trigger radius 50 m by default, in meters** (build 12 test); "in nm" stays an
  opt-in check box. New circle areas are 50 m too.
- [x] **D22. Height bands help** (build 12 test): above ground vs above sea level, saved in feet.
- [x] **D23. Actions** (build 12 test): help mark per action; "start leg" is shown as
  "go to leg"; "go to leg" and "end mission" end a list: only one, always last (the editor
  keeps it last and offers only one; the checks give an error otherwise); "Run from top to
  bottom"; "Add action" adds before the flow action and scrolls to the new row. Same in
  messages' "When the message ends".
- [x] **D24. Message label colour: 20 swatches** (build 12 test), stored by name
  (red, orange, sky...); "#rrggbb" in a file still works; dark text on light colours.
- [x] **D25. 3D object file help** (build 12 test): virtual path, the mission's obj/ folder,
  a physical path relative to the mission folder; a full path warns.
- [x] **D26. "at" choices** (build 12 test): "a task's area center", "a trigger's area center";
  the plane choice says "when this leg starts" or "when the mission starts".
- [x] **D27. Inspector positions bar: icons overlapped "Plane" / "Camera"** (build 12 screenshot).

Done in build 11 (`missionx_20261210_build11_full.zip`): D1-D10.
Done in build 12 (`missionx_20261210_build11_full_fix1.zip`): D11-D14.
Done in build 13 (`missionx_20261210_build11_full_fix2.zip`): D15-D27.
Done in build 14 (`missionx_20261210_build11_full_fix3.zip`): D28-D35.

### Build 13 test, 2026-12-10 (done in build 14)

- [x] **D28. Selected colours.** Drop-down lists: the chosen entry is green with a check
  mark in front. The selected outline row stays blue ("what you edit"); section headers
  stay neutral.
- [x] **D29. Lat / lon with 6 decimals** (about 0.1 m) in every field; captures already
  store 6.
- [x] **D30. The leg target comes from a task.**
  - The leg's Inspector gets a "Target task" picker (default: the first task with a
    position) and shows that task's lat / lon (read only). Optional on the leg: a name
    shown to the pilot and an ICAO (for an airport target, shown and used for the GPS).
  - A task's position = its area's center (circle center, polygon middle).
  - A task's area cannot use "own target" any more (it would point at itself): it needs
    its own position (point / capture, another leg's target, a trigger's area).
  - land_hover gets its own position (point with capture + offset).
  - Markers and instances: "own target" = the center of the leg's target task.
  - A leg without a target task (for example, tasks from a script outcome) is allowed:
    no GPS waypoint, and an error for anything that needs its target.
  - The start keeps its own position and ICAO.
  - Schema: leg `target` = `{ "task": "<id>", "name": ..., "icao": ... }`, no lat / lon
    (still format 20261209: not released yet). Update both examples, the checks, the
    engine (resolve, land_hover, GPS) and the tests.
- [x] **D31. Leg tasks are easy to find.** Legs start open; under each leg the groups
  "Tasks (n)", "Markers (n)", "Instances (n)", each with its own "+"; the leg's Inspector
  lists its tasks with "Add task" (click = select the task).
- [x] **D32. Remove "ramp"** from the leg target (Inspector, schema, model).
- [x] **D33. Four status states.** ✔ green = all required data is there, no problems;
  ○ grey = information still needed (new check level "info": grey in the problems list,
  its own count badge, never blocks, never a warning); ⚠ warning; ✖ error.
  Required data: mission info = a title; start = a position; briefer = text;
  message = text; leg = at least one task, and a target task when something needs its
  position. Variables, GPS options and scoring are optional (✔ when empty and valid).
- [x] **D34. The top items look like buttons**: a frame with a light background, a border
  and a hover effect; the selected one gets the blue selection frame.
- [x] **D35. Top items order** (two columns, by row): Mission info, Start / Briefer,
  Variables / GPS options, Scoring.

### Build 14 test, 2026-12-10 (done in build 15)

- [x] **D36. Hints instead of default values.** Optional fields stay empty (left out of the
  file) and show a grey hint (`InputTextWithHint`). Real defaults only where needed: ids,
  positions captured from the plane, circle radius 50 m, ring 100 m x 12, a ticked offset
  (50 m, 0 deg), a new message's text. New mission: no "Leg 1" title.
- [x] **D37. Suggested leg title**: a fill-in button (magic wand) next to an empty leg title
  ("Leg <n>"); opt-in setting "Suggest a title" for new legs.
- [x] **D38. "Scenery Instances"** (leg and whole mission), cube icon; markers get a flag icon;
  help marks / Inspector lines explain marker (pilot guide, can be hidden) vs scenery.
- [x] **D39. land_hover markers always on**: the "markers" key is gone (schema, model,
  Inspector); the plugin always places a center marker + a ring at the landing radius
  (object "marker", else the first object; later the default random mission pack).
- [x] **D40. A marker at the leg target**: Inspector button "Add a marker at the target"
  (only for a location target task, never twice, needs a 3D object); opt-in setting "Add a
  marker at the target" for new legs / a newly picked target task, once per leg.
- [x] **D41. "Custom success rule"** (was "Own success rule").
- [x] **D42. Top buttons: the selected one keeps its text in place** (blue fill, darker border).
- [x] **D43. The version** in the test app's window title and under the outline.
- [x] **D44. Leg row buttons overlapped the title**: the text stops before the buttons ("...").
- [x] **D45. Problems**: the message first (wrapped), the path in grey under it; click selects.
- [x] **D46. Task rows**: a type icon + the id, a "target" chip on the leg's target task.
- [x] **D47. Inspector**: the leg header shows its title; check boxes line up with the fields.
- [x] **D48. Inspector**: room after the last row (no row hidden behind the positions bar).
- [x] **D49. Problem count badges** have their icons (✖ ⚠ ○).

Done in build 15 (`missionx_20261210_build11_full_fix4.zip`): D36-D49.

### Build 15 test, 2026-12-10 (done in build 16)

- [x] **D50. One height control for placed objects** (scenery instances, single markers):
  "relative to the ground" (default) with "above ground" (empty / 0 = on the ground), or,
  for a point position only, "above sea level". The position's own "on the ground" check
  box is not shown for placed objects (no more two controls for one thing).
- [x] **D51. Message form order**: id, label, label color, text, sound, actions.
- [x] **D52. Empty optional items have no icon** (Variables, GPS options, Scoring, End
  screens); with content: ✔ / ⚠ / ✖.
- [x] **D53. Collapse all / expand all** buttons next to the search box.
- [x] **D54. Hint text is light grey** (never looks like a value).

Done in build 16 (`missionx_20261210_build11_full_fix5.zip`): D50-D54. Not compiled or
tested here (tests only with approval).

### Build 16 test, 2026-12-10 (done in build 17)

- [x] **D55. One height band per area**: a "height band" choice (none / above ground /
  above sea level) + "from .. to"; the checks give an error when a file has both.
- [x] **D56. Area centers have no height**: "on the ground" / elevation are not shown for an
  area's center or a ring's center (an area is flat; the band does the height).
- [x] **D57. Problems list height: shorter / default / taller** (default = the build 16
  height); two buttons next to "Problems" (remembered: `designer_problems_size`).
- [x] **D58. Converted lengths rounded to 1 decimal** ("164 ft", not "164.041995 ft"); the
  file keeps what was typed.

Done in build 17 (`missionx_20261210_build11_full_fix6.zip`): D55-D58; D57 corrected in
`missionx_20261210_build11_full_fix7.zip`. Not compiled or
tested here (tests only with approval).

### X-Plane test, 2026-12-12

- [x] **X1. Nothing is read from the sim before the world is loaded** (Log.txt: "Sim is not
  yet started - Position is unset"). `sim_interface_cai::is_ready_cai()`: X-Plane is ready
  on the first frame (flight loops only run in a running sim) or on
  XPLM_MSG_SCENERY_LOADED. Until then plane / camera / time / wing span give zeros
  without any XPLM call, placing the plane is refused, the UI check gets no datarefs,
  Test fly and "Start the mission" wait, the Inspector shows "Waiting for X-Plane...".
  (`missionx_20261210_build11_full_fix10.zip`, build 18; not compiled or tested here.)

### Build 20 (agreed 2026-12-15)

- [x] **D59. "On the ground" hides the height band.** Task forms with "on ground" =
  "On the ground": the height band row is hidden and a band set before is cleared in the
  same edit (one undo). Checks: on the ground + a band = error (the row then shows so it
  can be cleared). Also: the "hold" field a little wider, hint "0 = at once".
- [x] **D60. Save button in the Inspector.** A disk icon at the top right, the same as the
  outline's Save (Ctrl+S): lit when there are unsaved changes; a mission never saved opens
  "Save as" (in the outline window, opened if needed).
- [x] **D61. ICAO in upper case only.** Every ICAO field (leg target, start, ...) turns
  letters to upper case as you type and takes only letters and digits. A lower-case ICAO
  in a hand-edited file is turned to upper case when it is read.
  (D59-D61: `missionx_20261210_build11_full_fix12.zip`, build 20, on top of step 14a; not
  compiled or tested here.)

### Build 23 (reported 2026-12-16)

- [x] **D62. The minimize button covers buttons at the top right.** xp_window draws the
  minimize button at the top right of the content, and the panel's first row starts on the
  same line: the outline's Windows button (and the Inspector's Save button from D60) sit
  under it. Fix: the window tells the panel how much room the button takes
  (`ui_top_right_reserve_cai()`, 0 in the test app, in VR and popped out); the outline's
  Settings / Windows buttons and the Inspector's Save button move left by that much.
  (build 23, `missionx_20261216_build23_settings_map_cues.zip`)

### Build 24 (2026-12-16)

- [x] **D63. "own target" is now "target: <task>"** in every "at" / "center" choice: this
  leg's target task's id, cut at 16 characters ("target (not set yet)" without one);
  "a leg's target" is now "another leg's target". Labels only: the file does not change.

### Build 24 fix3 (2026-12-16)

- [x] **D64. The UI check window does not open by itself at the next start.** It is a
  developer tool: opened from the menu or the command only, whatever its state was when
  X-Plane closed.

- [x] **O2 fix4. Crash when the preview picture was drawn in X-Plane.** Our ImgWindow
  draws through X-Plane's Panel Graphics API (XPLMDrawCalls), where an ImTextureID must
  be a Panel Graphics texture handle; the preview gave it a GL texture number, and
  X-Plane crashed validating it. The plugin now makes the preview textures with
  ImgWindow::CreateTexture / DeleteTexture (a new texture per picture; the old one is
  destroyed by ImgWindow a few frames later). The test app keeps plain OpenGL.

- [x] **O1 fix5. ImGui "conflicting ID" warning in the 3D object browser.** A library path
  with a leading "/" or "//" made a folder with an empty name; its tree id ("###") clashed
  with the pack's row. Empty folder names are skipped, and folder ids are "###dir_<name>".

### Build 25 (2026-12-16)

- [x] **O5. 3D object browser: search all packs, expand / collapse all.** The search
  reaches every pack, opened or not: the packs not loaded yet are loaded in the
  background, one at a time ("searching packs: N of M", Stop); the tree keeps its shape
  and hides what does not match; matching packs and folders open, with their match count.
  Every word must appear (case-insensitive), 500 matches at most in all, applied 0.3 s
  after the last key; ✕ clears and brings back the tree as it was. Library packs are now
  read on a worker thread too. Expand all / Collapse all (the loaded packs). Tested here:
  the browser tests (10 cases). `missionx_20261216_build25_browser_search.zip`.

### Build 25 fix1 (2026-12-16)

- [x] **D65. Smoother preview, less load on X-Plane while turning.** X-Plane makes (and
  later destroys) a texture for every picture, so a picture per frame cost FPS. While
  dragging / zooming: at most k_preview_drag_fps (30) pictures a second, at half size
  (k_preview_drag_scale), scaled up in the pane; one full-size picture once the mouse
  rests k_preview_settle_sec (0.15 s). Only a double-click's answer changes the view
  (other answers no longer pull the view back). Trace: the upload time per picture.
- [x] **D66. Dividers in the outline's toolbar:** files | edit | test fly | settings and
  windows (ui_toolbar_divider_cai).

### Build 25 fix2 (2026-12-16)

- [x] **D67. Trace is hard to miss:** a red "TRACE" chip in the 3D object preview (trace on
  for 3D objects), a red "trace on" chip beside the version line (any category), a red
  line under the log level in Settings.
- [x] **D68. Hold the preview buttons:** ◀ ▶ turn 90°/s and + − zoom 2x/s while held
  (after 0.25 s), on the smooth drag path; a click still makes one step.

### Build 26 (2026-12-16)

- [x] **D69. Settings is a page, not a window.** The Designer's ⚙ is a toggle (lit while on)
  and the Missions window's Settings button opens the same page in place ("← Back"). The
  separate Settings window is gone. In the narrow outline the map cue options are stacked
  (a Designer section, then a Pilot section); wide, a table. Designer options need the
  Designer feature, Pilot map cues the Pro map cues feature.
- [x] **D70. The Designer starts on a start page.** Nothing opens by itself: a short
  explanation, New mission / Open..., and Recent missions (the last 5 that still exist:
  title, folder, date; the one open when X-Plane closed is marked "last open"). Until a
  mission is open: no tree, the Inspector says "No mission open", the browser's Use / Add,
  Save, Save as, Undo, Redo, Reload, Test fly and the keyboard shortcuts are off, and no
  map cues are drawn. "Close mission" (at the right of the version line) goes back to it,
  asking to save changes first. Tested here: recent_missions_cai (test_edit_ops, 10 cases).

### Build 26 fix1 (2026-12-17)

- [x] **D66 fix1. Toolbar dividers easier to see, and the row fits again:** 2 px lines in
  the text colour at half strength; a divider takes the place of the normal gap between
  buttons, so the Windows button no longer runs under the minimize button.

### Later (needs the database)

- [x] **L1. "Find the airport"** (done earlier: the search button beside the Start's and the leg's ICAO, `ui_icao_finder_cai`; confirmed in build 69) next to the leg's ICAO (and the start's): fills the ICAO
  from the position.

## User screens / Mission window

(none yet)

## Engine / 3D objects / sound

### Step 14a: 3D object browser (2026-12-15)

- [x] **O1. 3D object browser window** ("3D object browser", from the Inspector's
  search button next to a 3D object's file, or the outline's Windows list).
  Packs: X-Plane's own libraries ("X-Plane: <folder>", only those with a library.txt),
  then Custom Scenery in scenery_packs.ini order ("(disabled)" shown, dimmed), then
  folders the .ini does not list. A pack with a library shows its exported .obj virtual
  names as a folder tree (EXPORT, EXPORT_EXTEND, EXPORT_RATIO, EXPORT_BACKUP; .agp and
  .fac are left out). A pack without one is marked "(no library: physical files)"; opening
  it searches its .obj files on a worker thread (count + Cancel), cached in
  `<plugin>/cache/objects.json` until the folder changes. Packs with no objects are
  hidden unless "empty packs" is ticked. The search box filters the opened packs (300
  results at most). "Use for the selected 3D object" / "Add as a new 3D object" (double
  click does the same). A virtual name is written as is; a physical file relative to the
  mission folder (full path when the mission is not saved: a warning says to save first).
  Test app: X-Plane's folder from the MX_XPLANE_ROOT environment variable, or typed in
  the window. (`missionx_20261215_step14a_build19_object_browser.zip`, build 19; not
  compiled or tested here.)
- [x] **O2. 3D object preview, untextured** (step 14b-1, build 24,
  `missionx_20261216_step14b1_build24_object_preview.zip`; not compiled or tested here).
  A "Preview" section at the bottom of the Inspector (about a third; open / closed is the
  setting `designer_preview_open`, default open) for a selected 3D object, scenery
  instance or marker, and the same pane at the bottom of the 3D object browser. One
  worker thread (core/objects/preview_service) finds the file (X-Plane's library lookup
  on the main thread in the plugin; library.txt of MX_XPLANE_ROOT in the test app; then
  <mission>/obj/, <mission>/), reads the OBJ8 (obj8_reader: first LOD, rest pose), keeps
  the last 8, and draws the picture on the CPU (soft_render: flat shading, depth
  buffer); the main thread only uploads it (ui/common/gl_texture, OpenGL 1.1; X-Plane's
  texture calls in the plugin). Drag turns, the wheel and + / − zoom (0.2x .. 20x),
  double-click zooms in on the point clicked, ◀ ▶ turn, Reset. Shows width x length x
  height, triangles, LOD / animation notes.
- [x] **O2 fix1 (build 24, `..._step14b1_build24_object_preview_fix1.zip`):** trace
  logging (level "trace" + categories, Settings > General), the preview's steps traced
  ("3D objects"), the pane shows "loading: <step> (N s)" and, past 10 s, that the worker
  did not answer. The OBJ8 reader reads the whole file and parses numbers in place
  (core/util/number_parse: locale-free, no std::from_chars), accepts a UTF-8 BOM and a
  copyright after 800 (as WED does). Animation stays as written (a later step). Tested
  here: the preview tests (8 cases) and a headless run of the pane with a cube and a
  60 000-triangle object: the picture comes in the first frames.
- [x] **O2 fix2:** the pane compared the caller's file ("" in the Inspector) with the path
  X-Plane's library lookup found, saw a new object every frame, asked again and dropped
  every answer (the trace showed #4589 requests in 40 s). It now compares with what the
  caller gave. Checked here with a headless run that uses the lookup: 1 request.
- [ ] **O4. Animation in the preview** (later): ANIM_trans / ANIM_rotate at a chosen value.
- [ ] **O3. Textures in the preview** (step 14b-2: PNG via stb_image, DDS DXT1/3/5).

### Step 15: 2D map cues (2026-12-15)

- [x] **M1. The mission on X-Plane's map** (a "Mission-X" layer, XPLMMap). Designer
  context (the Designer shown, or Test fly): on by default (`map_cues_designer`,
  k_default_map_cues_designer = true): every leg (the selected leg bright, the others
  dimmed and without labels), task areas, land / hover rings, markers, trigger areas,
  instances, the start and the route. A normal flight with Pro: off by default, opt-in
  (`map_cues_flight`, k_default_map_cues_flight = false): the active leg's target, task
  areas, land / hover rings, markers, and the route through the legs the pilot can see.
  Done tasks turn green. Command `missionx_v4/toggle_map_cues` (also in the plugin menu)
  flips the setting of the current context and saves it; also on the Settings page and
  the Designer's settings popup. Pilots without Pro get no layer. Test app: "Map cues
  (test)" window draws the same shapes. (`missionx_20261215_step15_build21_map_cues.zip`,
  build 21; not compiled or tested here.)
- [x] **M2. Brighter map colours**: bright blue / red / purple
  / green / orange / black, wider lines with a thin dark (VFR) or light (IFR) edge so
  they pop; fewer labels (targets and tasks only) so they do not overlap; layer name
  "Mission-X v4" (not to be mixed up with v3's layer).
- [x] **E1. 3D object visibility.** `show_distance_m` on a 3D object (its instances and
  markers) and on an instance (wins); default k_default_show_distance_m = 10 nm, allowed
  100 m .. 50 nm (checks + schema; Inspector "show within", typed in nm). The scene checks
  the ranges twice a second; out of range (+5%) = no instance and no probe. Above ground =
  probe (from 10000 m down; the old probe from sea level missed under high ground like
  Amman) then add, each time an item is shown; a miss waits, a problem after 20 s.
  XPLM_MSG_SCENERY_LOADED: the visible items probe again and move; creates and refreshes
  are at most 30 per frame. Mission window: "3D: 4 shown, 6 far away, 1 waiting for
  ground". M2 + E1: `missionx_20261215_build22_objects_map_colours.zip`, build 22; not
  compiled or tested here.

## Build warnings

- [x] **W1. MSVC C4244 in dataref.cpp** (`set_numbers_cai`): a float array was built
  straight from a double vector. Each value is now cast to float. Build 28.

## Database

- [x] **DB1a. X-Plane data tables (build 27).** New `src/core/db/`: a SQLite wrapper
  (`sqlite_db`, with v3's `mx_calc_distance` / `mx_bearing` SQL functions), block-wise
  readers for apt.dat (XP11 + XP12 rows, as v3's OptimizeAptDat: 1/16/17, 100/101, 102,
  1300+1301, 15, 1302, 1050..1056, 130 boundary) and earth_nav.dat (2, 3, 4, 5, 12, 13,
  14, 15), the xp_ schema (`xp_airports`, `xp_runways`, `xp_helipads`, `xp_ramps`,
  `xp_ap_meta`, `xp_ap_freq`, `xp_navaids`, two R-trees, `ramps_vu`, `mx_meta`) and the
  writer. v3's later SQL fixes are done per airport before its insert: datum position,
  icao_code, duplicates (same ICAO < 2.4 nm or same whole degree; the higher pack wins).
  airports_vu's columns are stored (runways by surface incl. XP12 surface codes 20..38 /
  50..57, ramps by kind, helipads, oil rig, largest ramp width code) plus `rank` 0..5.
  New trace category "Database". Tested here: test_db (8 cases, 145 checks); a 215 MB
  synthetic apt.dat (40 000 airports, 800 000 ramps) built in 2.3 s + 0.4 s indexes.
  Not yet used by the plugin (DB1b: worker, paths, change check, Settings).
- [x] **DB1b. The database is built and kept up to date (build 28).** File
  `<plugin folder>/db/missionx.db` (WAL journal). At plugin start a worker thread
  (`xp_db_service`) compares a fingerprint (schema version, X-Plane 11/12 from
  XPLMGetVersions, path + size + date of every apt.dat and earth_nav.dat) with the one in
  mx_meta: the same = nothing is read. Otherwise it builds into `missionx.db.building`,
  then in one transaction drops and refills only the xp_ tables of the real file
  (ATTACH; stats_/saves_ tables are never touched; a failed build keeps the old data).
  Sources (`xp_sources`, as v3): enabled SCENERY_PACK lines of scenery_packs.ini, top
  first; XP12 `*GLOBAL_AIRPORTS*` = Global Scenery/Global Airports (added last when the line
  is missing); XP11 Resources/default scenery/default apt dat, last. A pack whose apt.dat
  cannot be read is logged and skipped. Plugin stop: the build stops at once and the
  thread is joined. Live counters: airports, duplicates skipped, ILS/LOC, navaids, file
  n of m and its pack, seconds. Settings has a new **Database** tab (status, progress bar,
  counts, build date, Rebuild); the Missions window shows one line while it builds or
  when it failed. The log has read / write / earth_nav.dat / index / save times (trace
  "Database": one line per pack). apt.dat rows we do not use (taxiways, pavement,
  signs, ATC: most of the file) are skipped before they are split into words. Test app:
  with MX_XPLANE_ROOT set, it builds `missionx_test_db/missionx.db` (to time it outside
  X-Plane). Tested here: test_db (12 cases, 186 checks: sources order, fingerprint,
  build / up to date / Rebuild, a stats_ table kept, an empty X-Plane fails safely). The
  215 MB synthetic apt.dat: read 0.7 s, write 1.5 s, indexes 0.4 s.
- [x] **DB2. Queries for the finders and the map (build 29).** New `xp_queries`
  (read-only, each thread its own reader; works during a Rebuild): airports min..max nm
  from a point, nearest first (R-tree box, then exact mx_calc_distance; a box over the
  date line is two boxes), a random one of those, by ICAO (the nearest when an ICAO is
  used twice), airports in a map box above a rank (highest rank first, at most 2000),
  runways, ramps per plane category (ramps_vu; helipads for helos), ILS/LOC of an
  airport. Plane categories (helos, props, prop_floats, turboprops, jets, airliner,
  heavy_airliner; v3 ga_floats / heavy read too) with named runway/ramp needs
  (k_need_*). Schema 2: new columns rw_land_max_m, rw_hard_max_m, so the first start
  rebuilds once (about 5 s). Settings > Database: the file path wraps, with a "Copy path"
  button. Tested here: test_db 17 cases, 262 checks.
- [x] **DB3. v3's mx_ SQL functions (build 30).** New `sql_functions` (registered on
  every connection, same names / arguments / text formats as v3's extension-functions.h):
  mx_calc_distance (4 or 5 args), mx_bearing, mx_get_center_between_2_points,
  mx_get_point_based_on_bearing_and_length_in_meters, mx_is_plane_in_rw_area (7 or 8),
  mx_get_shortest_distance_to_rw_vector, mx_is_plane_in_airport_boundary, and the OSM v2
  way functions mx_way_node_in_range, mx_way_pick_node (new optional 7th argument: a
  seed, for repeatable missions), mx_parse_geom (1 or 2). Changes from v3: distance is
  haversine (v3's acos form gave NULL for the same point twice), bearing keeps decimals
  (v3: whole degrees), the centre is the true great-circle middle (v3 rounded the
  distance to whole nm first), the runway checks use one flat frame at the runway end,
  distance-to-centre-line returns -1 before / past the runway ends. SQLite is built with
  SQLITE_ENABLE_MATH_FUNCTIONS (radians, acos, ... as v3 relied on). Not ported: the
  generic extras (atn2, sign, square, cot, cosh, coth, difference, string padding,
  stdev / median aggregates); ask if a query needs one. Tested: test_db 20 cases, 350 checks.
- [x] **DB4 / M1a-2. Database version 3 and the rest of M1a-2 (build 35).** `xp_packs`
  (pack_id, name, is_custom, priority) and `xp_airports.pack_id` instead of the pack text;
  `airports_vu` is back as a view (the airport + pack name + pack priority). Schema 3:
  one automatic rebuild at the first start. SQL aggregates median, stdev, variance
  (sample, as v3). Assets: fonts and the schema are read from assets/fonts and
  assets/schema (core/util/assets: asset_path_cai, the old place still works with a
  warning); CMake copies them there (build, install, deploy). The Designer start page
  shows the airport database line. Not run here (tests waiting for approval).
- [x] **DB5. Countries normalized (build 36).** `xp_countries` (country_id, name) and
  `xp_airports.country_id`; `airports_vu` gives `country` as text. Schema 4: one rebuild.
  region_code stays a column. Not run here (tests waiting for approval).

## World map

- [x] **M1a-1. World map: converter, data, the shared view, the Designer Map window (build 31).**
  `tools/world_convert` (missionx_world_convert <natural_earth_vector.gpkg> <world.bin>)
  reads the Natural Earth GeoPackage (tables found by name in gpkg_contents; geometry =
  GeoPackage header + WKB, Z/M ignored), simplifies the lines per level (Douglas-Peucker
  0.02 / 0.005 / 0.0008 deg) and writes `assets/world/world.bin` (coastline, country
  borders, lakes at 1:110m / 1:50m / 1:10m). `core/map/world_data` reads it on a worker
  thread. `ui/common/world_map_view` (shared: Designer now, pilot screens later): pan by
  drag, wheel zoom at the mouse, double-click zoom in, + / - / World buttons, a grid, the
  position under the mouse; 1:110m below 12 px/deg, 1:50m below 150, then 1:10m; only lines
  in view; points closer than 1.5 px skipped; at most 20 000 points a frame (X-Plane's
  16-bit vertex limit per window), "(detail limited)" when reached. New Designer **Map**
  window (Windows list; hidden with the Designer). The deploy step copies
  assets/world/world.bin when it exists. Land is not filled yet (ocean colour + coast
  lines). Tested: test_world 4 cases (blob reading incl. Z and multi parts, simplification,
  a made GeoPackage -> world.bin -> back, damaged files, the loader); a headless frame test
  with a synthetic world: 0.03 - 0.3 ms a frame, under 10 000 vertices.
- [x] **M1a-1 fix (build 32).** The map squeezed when dragged up or down: east-west was
  scaled by cos(centre latitude) at every zoom. Now plain lat/lon below 12 px/deg, the
  local scale (at most 60 deg) only when zoomed in, and the view stops at the poles.
- [x] **Map on the Designer (build 32).** Toolbar Map button (toggle); the Windows button
  looks like a menu (bars + caret). A leg's Map icon (selected leg row, and next to the
  target position in the Inspector) opens the Map and centres on the leg's target. On the
  map: the mission's 2D map cues, always on in this window: route, task areas, a big
  star at each leg's mandatory target (bright for the selected leg), small stars at task
  centres, the start as a plane, markers / instances as dots.
- [x] **D71. Toolbar right group (build 34).** Icon buttons with two glyphs (the ☰▾
  Windows menu) are as wide as their glyphs (ui_icon_button_width_cai); the right group
  (settings, map, windows) is measured, so it no longer crowds the minimize corner.
- [x] **D72. Inspector scrollbar over minimize (build 34).** The form leaves the minimize
  corner's width free, so its scrollbar stops left of the button.
- [x] **D73. "on ground" moved into Area (build 34).** Location tasks and triggers: the
  choice is in the Area section, right above the height band; the height band shows only
  for "In the air" (or while one is still set); choosing Any or On the ground clears it in
  the same edit (one undo brings both back).
- [x] **D74. Designer toolbar room (build 35).** Redo and Reload moved into a small ▾ menu
  next to Undo (Ctrl+Y / Ctrl+Shift+Z still redo).
- [x] **D75. Inspector top bar (build 35).** The item's kind / id and Save are a fixed bar
  above the form; the form (and its scrollbar) starts below it, so the scrollbar no
  longer splits the bar or touches the minimize button. The item's problems stay at the
  top of the form.
- [x] **D76. Build 36 Designer polish.** Save as popup wraps to the window it opens from
  (text, path, folder list). Location task page: "Add a marker at this task" / "Move the
  leg's marker here" (only its place changes: object and height stay) / "The marker is at
  this task". Disabled icon buttons at 30% (k_disabled_icon_alpha). The offset's bearing /
  distance / wing span sit in a light box (ui_group_box_*). Height band order: above sea
  level, above ground, none; "In the air" presets above sea level (0 - 1000 ft). Recent
  missions on the start page: a trash button on the pointed row removes it from the list
  (not the file). Every tooltip wraps to at most ~30 characters and never wider than its
  window (less the scrollbar).
- [x] **M1a-3. The plane on the map (build 36).** Read every frame; a plane symbol along its
  heading, drawn to scale (wing span) when zoomed in close. Tool-row toggles: show the plane,
  follow it (settings map_show_plane / map_follow_plane).

## Mission packs

- [x] **P1. Pack layout (build 32).** `<pack>/mission/<pack>.json`; every relative path in
  a mission starts at the PACK folder (folders_for_file_cai lifts mission/ to the pack),
  so `../random/obj/land_hover01.obj` works from any pack. Save as writes the new layout.
  The Open list: one row per mission file, with a note for an old layout
  (`<pack>/mission.json`, still opens), a file not named after its folder, or several
  files in mission/ (pick the one to keep). The random pack lists all random*.json.
  Opening a mission with a layout remark says so in the status line. (Renaming / picking
  the active file from a popup: later.)
- [x] **P2. The random pack is required (build 32).** Shipped unpacked in
  `assets/random_pack/` (copied next to the plugin on build, install, deploy) and copied to
  `<missions folder>/random/` at plugin start when missing, or refreshed when its
  pack_version.txt is higher (copied last). random/mission/ is never touched.
- [x] **P3. Default marker (build 32).** A new marker, or a new land / hover task, adds
  the object `{ "id": "marker", "file": "../random/obj/land_hover01.obj" }` when the
  mission has none (v3's marker). Before, the mission's first object was used (the balloon).
  Tested: test_pack_layout 4 cases; all 106 test cases pass.
- [x] **P2b. The random pack ships as a zip (build 33).** `assets/random_pack.zip`
  (copied next to the plugin on build, install, deploy) replaces the unpacked folder of
  build 32. No versions (the pack may be updated by other means, e.g. Skunkcrafts): when a
  key part is missing (random/, random/obj/land_hover01.obj, random/mission/), the zip is
  unpacked on a worker thread and only MISSING files are added; existing files are never
  overwritten; mission/ in the zip is skipped. Checked at plugin start, when the missions
  folder setting changes, and before a mission is opened in the Designer, test-flown or
  flown. The zip may hold the files at its top or inside one random/ folder.
  New `core/util/zip_reader` (our own, on zlib already linked through curl on all three
  platforms): stored + deflate, CRC-32 checked, written to a temp name then renamed;
  unsafe names ("..", absolute, drive letters, "\") refused; other methods / zip64 /
  encrypted entries give a clear error. Tested: zip reader + unpack cases; 107 test cases pass.

## Open questions from earlier builds (still to confirm in X-Plane)

- [x] **M3. Map cue options** (build 23, `missionx_20261216_build23_settings_map_cues.zip`; not compiled or tested here): no route line by
  default; a "Map cues" section in a shared Settings window, one column for the Designer
  and one for the pilot (targets, mandatory / optional task areas, land-hover rings,
  markers, 3D instances, trigger areas (Designer only), lines from the plane to the tasks
  that can be done now, route between legs); line width setting, default 2 px (edge
  +1 px each side). Settings keys `map_cue_show.designer` / `.pilot`; defaults
  k_default_map_cue_designer / k_default_map_cue_pilot. The old Settings page of the
  Missions window and the Designer's ⚙ popup moved into the Settings window.
- [ ] Q1. Minimize-to-header behaviour of the windows.
- [x] Q2. Clipboard copy on Linux (wl-copy / xclip / xsel): works (build 11 test).
- [ ] Q3. Wing span from `sim/aircraft/view/acf_size_x` (C172 should be about 11 m).
- [ ] Q4. Larger text (+2 px) visible after a proper deploy.

- **D77 (build 36 fix1):** crash (ImGui assert in `EndChild`) on the Designer start page: the recent-missions trash button moved the cursor back without a following item. A `Dummy` is now submitted after the move.

## Build 37
- **D78:** the trash button on the recent missions did nothing. ImGui gave the click to the row under it. The trash area is now part of the row (one item, hit-tested by hand).
- **D79:** the first save showed two Save buttons. The Save as popup's button now says what it does ("Create folder and save", "Save into this folder", "Replace the mission"), and the status bar hides Save / Discard while a popup is open.
- **M1a-4:** the map: the plane is bright orange-red; toggles for the mission markers and their labels (settings `map_show_markers`, `map_show_labels`); coordinates with 8 decimals, signed (`k_map_coord_decimals`); hold the mouse 1.5 s without moving to copy "lat, lon" (`k_map_long_press_s`), "Copied" in yellow for 5 s (`k_map_copied_note_s`). Works with the VR laser (mouse down / up). A pan now starts after 6 px (`k_map_long_press_move_px`).
- **DB6:** `xp_queries_cai::airport_at_cai()`: the airport a point is at (inside its boundary, else on a runway, else within `k_default_airport_find_radius_m` of a heliport / seaplane base). The Start form's ICAO label is a button that uses it with the plane's position.

## Build 38
- **M1b:** airports on the world map (`ui/common/airport_layer`). Chart-style symbols by `rank` (5 large circle with ring ... 1 small hollow circle; heliports H, seaplane bases anchor, oil rigs square); blue = ILS / LOC, magenta = none. Smaller ranks appear as the map zooms in (`k_airport_min_rank_ppd`); ICAO labels when there is room (`k_airport_label_ppd`, overlapping labels skipped, at most 150). Hover: "ICAO - name · country · length · ILS". The box is read only when the view leaves the last box read (read 50% larger). At most 30,000 vertices a frame.
- Map tool row: airports toggle, a ▾ menu (strips, heliports), and an ICAO / name search (Enter = first result) that zooms to the airport and pulses it for 5 s. The labels toggle now covers airport labels too and is no longer tied to the markers toggle.
- DB queries: `airport_row` has `has_ils`, `country`, `rw_hard_max_m`; new `airports_search_cai()`; `xp_queries_cai::close_cai()`.
- Settings: `map_show_airports`, `map_show_strips`, `map_show_heliports`.

## Build 39
- **DB7:** the database file is now `db/xp_airports.db` (X-Plane data only, as in v3). The old `db/missionx.db` (and its -wal / -shm) is removed on the first start; the new file is built once (~6 s). Stats will go to `stats_{name}.db` later.
- **TA1:** the test app uses a plugin-like folder, `<test app folder>/missionx_v4/`, filled by CMake after each build from the repository's `assets/` (plus the schema and fonts). It reads the schema, fonts and `world.bin` from there (the repository's copy if missing), and builds `db/xp_airports.db` there.
- **TA2:** the Settings > Database tab of the test app starts with "Test app folders": the X-Plane folder (shows X-Plane 11 / 12) and the plugin folder (empty = default). "Apply and save" writes `missionx_test_paths.json` next to the executable and opens the database again. `MX_XPLANE_ROOT` still wins when set. Not shown in X-Plane (`settings_panel_cai::ui_database_extra`).
- **M1a-5:** the map stops following the plane when it is moved by hand (a pan) or the World button is pressed (`world_map_view_cai::on_user_moved`). Zooming keeps following.
- **TA1 fix1:** the test app's own folder (tools/) is the plugin root: `tools/assets/`, `tools/db/xp_airports.db` (was `tools/missionx_v4/...`).

## Build 40
- **M1b-2:** a click on an airport opens a panel on the map's right side: ICAO and name, country, elevation, type, custom / global scenery, distance and bearing from the plane; runways with their ILS; frequencies; every start position (ramps, helipads, runway ends). Esc, ✕ or a click on empty map closes it.
  - **Set as start:** the suggested position (a ramp that fits the mission's plane type, else the start of the longest runway). Any ramp or runway end can be used from the list (✓ fits, ! may not fit: the designer's choice). Fills lat, lon, heading, ICAO, name, on the ground. Undo works.
  - **Set as target:** moves the selected leg's target task to the airport (only its position: a circle's centre, a polygon is shifted, a land / hover task's "at"); fills the target's ICAO and, if empty, its name (`ops::set_leg_target_position_cai`).
  - **Copy ICAO.**
- **Runways:** from `k_runway_ppd` (300 px / degree) the runways are drawn at their real length, width and heading (hard dark, soft green, water blue), with a centre line and their numbers at each end; they replace the airport's symbol. Runway numbers are written level, not turned.
- **Pick on map:** every lat, lon field (start, positions, area points) has a 📍 button; the Map window opens with "Click the position on the map (Esc to cancel)" and crosshairs; the click fills the field (8 decimals), one undo step.
- `world_map_view_cai::on_click` (a short click without a pan). Queries: `runways_in_box_cai()`, `freqs_cai()`; `runway_row::airport_id`. New `core/map/airport_start` (start positions, `ramp_fits_cai`).
- **Test app clipboard (Wayland):** the test app uses GLFW's clipboard (`use_backend_clipboard_cai`). The plugin is unchanged; on Wayland install `wl-clipboard` for X-Plane.
- **D80 (build 40 fix1):** the old-file cleanup from build 39 could delete the -wal / -shm of a database that is itself named missionx.db (the tests use that name), so a reader saw an empty database after a Rebuild. The cleanup now never runs when the database in use has the old name. In X-Plane (xp_airports.db) it did no harm. Also `xp_queries_cai::last_error_cai()`.

## Build 41
- **Colors:** new `ui/common/colors.hpp` (`mx::ui::color`), v3's named colors (`color::darkorange`, `color::mx_bluish`, ...) plus v4's map colors (`mx_map_ocean`, `mx_chart_blue`, `mx_runway_hard`, `mx_plane`, `mx_ramp_fits`, reserved `mx_proc_sid / _star / _approach / _missed` for procedures). `color::u32_cai(c, alpha)` for draw lists. The map files (`world_map_view`, `airport_layer`, `map_panel`) use names now; widgets / object preview / map cues panel still have a few numbers (later).
- **Airport targets** (`⚑ Set as target ▾` in the airport panel, each choice says what it means):
  - **Land at the airport:** the target area is the airport boundary, else the runways as one polygon (convex hull) with a 30 m grace (`k_default_runway_grace_m`); on the ground. No boundary and no runway: a 1,000 m circle at the datum.
  - **Park at a ramp:** a 30 m circle (`k_default_park_radius_m`), on the ground. The ramp: random for the plane type, as in v3: its size first, then bigger ramps for a small plane (props -> turboprops -> jets -> airliner -> heavy), smaller for a big one (heavy -> airliner -> jets, stops at jets). Helicopters: helipads, then GA / turboprop ramps at least 150 m from airline gates. No ramp: the centre of the longest runway (60 m).
  - A land / hover target task keeps its kind: "at" moves to the centre and the landing radius covers the area. A location task gets the polygon / circle and "on the ground". (`ops::set_leg_target_area_cai`, `mx::map::pick_ramp_cai`, `land_area_cai`.)
  - The status line says exactly what was set (ramp, coordinates, radius).
- **Airport panel:** the datum's coordinates with a copy button; each start position row shows it on the map when clicked; a ⚑ button per ramp (park here); "🎲 Random start ramp".
- **Map:** airport boundaries from 3,000 px/deg; ramps from 15,000 px/deg (about 5 km across) as wedges along their heading (blue = suits the plane type, grey = may not; helipads "H"); a click on a ramp: Start here / Park here / Copy position.
- Queries: `ramps_in_box_cai()`, `boundary_cai()`, `boundaries_in_box_cai()`; `ramp_row::airport_id`.

## Build 42
- **Plane type:** Mission info > plane type is a list now (helicopter, props, props on floats, turboprops, jets, airliner, heavy airliner; v3's ga_floats / heavy read too; other text shown as "unknown" and kept). New Settings > General > "Force plane type" (Auto = the plane in X-Plane). The map uses: Mission info, else the forced type, else the plane in X-Plane (`sim_interface_cai::plane_type_guess_cai`: X-Plane 12 helicopter / seaplane / airliner metadata, engine type, max weight), else **props first** (D81: an unknown type used to accept any ramp, so a Cessna got a jet gate). The airport panel says which type it uses and where it came from.
- **Ramps:** the ramp picked in the list, on the map or by "Random ramp" gets a thick orange ring and its name; the selected leg's target shows a flag; ramps that do not suit the plane are lighter. Ramp symbols grow with the zoom (8 to 24 px) and show their names from 60,000 px/deg. The map zooms in to 200,000 px/deg (about 0.5 m a pixel).
- **"🎲 Random ramp ▾"** (was "Random start ramp"): picks a ramp, marks it, then Start here / Park here / Another one. The list is "Ramps and runway ends".
- **Map icons on items:** tasks, markers, instances and triggers in the outline get the map icon (when they have a position; "target", task, leg target and trigger references are followed); every lat, lon field in the Inspector has a "show on the map" icon. `designer_session_cai::show_point_on_map`, `ops::item_position_cai`.
- **METAR** at the top of the airport panel: X-Plane live weather (`XPLMGetMETARForAirport`, XPLM400), with its source and age, and a refresh button. The internet lookup (aviationweather.gov through one shared HTTP function) is for later.
- **D82 (build 42 fix1):** ramp headings from apt.dat can be negative (-7°): now read as 0..360 (353°). The outline's map icon is shown on every row that has a position, not only on the selected row.
- **D83 (build 42 fix2):** the outline rows overlapped: on a row that is not selected, the map icon (fix1) ended with SameLine, so the next row was drawn on the same line. SameLine is only used when more buttons follow.
- **D84 (build 42 fix3):** in the outline, a click on a row's map icon (or + / arrows / trash) first selected the row and opened the Inspector; only the second click worked. The row is now selected only when the click is not on one of its buttons.
- **D85 (build 42 fix4):** "Random ramp" is a split button: the button picks a ramp at once (marks it and moves the map to it); the ▾ next to it opens Start here / Park here / Another one for that ramp. Before, one button did both, and its menu needed a second click.
- **TA3 (build 42 fix5):** the test app unpacks the random pack like the plugin: `<plugin folder>/assets/random_pack.zip` (else the repository's `assets/random_pack.zip`) into `<missions folder>/random` when a key part is missing, never overwriting. Missions folder: the setting, else the repository's `examples/`. Also before a mission is opened or test-flown, and when the missions folder changes.

## Build 43
- **Ramps follow the selected node:** in the airport panel each ramp / runway-end row has ✈ (start here: the mission's start position) and ➤ (use it for the node selected in the outline; its tooltip says what that does). 🎲 Random ramp picks a ramp and uses it at once the same way; its ▾ offers Start here / Copy position. A ramp clicked on the map: Start here / the same action / Copy position. One undo step each; the Inspector shows the new position.
  - Start: lat, lon, heading, ICAO, name, on the ground.
  - Leg: its target task parks there (30 m, on the ground), ICAO and name.
  - Task: only its position moves (circle centre, polygon shifted, land / hover "at"); radius, heights and the rest stay.
  - Marker / instance: "at" (an instance also takes the ramp's heading). Trigger: its area's centre.
  - Nothing selected (or Mission info, Briefer, ...): a new leg whose target parks there; the new leg is selected.
  - `ops::move_item_to_cai`, `ops::add_leg_at_cai`.
- **D86 (build 43 fix1):** "Start here" (✈) next to the ramps, in the map's ramp menu and in Random ramp ▾ is shown only at the mission's start airport (the start's ICAO, or a start without ICAO within 3 km, `k_start_airport_radius_m`). At other airports the panel says: "Not the start airport: Set as start at the top makes it one." The ➤ button (the selected node) stays everywhere.

## Build 44
- **Active window frame:** the active Mission-X window gets a 3 px dark-orange frame (`ui_active_window_frame_cai`). Plugin: the window X-Plane has in front (`XPLMIsWindowInFront`), not in VR or popped out. Test app: the focused window. Several open windows no longer look alike.
- **build 44 fix1:** `test_host.hpp` did not include `widgets.hpp` (the test app did not build).
- **D87 (build 44 fix2):** map labels no longer cover each other: one list of label boxes per frame (`world_map_view_cai::claim_label_cai`), filled by importance: the selected ramp's mark, the mission's labels, airport ICAOs, ramp names. A label that would cover a placed one is skipped (the tooltip still names it).
- **D88:** tooltips stay inside their window (moved left / up at the right / bottom edge). The Random ramp tooltip lost its hand-made line breaks; "Not the start airport" wraps.
- **W2 (for build 45):** removed the unused `rect_overlap_cai` in `airport_layer.cpp` (GCC -Wunused-function, after fix2).

## Build 45
- **Ramp -> airport:** a click on a ramp opens (or switches) its airport panel too, keeps the ramp marked and scrolls its row into view; the ramp menu's first line is the airport ("ℹ KCLT - ... ›"), which opens its panel. A click on the selected leg's target mark near an airport (5 km) opens that airport.
- **Map toolbar:** new 🎯 "Focus on the node selected in the outline" (start, leg target, task, marker, instance, trigger; disabled without a position). The buttons are grouped with thin vertical lines (`ui_toolbar_separator_cai`): zoom / world | plane / follow | focus | markers / labels | airports | search.
- W2: the unused `rect_overlap_cai` removed.
- **build 45 fix1:**
  - no active-window frame in the plugin (X-Plane draws its own decoration); the test app keeps it.
  - popups, menus and tooltips are darker than the window (`theme::k_popup_window_bg`).
  - a click on a ramp no longer opens the airport panel (more map stays visible); the ramp menu's first line opens it.
  - Settings > Plane type shows what the plugin read from the plane ("The plane in X-Plane: Jets (used)"); the log writes it when a plane loads.
  - outline rows: the buttons end inside the highlighted row (the real width of the wide map icon is used) and the pencil hint is counted, so the text and icons no longer overlap.

## Build 46 - the outline rows
- **D89:** "…" cut through an icon's UTF-8 bytes ("�"). `ellipsis_middle_cai` cuts only between whole characters and always keeps the leading icons + 10 characters (`k_ellipsis_min_chars`), even if wider; a shortened text shows the whole text in a tooltip.
- **Rows:** `[status] [icon name] [chip icon] … [map] [⋮]`. The "target" chip is a ⚑ (hidden 👁‍🗨, sound 🔊), its word in the tooltip. The map icon on rows with a position; ⋮ on the selected or hovered row (VR: select the row, then ⋮).
- **⋮ / right-click menu:** the whole name, Add…, Move up / down, Duplicate, Show on map, Delete (red, "Del").
- **Drag and drop** inside a list (legs, tasks, triggers); one undo step.
- **Delete key** deletes the selected row while the outline has focus (not while typing). Undo brings it back.
- **Duplicate** for legs, tasks and markers (`ops::duplicate_leg_cai / _task_cai / _marker_cai`): right after the original, new id "land" -> "land_2"; a leg copy's references to itself point to the copy.
- **D90 (build 46 fix1):** X-Plane froze at ramp zoom. Cause: `ramps_in_box_cai` joined the airport R-tree with `ramps_vu`, a UNION ALL view, so SQLite scanned every ramp in the world for every airport in view. Now it reads `xp_ramps` and `xp_helipads` directly through their `icao_id` index. Also, the map's airport box (airports, runways, boundaries, ramps) is read on a worker thread with its own connection; the map keeps drawing what it has until the result arrives (`airport_layer_cai::run_fetch_cai`).
- The ⋮ row menu is at least 16 characters wide.
- **D91 (test run, build 46):** a ramp with no "for planes" whose name says heli ("Old Heli Spot", apt.dat row 15) counted as fitting props and turboprops, so a Cessna could get a heli spot. It now fits helicopters only.
- **build 46 fix3:** the row menu button is a ☰ (as wide as a square icon button, near the map icon) and is on every row that has a menu, not only when hovered or selected.

## Build 47
- **Typed ICAO moves the position (after asking):** in the Inspector, a new ICAO in the Start or in a leg's target, once confirmed (Enter / leaving the field), is looked up. Found and more than 3 km away: a popup asks - leg: 🛬 Land at the airport / 🎲 Park at a ramp / Keep the position; Start: ✈ the suggested ramp or runway / Keep the position. Not found: "Unknown ICAO (kept as text)". One undo step.
- **Airport panel:** the copy button is before the ICAO in the title (the title shortens with "…"); a second line of buttons with **➕ New leg: land here** (after the selected leg, else at the end; target = land at the airport; a heliport: its helipad, 30 m).
- New `ui/designer/airport_targets.hpp` (`land_target_cai`, `park_target_cai`), shared by the map and the Inspector.
- **build 47 fix1:**
  - ICAO popup: "Keep the position" is now **Cancel** and puts the old ICAO back; closing the popup without a choice does the same.
  - **🔍 ICAO finder** next to the Start's and the leg target's ICAO: ICAO or name, nearest first (country, nm); picking one asks to move as a typed ICAO does.
  - **➕ New leg ▾** in the airport panel: 🛬 Land here / 📍 Waypoint (a 2 nm area at any height, not mandatory; the target task is named "waypoint", `ops::make_waypoint_target_cai`) / 📜 None (script based, disabled until scripts exist).
  - A leg with no mandatory task (and no success rule) is a **warning**, not an error: it ends at once, after its scripts / actions.
  - **Markers:** new missions use `marker_five_parts_02.obj` as the target marker ("marker") and `land_hover01.obj` for the rings ("ring_marker"); both are random-pack key parts. Land / hover tasks show a landing ring (24 markers, 36 above 800 m) and a hover ring (4) around the center marker; opt out per task with "Ring markers around the areas" (`"rings": false`, schema updated).
  - Airport panel: a round **⬆ back to top** button once the list is scrolled down more than a screen.
- **build 47 fix2 (test run):** two test expectations updated for fix1: the land_hover scene shows 29 items (center + 24 + 4, was 17), and the random pack test keeps 2 files (the target marker is a key part now).

## Build 48: start row, waypoint task, zoom to flight plan

- **Start ICAO:** the "airport the plane is at" button is now ⌖ (crosshairs); 🔍 stays the finder.
- **Headings: at most 2 decimals**, everywhere: shown and stored in the heading fields, the new mission's start, ramps / start choices, and when saving (`mm::round_heading_cai`, `k_heading_decimals_scale`).
- **The Start is the first row of the flight plan** (the top grid no longer has it): ICAO and name, else its position, else "not set yet". It cannot be dragged, and nothing can be dropped on it, so no leg goes above it. Its ☰ menu: Show on map, Set from the plane (`ops::set_start_from_plane_cai`: ICAO and name stay only within `k_start_same_airport_m` = 3 km).
- **Convert to start** (leg Inspector, next to the position): the Start takes the leg target's position, ICAO and name (heading and cold-and-dark stay), then the leg is deleted. One undo step (`ops::convert_leg_to_start_cai`).
- **Airport panel buttons follow the outline selection:**
  - the Start selected: Set as start;
  - a leg (or a node inside it): Set as target of <leg> ▾, Add waypoint to <leg>;
  - always: New leg ▾ (Land here; Script based: disabled, later).
  - **Add waypoint** adds a task to the leg (`ops::add_waypoint_task_cai`): "waypoint_N", a 2 nm circle at any height, not mandatory; the leg's target does not change. The build 47 "Waypoint" leg is gone from New leg.
  - The country shows without its region code ("United States"); the copy-position and METAR buttons are small icons.
- **Map toolbar: ⤢ zoom to the flight plan** (the start and every leg's target, tasks, markers and instances), and ▾: the whole plan, the Start, or one leg (`ops::flight_plan_points_cai`, `map_panel_cai::fit_points_cai`, `k_fit_margin`, `k_fit_max_ppd`). Turns "follow the plane" off.
- Tests: `test_edit_ops.cpp` "build 48" case (waypoint task, convert to start, start from the plane, zoom points, heading rounding).

## Noted for the next effort (2026-12-20, after build 48)

- N1. Upper-case / lower-case only fields: enforce it in the ImGui widget itself (a shared input callback that changes the letter as it is typed), not after the edit.
- N2. Airport panel, Start selected: "Set as start" and "New leg" on one line when they fit; "Set as start" gets a (?) help marker: "Replaces the current start".
- N3. A waypoint task (not mandatory) must not get the "task has no effect" warning; only the leg-level warning when the leg has no mandatory task at all.

## Build 49: procedures data (CIFP, fixes, navaids, MSA) + N1-N3

- **N1:** id fields (leg / task / variable / mission ids, the New mission "Id") take lower case only, as typed: upper case becomes lower, space and "-" become "_", other characters are not taken (`ui_id_text_field_cai`, `id_char_filter_cai`; the ICAO rule is now `icao_char_filter_cai`). Pasted text gets the same rule.
- **N2:** airport panel: the buttons share a line when they fit (Set as start + New leg); "Set as start" has a (?): "Replaces the current start".
- **N3:** a waypoint task (not mandatory, a location at any height) no longer gets "task has no effect". The leg warning "no mandatory task" stays.
- **Procedures, step 1 of 5 (data only, nothing drawn yet):** new folder `src/core/nav/`.
  - `nav_source`: "custom" = `Custom Data`, "xplane" = `Resources/default data`; setting `nav_data_source` (default "custom"); when the chosen one has no CIFP folder the other is used (`fallback`). The AIRAC cycle from `cycle_info.txt` or the file headers. The data is the user's: read at run time only, never copied.
  - `cifp_reader`: one airport's `CIFP/<ICAO>.dat`: approaches, SIDs, STARs (transitions, every leg field: path and terminator, course, distance / hold time, arc, altitude rules incl. FL and "between", speed, glide path angle, FAF / MAP flags), runways (threshold position, elevation, localizer), PRDAT RNAV levels (LPV, LNAV/VNAV, LNAV). Approach type and runway from the ident.
  - `nav_index`: earth_fix / earth_nav / earth_msa in memory; places a CIFP fix by its section (terminal or en-route waypoint, VOR, NDB, localizer, runway, airport), then by name and region, nearest first.
  - `procedures`: one airport placed (`airport_procedures`: fixes, missing fixes, MSA, navaids a procedure uses) and `procedures_service_cai`: reads on a worker thread (the first airport also reads the fix files, once per source), keeps the last 24 airports.
- Tests: `tests/test_nav.cpp` (made-up airport "XQTS"; no real navigation data in the repository).
- **build 49 fix1:** the version shows the fix: `k_fix` in `core/info.hpp` ("v4.0.0 build 49 fix 1 (...)"); `k_build` had stayed at 47, now 49. From now on every zip bumps them.

## Build 50: procedure leg paths (step 2 of 5)

- New `core/nav/proc_path.hpp/.cpp`: every CIFP leg type becomes a line of points, the way a chart draws it: IF, TF, CF, DF (with its left / right turn), FC, FD, CD, VD, VR, CR, RF (radius arc), AF (DME arc), HM / HA / HF (racetrack hold), PI (procedure turn), and VA, CA, FA, VM, FM, VI, CI as short "open" lines (their end depends on the plane: draw dashed).
  - Each segment knows its leg, its transition, and whether it is open, missed approach (after the MAP) or a hold.
  - `procedure_route_cai()`: the transitions in flying order (SID runway / common / en-route; STAR en-route / common / runway; approach transition + final). `build_route_path_cai()` joins them.
  - A SID runway transition starts at the far end of its runway.
  - Legs with a fix that is not found are listed in `problems` (not drawn).
  - Limits, on purpose: legs meet at the fixes (no fly-by curves); turns use 180 kt (approaches) / 210 kt and 25 degrees bank; open legs are 3 nm.
- Magnetic courses: `sim_interface::magnetic_variation_cai()` (X-Plane: `XPLMGetMagneticVariation`, main thread only; the test app: 0, `m_mag_var_deg`). Not compile-checked here: `xplane_sim.cpp` (no SDK).
- Version: build 50 (fix 0).
- Tests: two "build 50" cases in `tests/test_nav.cpp` (made-up data: ILS with missed approach and hold, RNAV, SID, STAR, DME arc, radius arc, procedure turn, DME leg, radial leg, a missing fix, magnetic variation).

## Build 51: procedures on the map (step 3 of 5)

- **Airport panel > Procedures:** the airport's approaches (by runway; type, RNAV levels such as LPV), SIDs and STARs (their runways), each with a checkbox. A checked one is drawn on the map with all its transitions. Missing fixes are listed (warning). "Hide this airport's procedures".
- **Map:** `ui/common/procedure_layer.hpp/.cpp`.
  - Wide see-through band (`k_proc_band_px` 9, alpha 0.35) with a 2 px line in the middle; colours: approach green, missed approach red, SID violet, STAR teal (new `mx_proc_*` values in `colors.hpp`, chosen to stand out on the light map and away from the airport blue / magenta and the orange plane).
  - Open legs (VA, CA, VM, VI ...) dashed with an arrow.
  - Fixes: triangles; navaids (the SID / STAR / approach ones): VOR hexagon, NDB circle, localizer diamond, with name and frequency from `k_proc_label_ppd`; altitude / speed limits ("3000+", "FL120/8000", "250-kt") from `k_proc_limits_ppd`. Labels share the map's label list; white halo, dark ink.
  - Hover a line: tooltip with the procedure, transition and leg; the line is lit. A click selects it (the plate is build 52) and does not open the airport.
  - SID / STAR parts start where the part before them ends (runway -> common -> en-route).
- **Map tool row:** "Custom 2612 ▾" / "X-Plane 1802 ▾" picks the data (setting `nav_data_source`); "(not found)" when a folder has no CIFP. Changing it clears the drawn procedures.
- `xp_db_service_cai::xplane_root_cai()`; `altitude_text_cai()` / `speed_text_cai()` in `cifp_reader`.
- Version: build 51.
- Tests: "build 51" case in `tests/test_nav.cpp` (limit texts).

## Build 52: the plate (step 4 of 5)

- **The plate:** a panel over the map (left side; the airport panel stays on the right), white and see-through: 50% at first (`k_plate_default_alpha`), a slider in its header (15%-100%). Opens from a click on a procedure line (with the clicked transition / runway) or the 📄 button next to a procedure in the airport panel. × closes it.
  - Header: ICAO, type, runway, ident (in the procedure's colour); the data source and the magnetic variation; approach facts (localizer ident / frequency / course, FAF and its altitude, glide path angle, threshold elevation, RNAV levels).
  - Choices: approach "Transition"; SID / STAR "Runway" and "Transition" (the plate and its plan view follow them).
  - Plan view: the route as flown (missed approach red, open legs dashed), the runway, fixes with altitude limits and FAF / MAP, north, a scale bar, the MSA circle (sectors and altitudes).
  - Every leg in plain words ("Course 090 to DELTA", "Turn right, climb on course 090 to 1500+ ft", "Hold at TSV: inbound 270, right turns, 1.0 min"), with altitude and speed columns; "Missed approach" row after the MAP (red).
  - Navaids used (ident, type, frequency, name), MSA, and: "For flight simulation only, not for real-world navigation. Landing minimums are not in the data."
- `leg_text_cai()` in `cifp_reader`.
- Version: build 52.
- Tests: "build 52" case in `tests/test_nav.cpp` (leg texts).

## Build 53: plate on the map, profile, paper colours, search first (step 5 of 5)

- **Plate as a sheet on the map** (new default, setting `plate_mode` "map" / "window"): a see-through sheet covers the route + runway with room around it (`k_plate_sheet_margin`, at least `k_plate_sheet_min_nm`); it moves and zooms with the map, the procedure lines are drawn on it (the map is the plan view). Blocks on its edges, kept inside the map area, readable text at any zoom:
  - top: title and tools, data source / variation, the transition / runway choices, approach facts, "Legs" (folded), navaids, MSA, the note;
  - bottom: the profile.
  - A sheet shorter than `k_plate_sheet_small_em` on screen shows only its title block.
  - Tools: paper, opacity, ⌖ zoom the map to the sheet, ▢ switch to the window plate (and back), ×. The 📄 button in the airport panel zooms to the sheet; a click on a line does not.
- **Window plate** (build 52) keeps its plan view and gets the profile under it.
- **Paper colours:** white, pale yellow, black (setting `plate_paper`), text colours follow; opacity is saved too (`plate_opacity`).
- **Profile** (`core/nav/proc_profile.hpp/.cpp`): fixes by distance along the drawn route with their altitude limits (between: the lower one), FAF / MAP, the glide path from the FAF to the threshold (+50 ft), the ground at the threshold, distances between fixes, "Missed" arrow. Holds, open legs and the missed approach are left out.
- **Map tool row:** the ICAO / name search is first (`world_map_view_cai::ui_leading_tools`).
- Version: build 53.
- Tests: "build 53" case in `tests/test_nav.cpp` (profile).

## Noted for a next build (2026-12-20, after build 53)

- N4. Map layers: everything on the map becomes a layer in one list (base map, airports, procedures / charts, weather, mission markers, the plane, later traffic / terrain ...). Each layer: on / off, opacity, its own options, draw order, click / hover in reverse order; one "Layers" menu on the map tool row; saved in the settings. The airport and procedure layers move onto it first.

## Build 54: fit beside the panels, Inspector in front, timed tooltips, titles, plane type

- **Zoom / centre beside the panels:** the map knows how much the airport panel (right) and the plate window (left) cover (`world_map_view_cai::set_insets_cai()`, `map_panel_cai::update_insets_cai()`). Centring puts the point in the middle of the visible part, and fitting (⤢ flight plan / a leg, the plate sheet) uses the visible width. Following the plane does the same.
- **Inspector in front:** a click on an outline row brings the Inspector in front, even when it is open behind other windows (`window_list_cai::bring_front_cai()`; X-Plane: `BringWindowToFront`; test app: ImGui focus on its next frame, `pending_focus_id_cai()`). Keyboard focus stays with X-Plane until a field is clicked.
- **Timed tooltips everywhere:** `ui_tooltip_cai()` (and the (?) markers) use ImGee TimedTooltip from ImgWindow's contrib (already in the repository; header only): shown after the mouse rests about 0.4 s (`k_tooltip_delay_frames`), stationary, kept on screen (flipped above near the bottom), hidden after about 10 s or on scroll / drag. Colours: Settings > Tooltips: yellow on black (default), white on blue, black on pale yellow (setting `tooltip_style`). `ui_tooltip_now_cai()` for no delay.
- **No text under the scrollbar:** a section title wider than its room ends with "..." (full title in the tooltip), the (?) stays visible; the airport panel's ramp counts are on their own line.
- **Plane type changes:** when the plane type changes (Mission info, Settings > Force plane type, another plane in X-Plane) the airport panel sorts its ramps again and drops a random ramp that no longer suits; the log says so. The map already followed every frame.
- Version: build 54. Not compile-checked here: `plugin.cpp`, `xp_window.cpp` (no SDK).

## Build 55: map layers (N4)

- New `ui/common/map_layer.hpp/.cpp`: `map_layer_cai` (draw, click, options), `map_layer_fn_cai` (a layer made of functions), `map_layer_list_cai` (order, on / off, opacity, clicks top first, the menu). Opacity works for any layer: the vertices a layer adds get their alpha scaled.
- The map's layers, bottom to top: **Airports** (its options: strips, heliports), **Procedures (charts)** (count, "Hide them all"; the plate sheet is part of it), **Mission markers**, **Plane**. The land lines stay the map's background. Weather and others come as new layers.
- Map tool row: **Layers ▾** (each layer: ↑ ↓ order, on / off, opacity slider, options) replaces the markers / airports buttons and the airports ▾ menu; the plane, follow, labels buttons stay. A map click goes to the layers top first (a procedure line), then to the map (airports, ramps).
- Settings: `map_show_procedures`, `map_layer_opacity` (id -> 0.1..1), `map_layer_order` (ids, bottom first).
- Fix: settings now read float values back (`plate_opacity` was saved but not read).
- Version: build 55.

## Noted for a next build (after build 55)

- N5. A ramp set as the Start or a leg target that does not suit the plane type: a warning in the checks (with the leg and the type), a one-click "pick a suitable ramp" (asks first), a ! on the target chip in the outline.

## Build 56: plate blocks beside the route, hide button

- Airport panel > Procedures: "Hide procedures" (this airport's) is a small button on the data source line.
- Plate on the map: the title block sits just above the sheet (its bottom on the sheet's top edge) and the profile just below it, so the route and the airport stay clear. Opening a plate (📄 or a click on a line) and changing its transition / runway zoom the map so title block + sheet + profile fit the visible part (twice: the second time with the blocks' real heights). Zoomed in further, the blocks stay inside the map (over the route): ▾ folds each one to one line. A short map folds both by itself.
- The title block sizes to its content: Legs, Navaids and MSA are folded lines (the first navaid / MSA on the folded line, "(+n)"); "Legs" is no longer a green bar.
- Profile: names that would touch take turns on two rows; an altitude limit that would touch the one before goes under its point.
- Version: build 56.

## Build 57: route first, details where there is room

- Fitting a plate fits the route (the sheet) first, into the visible map, keeping room for its details either beside it (a column, `k_plate_column_em` = 22 em) or above and below it (rows), whichever leaves the route bigger: a north-south route gets the column, an east-west route the rows. The column goes on the side with more room, centred on the route, and holds title, details and profile in one block.
- Zoomed in by hand: a block that would cover the route moves to the map's edge and folds to its title line (▾ / ⌖ bring it back).
- The title row: paper, opacity and plate mode are in one ⚙ menu (the tools fit on the title row); the note is one short line ("Simulation only · no minimums") with the full text in its tooltip.
- `world_map_view_cai::inset_left_cai()` / `inset_right_cai()`.
- Version: build 57.

## Build 58: movable plate blocks, one procedure at a time, faded transitions

- Plate blocks (the column, the title block, the profile) move: press on an empty part (not a button, picker or slider) and drag. A moved block keeps its offset from the sheet's corner (it moves and zooms with the map) and the automatic layout leaves it alone; a double-click on its empty part, ⌖, or opening another plate puts it back.
- One procedure on the map at a time (setting `map_procedures_single`, on by default): checking one replaces the one shown, and an open plate switches to it. "Show several procedures" in the airport panel's Procedures section and in Layers > Procedures turns it off; turning it back on keeps the plate's procedure (else the last one).
- While a plate is open, its route is drawn as before and the procedure's other transitions thin and faded (`k_proc_faded_alpha`); picking a transition in the plate makes it the strong one.
- Version: build 58.
- **build 58 fix1:** dragging a plate block (or using the wheel / double-click on it, or on the airport panel) also moved / zoomed the map: the panels are child windows drawn after the map, so the map still saw the mouse under them. The host now tells the map where its panels are (`world_map_view_cai::add_blocked_rect_cai()`, used from the next frame): no hover, wheel, click or pan there, and a press that starts on a panel never pans the map. Version: build 58 fix 1.
- **build 58 fix2:** in the test app the whole Map window moved when a plate block (or the airport panel) was dragged: ImGui moves a window when its empty space is dragged, and the panels are child windows of the Map window. They now have `ImGuiWindowFlags_NoMove`. Version: build 58 fix 2.

## Build 59: plate blocks fold / open without jumps

- The fold chevron shows what is on screen (▸ folded, by the user or for lack of room; ▾ open). Before, it showed only the user's choice, so the first click on an auto-folded block folded it "for real" and the second opened it.
- ▸ always opens: the map zooms out so the block fits beside the route (moved blocks keep their place); when that is not enough it stays open over the route (it can be dragged). ▾ folds it until it is opened again.
- A folded block keeps its anchor (the title block's bottom on the sheet's top edge, the profile's top on its bottom edge, the column beside the route): it no longer jumps to the map's edge.
- The folded height is the real title row (no scrollbar on a folded block).
- Version: build 59.

## Noted for a next build (after build 59): STAR plates (examples from Navigraph, KPDX HELNS6 and HHOOD6)

- N6. A STAR's sheet covers every transition and every navaid the STAR uses (VORs it names as recommended navaids too, e.g. SEA and BTG for HELNS6), not only the chosen route.
- Seen on those plates, for later thought: per-fix boxes with speed and altitude limits (e.g. "At 250 KT / 15000 / 9000"), the en-route transitions drawn "not to scale" in a side area, a "Landing" table per runway (what to expect after the last fix), lost-comms text, the routing text, MSA / grid altitudes. Waiting for more information from Snagar.Dev before planning.
- N7. An approach plate (example: Navigraph KPDX ILS or LOC Rwy 10L) does the same as a STAR, but for the approach only: its sheet covers the approach's own fixes and navaids (the localizer, the VOR the missed approach holds at, e.g. BTG, the fixes BUXOM / TRAYL / BLAZR / JALAG), with extra room on the side opposite the final approach course (beyond the runway, where the missed approach turns), not only around the chosen route. Seen there too: the briefing strip on top (frequencies, final course, FAF altitude, minimums, missed approach text, MSA circle) and the profile with the glide path under the plan view. Waiting for more information before planning.

## Build 60: the plate box holds what the procedure uses; fixed-size cards (N6, N7)

- The box holds everything the procedure uses, not only the picked route (so it stays the same whichever transition is picked): every transition's line, its fixes and navaids (recommended navaids, arc centres), the runway(s) ("ALL" = every runway). An approach also gets room past the runway along the final approach course (`k_plate_missed_room_part` of the box size, at least `k_plate_missed_room_min_nm`), where the missed approach turns.
- Box size limit: points farther than `k_plate_box_max_nm` (40 nm) from the airport stay outside; they are still drawn on the map, and the box edge shows an arrow toward each with its name and distance ("EASON 62 nm").
- Cards have a fixed size and scroll inside: the top card `k_plate_top_card_em` (its details scroll under the title row), the profile card, the column (at most `k_plate_column_h_em`). Opening Legs no longer makes a card grow over the box.
- The cards no longer fold or slide by themselves (builds 57-59): they stay on the box's edges (moving with the map) or where they were dragged; ▾ folds; ⌖ fits again and puts them back. The fit uses the cards' fixed sizes.
- Version: build 60.
- **build 60 fix1:** folding the column (beside a tall box) moved its title row to the middle of the box: the column was centred on its own height. It now keeps the open column's top, so the title row stays put. Version: build 60 fix 1.

## Build 61: the test app remembers its main window

- The test app's main window opens where and as big as it was when it closed, and maximized if it was (settings "windows" entry `test_app_main`; new `window_geometry::maximized`). A saved position that is no longer on any monitor is not used; Wayland places windows itself (the size is still kept). The inner windows (Outline, Inspector, Map, ...) already kept their place, size, folded state and open / closed.
- Version: build 61.
- **build 61 fix1:** the test app saved "maximized": false for a maximized window (the settings file had 1280x720 at 0,0). The state was read only once at exit, from GLFW's maximized flag, which some Wayland desktops do not report. Now: the main window is followed every frame; maximized = GLFW's flag, or the window fills its monitor's work area (`k_main_window_fill_slack_px`); the normal size / place is kept only while not maximized. Maximized is asked for at creation (`GLFW_MAXIMIZED` hint) instead of `glfwMaximizeWindow()` afterwards. The terminal shows what was read at start, each maximize / restore, and what is saved at exit. Version: build 61 fix 1.

## Build 62: SID / STAR bottom card, airport labels clickable, ramp warnings (N5)

- Plate bottom card: approaches keep the profile; SIDs get a "Climb" card (the climb / heading legs and every fix with an altitude or speed limit, in flying order; "No altitude or speed limits in the data: expect ATC's" when none); STARs get the profile only when at least two fixes have an altitude limit, else a "Descent limits" list. Same in the window plate and the column.
- Airport labels on the map are clickable like their symbols (hover outline, tooltip; a click opens the airport panel and zooms to it).
- N5: the map checks the Start and every leg target that is a ramp (a circle up to `k_ramp_target_max_m`): the ramp within `k_ramp_match_m` that may not suit the plane type gives a warning. The map tool row shows "⚠ n ramps" (list, Show, "Pick a suitable ramp" which asks before replacing: a random suitable ramp at the same airport); the outline marks the Start / leg with ⚠. Checked again when the positions or the plane type change. `airport_layer_cai::ramp_near_cai()`, `airport_of_ramp_cai()`; `designer_session_cai::ramp_warnings`.
- Not done: the far-fix label overlap (only at a far zoom out; Snagar.Dev: not a real issue).
- Version: build 62.

## Build 63: heliports & oil rigs layer, "Show from", plate cards scale with the map

- New map layer **Heliports & oil rigs** (heliports, seaplane bases, oil rigs): its own on / off (the old "Heliports, seaplane bases, oil rigs" checkbox), opacity and order. The airport layer draws in two passes (`airport_pass::main` / `small`), the database is read once a frame; one hover tooltip after both (`ui_hover_tooltip_cai()`).
- **Show from** in Layers > Airports and Layers > Heliports & oil rigs: when the smaller places appear as you zoom in, from "much later" to "much sooner" (settings `map_airports_detail`, `map_small_detail`, -3..+3; each step = one zoom doubling).
- **Plate cards scale with the map** (default; ⚙ > "Cards scale with the map", setting `plate_cards_scale`): like a printed plate, the cards have their normal size at the fitted zoom, get smaller as you zoom out and bigger as you zoom in (at most `k_plate_scale_max` = 2x). When their text would be smaller than `k_plate_min_text_px` (6 px) only their outlines are drawn. Scaled cards go where the map takes them (not kept inside it); dragged cards keep their place on the "paper". Off: build 60's fixed size.
- **Cards fit their content** (up to their maximum): a short Climb / Descent list or short details leave no empty band. The profile keeps its height.
- Fix: dragging a card could stop by itself (a second call in the same frame ended the drag).
- Version: build 63.
- **build 63 fix1:**
  - Plate cards: zoomed in past the fitted zoom they keep their size and their place on the screen (anchored where they were; `k_plate_scale_max` = 1), so the route can be looked at closely without the cards growing over it; zoomed out they still shrink with the map. Dragged while anchored: the screen place moves, and that place is kept on the "paper" when zooming out. ⌖ / a double-click reset.
  - Heliports & oil rigs "Show from: sooner" did not work while zooming in: the small places came in the same read as the airports, biggest first, and the row limit cut them off. They are now read apart (`airports_in_box_cai(..., max_rank)`; fetch flag `small`).
  - Version: build 63 fix 1.
- **build 63 fix2:**
  - Plate cards are pinned to the screen where they first appear (beside the box, once the plate is fitted) and stay there when the map pans or zooms; only a drag moves them (a double-click: back to where they first appeared). Zooming out still shrinks them (outline below 6 px text), from their pinned corner. New places only after ⌖, another plate, another transition, or a mode switch. Kept inside the map area. Replaces the build 58-63 "offset on the paper" and anchors (`card_pin`).
  - The column (beside a tall box) was centred on the box with its maximum height, so a short card sat too high: its top is now on the box's top.
  - Version: build 63 fix 2.
- **build 63 fix3:**
  - A click on a **fix or navaid** of a shown procedure opens a small note beside it (name, kind, frequency, its altitude / speed limits in the procedure, the navaid it is defined from with radial / distance when the data has them, position with a copy button). No zoom, no fit, the cards stay. A click on empty map closes it.
  - A click on a **line of the open plate's procedure** only switches the plate's route to the clicked part (a common part changes nothing). No zoom, no fit. Only a line of another procedure, the plate button and ⌖ fit the map.
  - Likely cause of "the card follows the map": a fix sits on its procedure's line, so a click on it re-opened the plate, which refitted the map and placed the cards again. Also fixed: a card drag that never ended when the card was not drawn on the release frame (folded, too small): the next map pan moved it. The drag now ends on any release, and starts only on a press inside the card.
  - The airport card has precedence: plate cards may go under it (kept inside the whole map area; first placed in the visible part).
  - Trace (Settings > General, "ui" category): plate open / fit / card pinned / drag start-end / clicks, with the reason.
  - New **UI tests** (`tools/missionx_ui_tests`): Dear ImGui without a window or OpenGL, fed mouse input frame by frame (`tests/ui_harness.*`). `tests/test_ui_plate.cpp`: pan, zoom out, fix click, line click, card drag + pan + double-click, airport card on top. The made-up nav data moved to `tests/nav_test_data.hpp` (shared with `test_nav.cpp`). CMake: new library `mx_ui_map` (map, layers, procedure layer, widgets; no OpenGL), part of `mx_ui`.
  - Version: build 63 fix 3.
- **build 63 fix4:**
  - Crash (MSVC debug, "invalid bounds arguments passed to std::clamp") when zooming out with a plate open: the far-fix labels were clamped inside the box, and a box smaller than the label gave max < min. Such a label is now not drawn (only its arrow). Two more clamps that could get max < min (the top card's width on a narrow map, the profile's fix labels) now keep max >= min.
  - Version: build 63 fix 4.
- **build 63 fix5:**
  - Zooming out left the cards where they were on the screen while the box shrank toward the mouse, so the gap grew. Now a zoom moves the cards like map points: they keep their place beside the box, the gap scales with the map (`m_pin_ppd`, `m_pin_nw`). Zooming back returns them to the same place. A pan still leaves them where they are; a drag still moves them. Zoomed in past the fitted zoom they keep their size and are drawn inside the map area.
  - UI test: "a zoom moves the cards with the box; zooming back returns them" (replaces the fix3 zoom test).
  - Version: build 63 fix 5.
- **build 63 fix6:**
  - Plate cards are pinned to the **map**, not the screen (Snagar.Dev): each card's top-left corner is a lat / lon, set where it first appears beside the box. Pans and zooms move it with the map and the procedure, like a printed plate lying on it; zoomed out it shrinks, zoomed in past the fitted zoom it keeps its size. A drag moves its map position; a double-click puts it back where it first appeared. The cards are no longer kept inside the map area (panned away, they go off screen with their procedure). Replaces fix2's screen pins and fix5's zoom transform (`card_pin::geo`; `drag_block_cai(view, ...)`).
  - UI tests updated: a pan moves the cards with the box; a dragged card moves with a later pan; the airport card test drags a card under it.
  - Version: build 63 fix 6.

## Build 64: the mouse wheel over plate cards
- On the map, the plate cards (and the fix note) are part of the plate lying on it, so the **wheel zooms the map** over them too, around the mouse point. **Ctrl+wheel** scrolls the card's list (the innermost one that can scroll). The cards have `NoScrollWithMouse`; `procedure_layer_cai::card_wheel_cai()` (once a frame, `m_wheel_frame`; `m_in_sheet` while the cards are drawn). The plate window ("As a window") and the airport panel keep normal wheel scrolling. `world_map_view_cai::zoom_at_cai()` is public now.
- A card's empty part shows a short help tooltip: drag, double-click, wheel, Ctrl+wheel.
- UI test: "the wheel over a card zooms the map; Ctrl+wheel does not" (`ui_harness_cai::wheel(..., ctrl)`).

## Build 65: procedure detail tags; navaid info for fixes
- **Tags** for the details drawn on the map (setting `plate_tags`, default `k_default_plate_tags` = "limits,courses"), in the plate's ⚙ menu under "Details on the map", with presets Minimal / Standard / Full:
  - **limits:** a framed box under each fix name with its altitude / speed limits (from `k_proc_limits_ppd`); before, they were added to the name.
  - **refs:** where a fix is defined from ("IXQT R-270 D8.0"), a line under it (from `k_proc_refs_ppd` = 900), and a "From" column in the Legs list.
  - **courses:** course and distance on each leg line ("088° 5.2"): the data's course (magnetic, "T" when true) or the drawn line's; the data's distance or the line's. Arcs: distance only; open legs: course only; holds: none. On the plate's procedure only its route. Shown where the line is long enough for the text (`k_proc_course_room_px`).
- All map labels claim their place (no overlaps), so zoomed out they hide by themselves. The fix note (click on a fix) always shows everything.
- `procedure_layer_cai::tag_on_cai()`, `set_tag_cai()`, `drawn_cai()` (counts for tests); `nav_ref_text_cai()` shared by the labels, the Legs and the fix note.
- UI test: "the detail tags show and hide what is drawn; zoomed out they hide".

## Build 66: MSA circle on the map, briefing (frequencies, final course, missed approach)
- Two more detail tags in the plate's ⚙ menu: **msa** and **briefing** (`k_default_plate_tags` = "limits,courses,briefing"; Full = `k_full_plate_tags`).
- **MSA circle** (off by default): the airport's first MSA with a known centre, drawn on the map at its true size (the ring, the sector lines, each sector's altitude, "MSA TSV 25 nm" under it), in brown (`color::mx_proc_msa`). Hidden while its radius is under `k_proc_msa_min_px` on screen. The MSA centres are found when the airport's procedures are read (`airport_procedures::msa_centers`: the airport, a runway, else a navaid or a waypoint).
- **Briefing** on the plate's card, under the facts: the airport's frequencies for this kind of procedure (approach: ATIS, Approach, Tower; SID: ATIS, Clearance, Ground, Tower, Departure; STAR: ATIS, Approach; the first of each), the final course (an approach without a localizer), and the missed approach in words (red), e.g. "Turn right, climb on course 090 to 1500+ ft, then direct to TSV (4000+ ft), then hold at TSV: inbound 270, right turns, 1.0 min." The map panel gives the frequencies when it reads the airport (`procedure_layer_cai::set_frequencies_cai`). Built from the data, not the published wording; still no minimums.
- `nav::missed_approach_text_cai()` (core). Tests: core "the missed approach in words, MSA centres"; UI "the MSA circle and the briefing".
- Build 66 test run: 2 failures, both the tests' expectation (the made-up CA leg turns right, so the text starts "Turn right, climb ..."); fixed in the tests (build 67).

## Build 67: the map's stack (airport card on top), single items without a tree node
- The map panel draws in one written order, bottom first: 1. the map and its layers (later weather and IFR routes as layers), 2. the plate's cards and the fix note, 3. the airport card, last (menus, popups, tooltips above all). Each one covers and takes the mouse over the ones before it.
- The airport card is opaque (its background was 96 %).
- The fix note keeps left of the airport card (on the fix's left side when there is no room on its right).
- One item, no tree node: the plate's Navaids and MSA lines; in the airport panel's Procedures, a kind with one procedure shows its row with the kind in front ("SID  [plate] [x] TESTA1 ...").
- UI test: the plate cards are drawn before (under) the airport card.
- **build 67 fix1:**
  - The real cause of the plate card's text showing over the airport card: ImGui draws a child window's background, border and scrollbar on its parent (under every other child) when it does not overlap the child begun just before it (an optimisation, ImGui issue #4493). So the airport card's background went under the plate cards while its text stayed on top. New `ui_begin_floating_child_cai()` (widgets): an empty, input-less "guard" child at the same place first, so the card draws all of itself on its own layer, in submission order. Used by the airport card, the plate cards (column, top, bottom, the plate window) and the fix note.
  - The airport card's header row (copy, ICAO - name, ✕ close) stays at the top; the rest scrolls under it (`##airport_body`). The ✕ has a tooltip (Esc closes it too).
  - UI test: the airport card's background is drawn in its own draw list.
- build 67 fix1 test run: 8 / 9; the failing check was the test's (it read the draw list's last command, which ImGui had already started empty); it now counts the card's whole draw list (build 68).

## Build 68: more plate details (N6 / N7), a details button on the plate
- **Details button** (layers icon) on the plate's title row: the tag checkboxes and the presets (Minimal / Standard / Full), one click away. The ⚙ menu keeps paper, opacity, map / window, card scaling.
- New tags (both on in the defaults: `k_default_plate_tags` = "limits,courses,briefing,roles,descent"):
  - **roles:** IAF / IF / FAF / MAP above the fix names (MAP in the missed approach colour) and a circle around fly-over fixes (`nav::fix_role_text_cai`, `nav::is_fly_over_cai`, from the waypoint description).
  - **descent:** on an approach's card with a glide path, the rate of descent table: ground speed 90 / 100 / 120 / 140 / 160 kt, the vertical speed (fpm, rounded to 10) and the FAF to MAP time (`nav::descent_table_cai`, `nav::faf_to_map_nm_cai`).
- Briefing: a SID / STAR shows its transition altitude (`nav::transition_altitude_cai`).
- Tests: core "fix roles, fly-over, transition altitude, descent table"; UI "fix roles on the map".

## Build 69: METAR from the internet; test app autosave
- **One shared HTTP function** `mx::util::http_get_cai()` (core/util/http): curl (already in `libs/curl`, linked into mx_core; no new library), a blocking GET with a time limit (`k_http_timeout_s` = 10, connect 5), its own User-Agent, answers up to 1 MB. HTTPS uses the system's certificates (Windows / macOS store; on Linux the usual CA files). Call it from a worker thread only.
- **Internet METAR** (core/weather/metar_service): aviationweather.gov's data API (`format=raw`, no key). Each request on its own thread (`std::async`); answers kept 10 minutes per ICAO (`k_metar_keep_s`); the last good METAR stays when a new read fails. `metar_url_cai()`, `metar_from_reply_cai()`.
- Airport card: under X-Plane's METAR, the internet one ("Reading ...", the METAR with its age, "No METAR for KXXX", or the error in words). A globe button turns it on / off (setting `metar_internet`, default on); the refresh button reads both again (the internet one past the cache).
- **Test app:** the settings are saved every `k_test_app_autosave_s` (60 s) too, not only on exit.
- L1 "Find the airport" was already there (build 47 era): marked done.
- Test: "weather: METAR URL and answer" (no network used).
- **build 69 fix1:** "aviationweather.gov: SSL connect error".
  - The Windows curl uses Schannel (the Windows TLS), not OpenSSL (the CMake comment said so; fixed). Error 35 with Schannel is most often a revocation list that cannot be reached: now `CURLSSLOPT_REVOKE_BEST_EFFORT` (the certificate is still checked).
  - Optional CA bundle: `assets/certs/cacert.pem` (the Mozilla bundle from https://curl.se/ca/cacert.pem, MPL 2.0; not shipped in the zip, see assets/certs/README.txt). When there, it is used on every system (`set_http_ca_file_cai`, set by the plugin and the test app at start; the log / terminal says which certificates are used). CMake copies it next to the plugin and into the deployed X-Plane folders.
  - Errors now carry curl's detailed message (`CURLOPT_ERRORBUFFER`), and an SSL error suggests the bundle.
- **build 69 fix2:** new code rule (CODING_STANDARD §5): no single-character names for parameters, locals, lambda parameters, structured bindings or loop counters; names say what they hold. Build 69's code renamed (metar_service: `entry`, `found`, `answer`, `letter`; http: `body`, `bytes`, `ca_file`, `system_ca`; the airport card's `net_metar`); the cache struct is `cache_entry`. Older code is renamed file by file when it is touched. CODING_STANDARD's library table: curl's TLS per system.
- **build 69 fix3:** logs.
  - **Test app log file:** `<plugin folder>/missionx_v4_test_app.log` (in the test app: `<build>/tools/missionx_v4/`), the same log as the plugin's (rotated, the last ones kept, flushed line by line). The settings' level and trace categories apply. Warnings and errors also go to the terminal (`terminal_log_sink_cai`, other threads' lines at the next frame); the terminal says where the file is.
  - **HTTP:** once: curl's version and its TLS; the certificates in use (bundle or system); each request: "GET <url> (time limit)", then "answered <status> after <ms> (<bytes>)", or a warning with the curl error number and its detailed words. Trace "network": the certificates per request and the answer's first 200 characters.
  - **METAR:** "reading <ICAO> from aviationweather.gov (refresh)", the METAR read, "none", or a warning with the error; trace "network": "kept (read N s ago)".
- **build 69 fix4:** log rules (CODING_STANDARD: "What each line shows", "What each level is for", "Never in the log"; the test app's log in §7).
  - Every line already shows the function it comes from (the macros add `[function]`, the preamble adds file:line); now a rule. New `LOG_TRACE_AS(name, category, ...)` for lambdas.
  - New trace category **weather** (Settings > General lists it): METAR steps; HTTP stays `network`.
  - `http_get_cai(..., http_log::quiet)`: for secret requests (Pro activation later) the log shows only the host, status, size and time, never the URL's path / query or the answer (`http_host_cai`, test).
- **build 69 fix5:** with the bundle, Windows answered "untrusted root" (curl 60): Schannel given a CA file trusts only that file, and the site's root is in the Windows store but not in the bundle. Now the certificates are tried in order until one works (each attempt logged, with "trying ..."): Windows / macOS the system's store first, then the bundle; Linux the bundle, then the system's CA file. Each success / failure line names the certificates used.

## Build 70: HTTP requests with all their settings (POST, headers, login, retries); test app logs folder
- `mx::util::http_request` (as v3's `curl_request_data`): url, `post_body` (set = POST, none = GET: POST is only that condition), headers, basic login (`login_pass`, never logged), timeouts, follow redirects, `tries`, `log_mode` (quiet), `verify_tls` (on; off only on purpose, each such request logs a warning). `http_request_cai(request)`; `http_get_cai(url)` stays as the short GET.
- Retries: only after a network error or a 5xx answer (`http_retry_worth_cai`), with `k_http_retry_pause_s` (2 s) between tries, none before the first (v3 waited before every try). Fix 5's certificate order inside each try.
- Log: "POST <url> (time limit, body N bytes, up to N tries)", each try, each answer; trace "network": the body's first 200 characters (not when quiet).
- Test app log: `<the test app's folder>/logs/missionx_v4_test_app.log` (`executable_dir_cai`: Windows GetModuleFileNameW, macOS _NSGetExecutablePath, Linux /proc/self/exe).
- Test: "request defaults and when a retry is worth it".
- **build 70 fix1:** the Legs list with "Navaid references" on: the fifth column ("From") squeezed the stretching "Leg" column to one letter per line on a narrow card. "From TSV R-270 D5.0" is now a dim line under the leg's text; the list keeps 4 columns.
- **build 70 fix2:**
  - The column card's title row (name, details, ⚙, fit, close) stays at the top; the rest scrolls under it (`##plate_side_body`), as the top card already did.
  - "Zoomed out, the map drew only in part until the card was closed": a card placed past the map's bottom made the Map window's content taller, and the wheel (passed on by the cards since build 64) scrolled the whole window. The map window now never scrolls (scroll reset) and floating cards no longer grow its content (`DC.CursorMaxPos` put back after the cards).

## Build 71: "Details" menus, the map's status bar
- The map toolbar's "Layers" is now **"Details"** (its parts are not all layers); it ends with **"Procedure details"**, a submenu with the same list as the plate's button. The plate's button is "Procedure details" with a list icon. Later weather / ILS lines go in the map's Details too.
- **Status bar** along the map's bottom (`world_map_view_cai::ui_status_bar_cai`): left the position under the mouse (over the map or a card on it; the old box at the bottom left is gone), middle a scale bar of a round length (0.1 .. 5000 nm, at most `k_map_scale_bar_px`) and the view's width in nm, right the host's text, the zoom (web-map style, `zoom_level_cai`) and the world data's detail ("map 1:10m", moved from the toolbar).
- The map panel's stack: 1. the map, 2. the plate cards and the fix note, 3. the status bar, 4. the airport card. The airport card, the plate window and a fit end above the bar (`visible_height_cai`).
- Renamed when touched (naming rule): the tag functions' `t` / `x`.
- UI test: "the status bar's zoom level and the room it keeps".

## Build 72: navaids on the map
- New map part **"Navaids"** (Details menu: on / off, opacity, order, "Show from"; settings `map_show_navaids`, `map_navaids_detail`), under the procedures. X-Plane's VOR (VOR-DME, VORTAC), NDB and stand-alone DME / TACAN from the database (`xp_queries_cai::navaids_in_box_cai`, R-tree, longest range first, a VOR's paired DME left out; no ILS / LOC / GLS).
- By zoom (`k_navaid_*_ppd`, moved by "Show from"): VORs, then NDB and DME too, then idents, then "ident name frequency". Symbols: VOR blue hexagon (square around it with DME), DME square, NDB plum ring of dots. Labels never overlap other labels; a navaid a shown procedure names is not labelled again (`procedure_layer_cai::names_fix_cai`).
- Read on a worker thread with its own read-only connection, the box 50 % larger (`navaid_layer_cai`), like the airports; trace "database": rows and ms.
- A click on a navaid opens the fix note (`show_fix_note_cai`; it needs no procedure).
- Tests: core "navaids in a box for the map"; UI "navaids by zoom, no double labels, a click shows the note".
- **build 72 fix1:**
  - Status bar on / off: the first line of the map's Details menu (setting `map_show_status_bar`, default on; off: no bar and no room kept).
  - Mouse position: while panning it follows the mouse even past the map's edge; over the bar, a card or outside the map the last position stays (dimmed); never hovered: "centre <lat, lon>".
  - Airport card METAR: the buttons and "METAR" on one row, then every line wraps to the card ("X-Plane: none (...)", "aviationweather.gov, read N min ago:", the METAR, errors).

## Build 73: ILS / LOC lines and weather stations on the map
- **ILS / LOC lines** (map Details, on by default; `map_show_ils`): each localizer's course line, 15 nm outbound from its antenna with a 3° feather, and closer in "IPDX 110.50 103°T" (`xp_queries_cai::ils_in_box_cai`, read with the navaids; "Show from": the Navaids slider).
- **Weather (METAR)** (map Details, **off** by default: external data; `map_show_weather`): the stations of the view from aviationweather.gov's JSON API (`metar_area_service_cai`: one read at a time on a worker thread, the box 25 % larger, read again after 10 minutes or when the view leaves it; not over 20° across). A dot in the flight category's colour (VFR green, MVFR blue, IFR red, LIFR magenta), a wind line toward where it comes from, closer in "KPDX 130/8G18". Hover: the raw METAR and the note "External data (aviationweather.gov): X-Plane's own weather may differ." The part's options repeat the note, show the stations / age / error and a "Read again" button. Needs the internet METAR on (the airport card's globe).
- Stack: weather right above the base map, then airports, ILS lines, navaids, procedures, mission, plane.
- Injecting this weather into X-Plane (so the sim matches it) is a possible later step.
- Tests: core "ILS / LOC in a box", "the stations' METARs of an area" (the JSON reader); UI "ILS / LOC course lines by zoom", "weather stations by zoom".
- **build 73 fix1:** the airport card's METARs in a box of their own (`##metar_box`, sized to its lines); every leg has an icon (route) in the outline and in the "zoom to" menu, like the Start.

## Build 74: a compact Details table; only the plate's ILS line
- The map's Details menu is a table, one row per part: order (up / down), on, the part (top first; its help on hover), **Solid** (a list: 100, 80, 60, 40, 20, 0 %; 0 % allowed now), **Show from** (a list, where the part has one: airports, heliports, navaids), and ⋯ for the part's other options in a small popup. The header row stays while the rows scroll (at most 60 % of the screen). The menu is wide enough for the table. `map_layer_cai::ui_row_option_cai()` / `map_layer_fn_cai::row_option`.
- Procedure details: new **"Only the plate's ILS line"** (tag `ils_plate`, in the defaults): with a plate open, the map's ILS / LOC lines show only its localizer (a plate without one, such as RNAV: none); no plate: all (`procedure_layer_cai::plate_localizer_cai`, `draw_ils_cai(..., only_ident)`).
- UI test: "with a plate open, only its ILS line".
- **build 74 fix1:** the weather part, easier to read.
  - **Wind barbs** (from `k_weather_barb_ppd`; dots alone before): the staff (2.5 text heights) points where the wind comes from; feathers by speed rounded to 5 kt: triangle 50, full 10, half 5 (`feathers_cai`); a dot past the tip for gusts. Dark 2 px strokes over a white outline. Calm (up to 2 kt): a ring around the dot; variable: "VRB".
  - Station dots 7 px with a white ring.
  - The label closer in: "KPDX 130/8G18  BKN025  10+SM" (`station_metar::ceiling`: the lowest BKN / OVC / VV; `visibility`).
  - Tests: the JSON reader (ceiling, visibility, VRB); UI "wind barbs: feathers by speed; calm, variable, strong".

## Build 75: a quick stop; the stop timed; the roadmap
- `mx::util::set_http_stopping_cai()`: set on XPluginDisable / Stop (and the test app's exit), cleared on enable. Requests in flight end at once (curl's progress callback, `CURLOPT_XFERINFOFUNCTION`), no new try or request starts ("Mission-X is stopping"). Before, the METAR, weather and navaid owners waited for a running request's time limit (10 s, more with retries): X-Plane looked frozen on quit / disable.
- The stop is timed: XPluginDisable logs each slow step (trace "ui"; over `k_stop_slow_step_ms` = 500 ms a warning) and "disable: took N ms in all" (info); the test app logs its stop time.
- The first request's log line says whether curl's start is thread-safe (it is started once, on that worker thread: curl 8.10.1 / 8.21.0).
- **docs/ROADMAP.md**: what is still to do (End User screens, the About screen with every library, weather notes, small items, later items).
- Test: "while stopping, no request starts and no retry".

## Build 76: ILS lines read on their own; plane type at load; database check time; "back to top" in X-Plane
- ILS / LOC lines: their own read (`run_ils_fetch_cai`: the view plus the line's length, no sort), from zoom level **8.8** (`k_ils_line_zoom`, the status bar's zoom; labels from 9.8). Before, they waited for the navaids' read (a large box sorted by range). Trace "database": "ILS / LOC: N read in X ms", "navaids: N read in X ms".
- Plane type: worked out without waiting for the scenery ("plane loaded" comes first; the type said "not known"); logged again at "scenery loaded".
- Database: "up to date ... the check took N ms (N apt.dat files)". A build already logs each stage (apt.dat read / write, earth_nav.dat, indexes, the swap, the whole build) and each file (trace "database").
- Airport card "back to top": in a small window of its own over the list (in X-Plane the row under it took the click).

## Build 77: tooltip time in four steps; "Add task to <leg>" on the airport card
- General settings, "Tooltips stay for": Short / Normal / Longer / Long = 5 / 8 / 12 / 20 s (`k_tooltip_seconds`, setting `tooltip_time`, default "normal"). Seconds are turned into frames at the current frame rate.
- Airport card: "Add waypoint to <leg>" is now "Add task to <leg> ▾" (the Designer works with tasks; the pilot will see a waypoint later):
  - Fly past: the waypoint task as before (within 2 nm, any height, not mandatory).
  - Land at <ICAO>: a location task on the ground over the airport's landing area (the same area as "Land here" for a target).
  - Reach this point: a location task over the airport, any height, within 1 nm (`k_reach_task_radius_nm`).
  - Park at <ramp>: when a ramp is selected on the map, a location task on the ground within 30 m (`k_park_task_radius_m`).
  The leg's target does not change (unless the leg had no task). The new task is selected in the Inspector. Core: `add_area_task_cai`.
- Test: "add area task: land on the ground, reach at any height; the target stays".
- "Focus follows the mouse" moved to build 78 (it needs the X-Plane SDK build and a test in X-Plane).

## Build 78: tooltips timed by the clock; "Paste position"; focus follows the mouse
- Tooltips: timed in seconds by a clock (X-Plane: `XPLMGetElapsedTime`; the test app: steady_clock), `set_ui_clock_cai`. Before, the extension counted frames and cut one- and two-line tooltips to about a quarter of the time (its "size skew"), so "Normal (8 s)" was about 2 s. Moving the mouse on the item starts the time again; once hidden, a tooltip stays hidden until the mouse leaves the item.
- "Paste position" (📋) beside every lat, lon field in the Inspector: "32.0114, 34.8867", N/S/E/W before or after, degrees minutes seconds (with or without ° ' "), longitude first when the letters say so, a map link with "@lat,lon". Text with no position: a status message. Core: `mx::util::parse_position_cai` (`core/util/position_text`).
- General settings, "Focus follows the mouse" (off by default, setting `focus_follows_mouse`): in X-Plane, a Mission-X window comes to the front when the mouse rests on it for 1.0 s (`k_focus_rest_sec`; moving under 4 px still counts) with no button held. Not for popped-out or VR windows. Trace "ui" logs each switch.
- Test: "paste position: decimal, letters, degrees minutes seconds, map links".

## Build 79: the Notes card; the map's VR dead zone; PC and sim time
- Notes card (`ui/common/notes_panel`): one Markdown file, `assets/notes.md`, shown as a card inside the Designer, the Inspector, the Map and the Mission-X window (the 📝 button in each). Shown in one window at a time: opening it in another window hides it in the first.
  - Views: Editor, Preview (ImGee Markdown, BSD 3-Clause), Both (side by side from 36 em wide, else stacked). Kept per window in the settings (`notes_views`); the first view is Preview in VR, else Both.
  - Saved 3 s after the last change (`k_notes_autosave_sec`), when the editor loses focus, on close and when Mission-X stops; written to a .tmp file first. An orange dot = not saved yet. The log has sizes and times, never the text.
  - Move it by its title; resize it with the corner grip. It stays inside its window and never makes the window scroll; on the Map, the map ignores the mouse under it.
  - X-Plane command `missionx_v4/toggle_notes`: closes it, or opens it in the window it was last in (the Mission-X window the first time) and shows that window.
- Map in VR: a press must leave a 16 px circle (x the text size; `k_map_vr_dead_zone_px`) before it pans; a long press inside it still copies the position where it was pressed. On a monitor: 6 px, as before.
- PC time and sim time ("PC 14:05 · Sim 09:30L 07:30Z"): on the map's status bar, the Designer's status row and the Mission-X window's top row. The sim time is read once a second (`sim/time/local_time_sec`, `zulu_time_sec`); the test app shows the PC time only.
- Tests (UI): "notes: views per host, one host at a time, saved on close", "map: the press dead zone is larger in VR".
- fix1: opening the Notes card in X-Plane stopped X-Plane (ImGui's "SetCursorPos extends the window" check at the host's End()). The card now puts the host's cursor back without that check; the UI test draws content before the card.
- fix2: the Notes card:
  - Its row: small icon buttons with tooltips (Editor / Preview / Both, scroll sync, close); the 📝 icon's tooltip says how it saves. An orange dot = not saved yet; a green check for 2 s after each save.
  - The preview had no bold font: headings and **bold** drew nothing (only the heading's line), and words split oddly. It now uses Noto Sans regular / bold / bold italic (`set_markdown_fonts_cai`); headings are bold.
  - "Both": the editor and the preview scroll together (by the part of the text scrolled, 0..1), on by default; the 🔗 button turns it off (setting `notes_sync_scroll`).
  - Test (UI): "notes: the preview draws headings and bold text".
- fix3:
  - Notes "Both": the editor and the preview scroll together only while both have a scrollbar; when one side fits, each scrolls on its own, and sync starts again from where each is (no jump). The 🔗 button is dimmed until then (its tooltip says so).
  - Inspector: a close button (✕, top right, next to Save; also when no mission is open). The Designer's Windows menu opens it again.
- fix4: the Inspector's close button sits on the Save row, next to the window's minimize button (it went to the next line).

## Build 80: the end user base: themes, the Mission-X window's rail and status bar, the flight deck, About
- Colour themes (General settings, "Colours"): Slate (as before), Banana (yellow, beige, light blue), Night, High contrast. Every window follows at once. The `theme::k_...` colour names are now references into the current palette (`theme::palette_cai()`, `set_theme_cai()`, `theme_revision_cai()`); windows re-apply their ImGui colours when the revision changes (`apply_theme_colors_cai`). New palette roles for the end user screens: rail, status bar, cards, banner, primary tile, deck.
- The Mission-X window is a shell: a rail on the left (Home, Missions, Generate, Flight plan, Approaches, Stats, Notes, Settings, About; "Flight" while a mission runs; icons only when the window is narrow), Back with history, the page title and the PC / sim clock, and the status bar at the bottom.
  - While a mission runs, Missions, Generate, Flight plan and Approaches are locked ("Finish or stop the mission first").
  - Home: a Continue banner while a mission runs; tiles for Generate, Load a mission, Flight plan, Practice approaches, Stats, Templates (the coming ones say so).
  - About: version, Pro features, internet (curl and TLS), the log file, "Copy for a bug report", and the libraries with versions and licences (read from curl, SQLite, fmt, nlohmann json, loguru, Dear ImGui).
- The status bar (`core/util/status_board`, `ui/common/status_bar`): 0 to 3 lines: a running job (spinner, task, stage, time, Cancel), the newest info (10 s), the newest warning (25 s); the history button shows the last 50. Thread-safe. HTTP posts each answer ("host: 200 in 840 ms") and each failure ("host: Timeout was reached (try 1 of 3)") with the host only. The airport database build shows as a job.
- The flight deck (was the "Mission" window, now `deck`): a small window at the top right (the first time), themed dark. Header (title, "Leg 2 of 4", pin, open the Mission-X window), the message with Next or what to do now, buttons (Map, Notes, Markers, Save checkpoint, Details, Stop with a second click). It hides itself after 8 s with nothing new (setting `deck_auto_hide`, on; the pin keeps it open) and comes back for a new message, leg, task done or the end. In VR it stays hidden and the deck is the Mission-X window's Flight page (bigger).
- Tests: "status board: only the lines there are; cancel; history", "about: the core libraries name their versions"; UI: "theme: the colour names follow the chosen theme", "status bar: as many lines as there are messages, at most three".
- fix1:
  - The flight deck is the Mission-X window's Flight page while that window is open (monitor and VR); the small deck window stays hidden then, and takes over when the Mission-X window is closed or minimized.
  - The Mission-X window opens large: "Normal" is 75 % x 80 % of the screen within 900 x 620 .. 1500 x 1000 (x the text scale), never the whole screen; "Smaller" is two thirds of that (Settings > Appearance > Mission-X window > Size, "Apply now"). Used the first time, on Reset and when the window goes to VR. Windows can be as large as their panel allows (`max_size_cai`).
  - Reset size and place: a button in the Mission-X window's header, and Plugins > Mission-X > Windows: "Reset the Mission-X window", "Reset the flight deck" (back to the top right), "Reset all windows" (commands `missionx_v4/reset_main_window`, `reset_deck`, `reset_all_windows`). Panels give their default size per screen (`default_pixels_cai`) and place (`first_place_cai`: centre or top right).
  - Settings: a new "Appearance" tab: text size, the Mission-X window size, the theme, tooltips, focus follows the mouse.
  - About: the libraries in groups (plugin and windows, internet, data and files, text and log, fonts and icons, map and data sources) with "used for" under each name and fixed columns; TLS shows its name and version apart.
  - The page header keeps the minimize button's corner free (the clock was under it). The rail shows labels from 30 em wide (was 36).
- fix2: the Missions menu item and command did nothing: the "else" after the new "Reset all windows" loop belonged to the loop's "if" (the -Wdangling-else warning). Braces added.
- fix3:
  - The Mission-X window's header (Back, title, clock, Reset) is a toolbar that never scrolls; the page scrolls under it.
  - The rail: larger labels (0.85 of the text, was 0.72) and a little wider; every item has a tooltip in a larger font. Notes, when open, is green (the card is an overlay).
  - The Reset button's icon says what it will do: "compress" when the window is at least its default size, "expand" when it is smaller (`larger_than_default_cai`).
- fix4:
  - The header's clock and size button were placed too far right (under the minimize button, the button out of sight): inside the page group, SameLine(x) counts from the group's start (after the rail). Now placed with SetCursorPosX from the window's right edge.
  - "Move the plane to the start": when the plane is 20 m or closer (`k_start_close_m`), it is not moved ("already at the start"). The move and the mission start post to the status bar and the log.

## Build 81: the map in the Mission-X window (also in a flight); the size button switches
- The size button in the Mission-X window's header switches between the two sizes (Normal and Smaller, as in Settings > Appearance) and centres the window; its icon shows where it goes (expand = to Normal, compress = to Smaller). Before, it always went back to the same default size.
- A "Map" item on the rail (usable during a flight): the same map as the Designer's (weather, airports, navaids, ILS, procedures and plates, the plane) without the Designer's tools and without the Designer's mission on it (`map_panel_cai::ui_flight_draw_cai`, `designing_cai()`). The deck's Map button opens this page.
- fix1: the map inside the Mission-X window:
  - The airport card steps aside to a tab at the right edge (an arrow and the ICAO) when a plate card is shown, or when the map is really panned (over 150 px) or zoomed a step; never while the mouse is inside it. It pops back at once when the mouse rests on the tab (0.35 s) or the tab is clicked (VR). With a plate open it steps aside again 1 s after the mouse left it. Another airport: its card comes out.
  - The airport card is about a third of the map wide (14 to 20 em), so a plate card fits beside it.
  - The map toolbar in a flight: no Designer buttons (focus on the selection, zoom to the flight plan / leg, the procedures' source).
  - The map's status bar shows only what fits (the clocks go first, then the host's text); in the Mission-X window it never shows the clocks (the header has them).
  - Map focus (a button on the Map page's header): the rail folds to a thin edge and the header to one line; rest the mouse on the edge (0.3 s) or click it and the rail shows over the map, until the mouse leaves it or a page is picked.
- fix2: plate cards: zooming out never makes them larger. Their normal size is at the fitted zoom, but never below zoom 8.5 (the Designer's map) or 10.3 (the Mission-X window's map): a fit made in a small map gave a tiny reference, so the cards stayed full size at every zoom and looked bigger and bigger next to the procedure. `plate_card_scale_cai`; UI test "plate cards: normal size near, smaller when zoomed out...".

## Build 82: Generate core, part 1 (places, picking, the next-leg worker); the map pan past the window's edge
- The map pan keeps going when the mouse leaves the window while dragging (X-Plane), until the button is released. ImgWindow clears the ImGui mouse position outside the window, so the move is now measured from the mouse's own last position, read in X-Plane past the window's edge (`set_ui_mouse_outside_cai`, `ui_mouse_anywhere_cai`).
- Generate core (`src/core/generate/`, no X-Plane, no UI), following the design doc "Mission-X v4: Generate core design":
  - `place`: the place kinds (airport, heliport, airport helipad, oil rig, hospital, OSM spot, back to start) and the place query (a ring of min..max nm, a direction to stay away from, places already used, the plane).
  - `place_source`: one interface; the X-Plane database source (airports, heliports, helipads, oil rigs, by plane category) and a fixed-list source (tests, the test app). Each says what it asked and how long it took.
  - `place_pick`: in the ring, not used before, not back the way the pilot came (dropped when it leaves nothing), then one at random from a seed (the same seed gives the same place).
  - `recipe`: two recipes as the test bed: Medevac (pick up, hospital, ..., back to base; helicopters) and Cargo (airport to airport for the pilot's plane, a wider ring next, then back to start).
  - `leg_target`: walks a leg's fallback order (hospital -> heliport -> helipad -> airport -> back to start) and logs every try: what was asked, what came back, how long.
  - `next_leg_service`: builds the next leg on a worker: a status-bar job "Building leg N of M" with its stage, time and Cancel; Cancel, the service or the plugin stopping end it. `should_build_next_leg_cai`: 5 nm before the target (or half the leg) by default; opt-in "after the leg is done".
  - `query_texts`: the texts sent out (Overpass servers and queries from v3) by name, with `{key}` values; overrides now in code, later from a config file; `log_sent_text_cai` writes a sent text in full.
  - A "Generate" trace category (Settings > General).
- Tests: `tests/test_generate.cpp` (8 cases): kinds and texts, picking, recipes, the database source, the fallback order, when to build, the worker (result, status bar, cancel, failed).

## Build 83: Generate core, part 2: OpenStreetMap places (local database, Overpass), landing-spot checks
- Hospitals and OSM spots (a point on a road or a trail) for Medevac, from two sources, asked in this order:
  - `osm_db_source`: the local OSM databases in `{plugin}/db/osm` (v3's OSM v2 files from build_db.py). Every file there is tried by name; one that is not an OSM v2 database or does not cover the area is skipped (logged). v3's sql.xml queries, changed to return several rows (nearest hospitals first; roads and trails in a seeded order with a seeded point on each).
  - `overpass_source`: Overpass on the web: v3's three servers in v3's order, the query POSTed as v3 did, 10 s per server, the next server after a time-out, an error answer or an answer that is not Overpass JSON. Answers are cached for 24 h in the cache folder (`overpass/`, one file per query; the search box is grown to a 0.1 degree grid so near searches share a file).
  - Every query is in the log in full: the SQL with its values and the file, or the Overpass text with the server; then the rows / bytes and the time.
- Landing spots (`point_checks`): a Medevac pick-up spot from OSM must be flat (8 degrees at most, probed 15 m around) and dry; a spot that fails is dropped and another is picked from the same answer (up to 6). X-Plane is asked on its main thread through the main queue (`main_thread_terrain_cai`); a spot whose scenery is not loaded is accepted as "not checked". New `sim_interface::terrain_at_cai` (X-Plane: XPLMProbeTerrainXYZ from above; the fake sim: a fixed answer).
- HTTP: a request can carry its own Cancel (checked several times a second; a cancelled request posts no warning and is not tried again) and its own answer size limit (Overpass: 16 MB).
- SQLite statements read columns by name (`column_index_cai`), so the OSM queries can be changed later without breaking the reader.
- The query texts now hold the OSM database queries too (`osmdb_structure`, `osmdb_bounds`, `osmdb_roads`, `osmdb_trails`, `osmdb_places`), ready for a config file.
- Tests (6 new cases in `tests/test_generate.cpp`): boxes and points, Overpass answers, the Overpass source (next server, cache, cancel, a busy server), the local OSM database (a v2 file made in the test, a junk file skipped, bounds, cancel), terrain checks (flat, steep, water, not known, through the main queue), a pick-up that skips wet spots.

## Build 84: the build on the user screens; Generate core, part 3: leg contents and v3's Medevac scenarios
- The running build is always visible on the end user screens: at the foot of the Mission-X window's rail ("v4.0.0 / build 84", "b84" when the rail is narrow; the full text with the git SHA and build time in its tooltip) and in the status bar's idle line ("Ready - Mission-X v4.0.0 build 84"). `info::short_version_text_cai`.
- v3's Medevac data in v4: `assets/generate/medevac.json`, made from the v3 template (template_blank_4_ui.xml, v26.11.1) by `tools/convert_v3_medevac.py`: the 6 accident scenarios (Main road crash, Truck accident, Rural road accident, School bus accident, Mountain trail rescue, Busy shift 2-3 calls) with their stories and weights, the 4 OSM filters (main road, rural road, town road, trail), the 13 accident scenes (19 variants, mirrored ones included) and the 28 object pools. Copied next to the plugin (`assets/generate/`) by CMake. `scenario_data`: read it, pick a scenario by id or by weight (only those for the plane), place a scene around the spot lined up with the road (v3's "{vec}+bearing|distance", the heading spread and the "optional=N%" chance).
- A scenario's roads / trails reach the searches: the local OSM database gets v3's "c.name in (...)" filter (only safe names), Overpass gets the classes in its query; a spot now carries the road's direction there (from mx_way_pick_node, or from the road's points on Overpass).
- `leg_builder`: a leg from its place: the task (land or hover for helicopters, with a 150 m landing area at a road spot, 300 m at a hospital or heliport, 1 km at an airport; on the ground within 1.5 km of the airport for planes), the target (task, name, ICAO), three messages (start, 2 nm before through a trigger, done), and the 3D objects (the accident scene at a pick-up, an ambulance at the hospital). The message texts are named texts (`leg_pickup_start` ...) with {name}, {detail}, {story}, {scenario}, so they can be reworded later. `new_generated_mission_cai`: the mission around the legs. Inventory waits for the v4 mission model.
- Tests (4 new cases): the Medevac data (every scene and pool used is there), scenario picking by weight and the scene placement, the classes in both OSM sources and the road's direction, and a generated Medevac mission (pick-up with its scene, hospital, back to base) that passes the schema and checks 3-7.

## Build 85: Generate a mission (Medevac, Cargo), the next legs built in flight
- The Generate page (the rail's Generate, the Home tile): Medevac (a scenario from v3's list, or any by weight; for helicopters) or Cargo (1 to 6 deliveries; airports that suit your plane); how the next leg comes: built on the way (about 5 nm before the target, the default) or only after you finish the leg (opt-in); "Show the next leg before I get there" (on). The mission starts where the plane is. "Generate" builds leg 1 (the status bar shows each step, with Cancel), then the review: the title, the story, the legs so far and how many follow; "Fly this mission" or "Generate again". "Go on with a generated mission": its checkpoints.
- `generated_session` (core): one generated mission from Generate to its last leg. Medevac: calls x (pick-up, hospital) + back to base, each call's scenario chosen when its pick-up is built; Cargo: the deliveries. In flight it starts the next leg as chosen, builds it (leg_builder), adds it to the running mission and saves the mission again (`saves/generated/<id>/mission.json`, the plan in `generate.json` next to it). Nothing found for a leg: that leg goes back to base and is the last. Cancel while waiting: no more legs, the mission ends.
- The engine (`mission_runner`): legs can be added while the mission is flown (`append_leg_cai`, with their messages, triggers and objects). While more legs are coming, the last leg's success does not end the mission: it waits, and the added leg starts at once. A checkpoint between two legs waits again after loading.
- The deck: while it waits for the next leg, "Getting your next call... 12 s" (Medevac) or "Getting your next delivery..." with "Cancel (end the mission here)"; the deck shows itself for it.
- A checkpoint of a generated mission goes on building its legs after "Go on" (the Generate page, or a generated mission's briefing).
- The plugin: Generate uses the X-Plane database, the local OSM files (`{plugin}/db/osm`) and Overpass (cache `{plugin}/cache/overpass`); landing spots are checked on X-Plane's thread through the main queue; the Medevac data from `assets/generate/medevac.json`.
- Tests (4 new cases): legs added to a running mission (waiting, the restore, the end), the plan file, a whole Medevac mission from Generate to its last leg (built after each leg; the saved file passes the checks), and the next leg built 5 nm before the target, hidden, then resumed from a checkpoint.

## Build 86: Generate: the full flight plan, start options, the air start, "End now"
- How the legs come (one choice on the Generate page): **Full flight plan** (the default: every leg built at Generate, leg by leg on the status bar; "Reveal one leg at a time" hides each leg, and keeps it out of the GPS, until it starts), **Dynamic, on the way** (each leg about 5 nm before the target), **Dynamic, after each leg** (the deck waits for it). Replaces build 85's "next leg" choice and "Show the next leg".
- A leg with no place is skipped and listed in the review ("Call 2 skipped: no pick-up place (...)"); a Medevac call is skipped whole. Nothing but "back to base" left: Generate fails, with the reason. Cancel while building: the page and the status bar.
- The start: **where the plane is** (default; named after the airport it is at, or "your position"), **a ramp for my plane at this airport (or the nearest one within 20 nm)**, **a ramp at this airport: ICAO**. Ramps: v3's order by plane size (helicopters: helipads first; the rules by plane type come in build 87). The review says where it starts and whether the plane will be moved; "Fly this mission" moves it to the ramp (on the ground, stopped) when it is more than 20 m away or in the air. `start_finder` (core).
- The air start (where the plane is, in the air): no move; the briefing says the first leg starts as you fly; there is no "back to start": the last leg goes to a heliport (helicopters) or an airport within 60 nm of the start, or the flight ends at the last leg and the review says why.
- "End now" on the deck (generated missions, click twice): no more legs; the mission ends as **Ended early** (a new engine result, kept in checkpoints; the deck and the end page show "Mission ended early"). The waiting line no longer has its own Cancel.
- Tests (5 new cases; build 85's updated): the full plan revealed one at a time and flown to the end, a skipped call, nothing found, the air start (home to a heliport, or the flight ends), End now and its checkpoint, and the start choices on a test database.
- fix1 (Snagar.Dev's review of the Generate page):
  - Two steps: first "What to fly" (a tile per mission type; the grid grows as types are added), then that type's choices, the flight plan and the start. The choices depend on the mission type, not on the plane flown: Medevac is for helicopters; GA uses GA airports, with an opt-in "Airports for my plane (...) instead of GA airports".
  - A bar under the page that never scrolls, with smaller buttons: Mission types / Generate (and why it cannot start), Cancel while building, Fly this mission / New choices, To the flight.
  - "Cargo" is now **GA: explore nearby airports** (v3's GA screen): 1 to 4 landings (4 by default) and the longest leg (15 to 150 nm, 62 by default); the shortest leg is two thirds of it ("Flight area: 41 to 62 nm per leg"). Leg role "Land at" with its own messages. Saved plans with "cargo" are still read. Real cargo missions come later.
  - "Flight plan" (was "The legs"), with a line that says what it is about, and four plain choices: all legs made now (the whole route shown / each leg shown when it starts), leg by leg (made on the way / made after you finish the one before).
  - Tiles keep their text inside (it wraps; what does not fit is cut): the white tile text ran onto the light page.
  - `assets/generate/` is copied next to the plugin after every build (a configure-time file list missed it), and the test app has Generate too (no terrain checks there).
- fix2:
  - The deploy into X-Plane (`deploy_plugin.cmake`, after every plugin build) copies `assets/generate/*.json` too; it was only copied into the build folder. A user's `custom_*.json` there is never touched.
  - Your own Medevac data: `assets/generate/custom_medevac.json` is read instead of `medevac.json` when it is there (`scenario_data_file_cai`). A small sync button next to the Scenario list reads it again (after editing it, no restart); the page shows "(custom_medevac.json)" when the custom file is used; the status bar says what was read.
  - One Back: the header's Back goes one step back on Generate (the review -> the choices -> the mission types) before it leaves the page; Home is the rail's. The bar's own "Mission types" and "New choices" buttons are gone.
- fix3:
  - The status bar's job line no longer jerks: the turning "|/-\\" sign sits in a box of fixed width, so the text after it stays still.
  - The window size button in the Mission-X window's header: plain expand / compress arrows drawn exactly in the middle of a square button (the "arrows-alt" glyphs sat off centre).
- fix4: where a generated mission is saved, as v3 (which wrote random/briefer):
  - One slot in the missions folder: `<missions folder>/random/mission/generated.json` (default `Custom Scenery/missionx_v4/random/mission/`), its plan next to it as `generated.plan` (not ".json", so the Missions list skips it). Each Generate replaces both. The Missions list shows it as "random/generated"; the review says where it is.
  - A checkpoint of a generated mission keeps its own copy of the mission and its plan in `saves/<checkpoint name>/` and points at that copy, so "Go on" works after the slot was replaced (the flight goes on writing its new legs there).
  - Opt-in "Keep it as its own mission pack" on the review: a copy in `<missions folder>/<mission id>/mission/<mission id>.json` (the v4 pack layout); a folder that is already there gets `_2`, `_3` ...; never replaced.
- fix5: "Last messages" (the status bar's history) is readable again in every theme: its list took the status bar's dark background under the theme's text colours; it now uses the popup's own background.

## Build 87: the notes toggle, "Zoom to the plane", the mission's targets on the map, moving the plane
- The deck's Notes button opens and closes the notes (green while they are open, as on the rail).
- The map toolbar: "Zoom to the plane": centres on the plane, and zooms in to level 11 when the map is further out (closer: the zoom stays).
- The mission's targets on the Mission-X map (not X-Plane's), opt-in: Settings > Mission map > "Show the mission's targets on the map". Drawn: the active leg's target and its areas (the pilot's map cues), a 2 nm ring around it, the other legs that may be seen (done ones grey, with their number and title), and the route from the start. Legs not shown yet stay hidden ("each leg is shown when it starts", dynamic legs not made yet). A map button and the command `missionx_v4/toggle_map_targets` hide and show them.
- Moving the plane from the map, opt-in (for everyone for now): Settings > Mission map > "Allow moving the plane from the map". Click a target (or long-press any point; without the option a long press still copies the position): a card with three moves, each confirmed by a second click: on the ground; above it; 2 nm before it (on the way in from the previous target, or from the plane, heading at it). The air moves use an approach height above the ground (Settings: 1000 ft planes, 500 ft helicopters; the terrain is probed there; not known: the ground under the plane), keep a speed that flies (the plane's, at least 80 kt planes / 30 kt helicopters) and pause X-Plane. "Copy the position" is on the card too.
- A move during a mission goes to the log and the flight's events ("moved by the pilot ..."); the stats database records it once Stats is ported.
- Core: `engine/plane_move` (the move, testable), `sim_interface::set_paused_cai` (X-Plane: `sim/time/paused` + `sim/operation/pause_toggle`), `mission_runner::note_event_cai`; the map's long press can be taken by the host (`on_long_press`).
- Tests: `tests/test_plane_move.cpp` (where and how: on the ground, above, 2 nm before, unknown ground, speeds; on the fake sim: placed, paused, in the flight's events).

## Build 88: Overpass in Settings, failures shown and built again, the deck's questions, a countdown, a light deck
- Settings > **Generate** (new tab): the Overpass servers as v3 kept them: a row per server with **Use**, the address and **Test** (a tiny question: "200 in 380 ms", "429 too many requests"); add, remove, move up / down (they are asked in this order); **Use only the first ticked server** (v3's "lock to my pick"); **Reset settings to defaults**. When v3's `Output/preferences/missionx_pref_v3.xml` is there, the tab offers once to copy its list (v3's own pick first).
- When a server does not answer, as settings: **tries per server** (1 to 3, default 2), the **wait after "too many requests"** (429; default 5 s; Cancel still works while waiting), the **time limit for one search** (default 30 s; then the next kind of place is used). Was: each server once, 10 s, no wait. The error now lists what each server said ("did not answer (overpass-api.de: 504, ...)").
- The review shows, under each leg whose place is not the one wanted or whose source failed, why ("Overpass (OpenStreetMap): did not answer (...). An airport helipad was used instead.") with **Build again from this leg** (that leg and the ones after it are made again with a new draw; failed answers are never cached, so Overpass is asked again). Every leg has a small "build again" button. The status bar posts one warning for such a leg. The plan file keeps the notes.
- In flight (the two "leg by leg" plans): a leg with no place, or not the place wanted, is not added at once: the deck asks. The answers follow the mission type: **Use it** (the place found), **Try again**, **Try farther** (not for a hospital: the nearest one is wanted), **Skip this call** (Medevac, when another call follows), **Back to base**, and always last **End here** (ended early).
- A Medevac pick-up that fell back to an airport or heliport: no accident scene; an ambulance waits 60 m from the target (a safe spot comes in build 89) and the messages fit ("The patient was brought to ... land next to the waiting ambulance").
- Generated missions have the target markers ("marker" and "ring_marker", as the Designer adds them). Before, the land / hover markers used the mission's first object, often a person of the accident scene, so no marker was seen.
- A **countdown** between a leg that is done and the next one, on the deck with a bar and **Next** (starts the next leg now): Medevac pick-up 40 s "Loading the patient" (10 s in a debug build), every other leg 5 s. A leg built during the countdown waits for it. Engine: `leg_countdown`, `countdown_cai`, `skip_countdown_cai`; a checkpoint does not keep it.
- The floating deck: light colours that blend with the sky (contrast at least 7:1 for every text), **Deck opacity** in Settings > Appearance (default 88%), and its height fits its content (the width stays yours). Inside the Mission-X window the deck uses that window's card colours, so it reads on its background. The deck's buttons go to a second line when they do not fit.
- Home: the Continue banner is as tall as its text and shows the leg being flown ("Leg 2 of 3: Hospital: ..."); tiles are as tall as their text needs; tiles locked during a mission are faded with a lock (the rail's items too).
- "Back to the defaults" is now "Reset settings to defaults".
- Tests (4 new cases, 2 updated): the Overpass settings (ticked servers, tries, 429, nothing ticked, the error list, v3's file, saved in the settings), the airport pick-up with its note, warning, markers and "build again", the deck's questions in flight (try again, end here), the countdown after the pick-up.
- fix1: the plugin did not compile: the Overpass settings used the settings file's path from another function; the v3 preferences file is now found from X-Plane's preferences folder where it is used. The test app's "file" no longer shadows another name (-Wshadow). The checks here now really compile the plugin and the test app files (a missing OpenGL header had hidden their errors).
- fix2 (Snagar.Dev's flight with build 88 fix1):
  - X-Plane hung after "move the plane above it" in a dynamic mission: the move (which makes X-Plane load the scenery there at once) and the pause ran inside the Mission-X window's drawing. The map now only queues the move; it runs in the next frame loop, before the flight and Generate updates. X-Plane is paused first, then the plane is placed (unpaused again if it could not be placed). Each step is written to the log before it runs ("plane move: pausing X-Plane", "placing the plane ..."), so a hang would show where.
  - Deck opacity: the floating deck has no X-Plane frame any more (X-Plane drew its own dark frame behind it, so a lower opacity only made it darker). It is dragged by its top band and resized at its edges. While the slider moves during a flight, the deck shows for 4 s, also over the Mission-X window.
  - The deck has a "Mission-X" button (opens the Mission-X window) at the start of its buttons; the header's small icon stays.
  - "Missions" (the rail, the Home tile) reads the missions folder again each time, also when that page is already open; the log says how many and how long.
- fix3: target markers float **60 ft above the ground** by default, as in v3 (`k_default_marker_agl_ft`): the land / hover target marker and every marker with no height of its own (generated or from the Designer). The landing and hover rings stay on the ground; a marker with its own height (0 too) keeps it. Test: the scene's marker heights (60 ft, the rings and a 0 ft marker on the ground).

## Build 89: objects stay for the mission, scenes off runways, the distance range, portable default objects
- A leg's 3D objects and markers now **stay until the mission ends** once their leg started (they still appear only when their leg starts, so hidden legs give nothing away). What goes with its leg: the automatic landing and hover rings, marker rings, and anything the designer set to go. The target marker (60 ft) of a done leg stays. A checkpoint brings back the kept objects of the legs already done.
  - Mission file: `"keep": "mission"` or `"leg"` on a leg's instance and on a marker (left out: an instance and a single marker stay, a ring goes). The schema has it.
  - Inspector: "stays: until the mission ends / while this leg runs" for an instance of a leg and for a marker ("(default)" marks the default, which is written as nothing).
- Generated scenes (the accident, the ambulance) keep off the places planes use, read from the airport database around the target on the Generate worker: runways (half the width + 30 m from the centre line), helipads (half the size + 15 m), ramps (20 m, and the 60 m cone in front of them, where planes taxi out; this keeps AI traffic's spots clear too). A scene in the way is moved as a whole (10, 20, 40, 60 m in 8 directions); when no place is clear it is left out. The review's note for the leg says so ("The scene was moved 20 m (it was on runway 09/27)"); a scene left out also goes to the status bar. Taxiways are not in the database (TBD). `generate/safe_spot`; helipads' size from the database (`ramp_row::size_m`).
- Generate: **distance to the calls** (Medevac, from / to, default 5 to 25 nm; the hospital stays the nearest, up to 40 nm) and **leg length** (GA, from / to, default 41 to 62 nm; was "longest leg"). Kept in the plan file (checkpoints); plans from build 88 still read. Drag, or Ctrl+click to type.
- A plane's generated leg (GA) gets the target marker too (a helicopter's land / hover task has its own).
- Default objects (the target marker, the rings) are written as `{random}/obj/...`: the random pack of the missions folder, wherever the mission pack is (a pack moved out of the missions folder lost them with `../random/obj/...`, which still works). The Designer adds them this way too; "Keep it as its own mission pack" writes old `../random/` paths this way.
- The review says plainly where a generated mission is: "Saved in your missions folder (...) as random/mission/generated.json", and the pack copy "Saved in your missions folder as <id>/mission/<id>.json".
- Tests (`tests/test_safe_spot.cpp`, 6 cases; the scene test updated): runways, helipads, ramps and their front; a scene moved aside and left out; a plane leg's marker; `{random}` paths (the missions folder's random pack, the one next to the pack); the distance range in the plan (and older plans); objects that stay, those that go, and a checkpoint that brings them back.
- fix1: generated missions can be deleted (two clicks: "Delete? click again" within 4 s); hand-made missions never get the button.
  - Where: Load a mission (the Missions list), the Designer's Open list, and Generate's "Go on with a generated mission" (checkpoints).
  - What: a mission pack of its own (`<missions>/generated_.../`): the whole folder; the one slot (`random/mission/generated.json`): that file and its `.plan` only (the random pack stays); a checkpoint: its file and its own copy of the mission (`saves/<name>/`).
  - Checks (`delete_generated_cai`, `delete_checkpoint_cai`): the mission file is read again and its id must start with `generated_`; a pack must be directly in the missions folder (never the random pack itself); a checkpoint must be in the saves folder. Refused while it is being flown (and, in the Designer, while it is open). Each delete goes to the log and the status bar; the list is read again.
  - Test: a generated pack, the slot, a hand-made pack refused, a file that only claims to be generated, a pack outside the missions folder, a checkpoint and its copy.

## Build 90: the look (D1-D3), Teal and Sand, a warmer Banana, the Flight page, Esc
- **Missions page (D1-D3):** the list and the details side by side when the window is wide enough (about 44 x the text size); a narrow window shows one page at a time, and the header's Back goes from the details to the list (one Back only). Window sizes stay as they were.
  - The list: search (title, ICAO, plane), chips (All, each category there is, Saved), rows as cards: the category colour at the left edge, a small square (the mission's picture, else its route, else the category's icon), the title in bold, one line ("KCHA → Ridge · helos · 2 legs · medium"), a "Saved" flag when a checkpoint of it is in the saves folder; a light top edge and a darker bottom edge give a raised look. Generated missions keep their delete button.
  - The details: a header with the picture (`mission.image`, from the pack's `images/` folder, read in the background with stb_image) or the route with numbered legs and target names; "Picture / Route" switches when there is a picture. The title in bold, the difficulty badge (easy green, medium orange, hard red), "by ...". Fact tiles (Start, Plane, Legs, Time, Weather, Scenery, Start state; only those with something to say; 2 to 4 a row); a long one opens below on a click. The briefing on its own card ("No briefing for this mission." when there is none, also for the Designer's placeholder). Problems and checkpoints as before. The big buttons stay at the bottom: "Move the plane to the start" (quiet) and "Start the mission" (main).
  - The route sketch never shows more than the pilot may know: a hidden leg is a grey "?" step; a generated mission made leg by leg shows "?" steps for the legs still to come ("Legs are made on the way").
  - `mission_entry` reads the details, the route, the category and the legs to come without loading the mission (`read_mission_entry_cai`).
- **Themes:** "Teal and Sand" (warm paper, white cards, deep teal, sand) is a new built-in theme. Banana is warmer: a brown-mustard rail with cream text, a honey chosen item, cream panels, amber-brown buttons. Every theme has category colours (helicopter, GA, jet, any plane, other: edges, dots and squares only, never text), the chosen row, the quiet button and the tiles. Slate's start tile is a little darker (4.5:1). A UI test checks the text contrast of every theme.
- **Flight page in the Mission-X window:** a strip of the legs (done, failed, now, to come); the "Now" line names the target ("Fly to KSFO San Francisco Intl"; was the leg's id); tiles for distance, bearing, ETA and time left, with a small sketch (the plane nose up, the target's direction); labelled buttons (Markers, Save, Details, Stop). The floating deck stays slim.
- **Esc** hides the Mission-X window while it has the keyboard; an open popup or menu closes first, and Esc in a text field only leaves the field.
- Tests: a row's details, route and category (a hidden leg, legs to come, the picture); the themes' contrast.
- fix1: GCC warned that `ui_fact_cai` (the old briefing's "label: value" line) was no longer used; removed. The checks here now compile each file fully (they only checked the syntax before, which does not report unused functions).
- fix2: the map: after a pan put the airport card aside (its tab at the right edge), a click on the same airport did not bring the card back (only its tab, or another airport). Now it does, after any zoom the click makes.

## Build 91: objects on the ground, Esc, the end of a mission, the map in flight, a slim deck
- **3D objects on the ground:** the ground under an object is found in two probes: the first from high up (it never starts under the terrain), the second from 50 m above the ground it found, at the point itself. The local frame's "down" leans away from the vertical far from its centre, so the first probe alone could land beside the point (objects floated about a metre on a road). Objects are still shown within their show distance (10 nm by default) and probed when shown; every scenery load makes every shown object probe again (in batches). Moving objects (probed all the time) come later. The plane's start and the terrain checks use the same two-step probe. The probes are in the trace log ("objects").
- **Esc** hides the Mission-X window as v3 did: a key sniffer (before the windows) on Esc going down, while the window is shown and not in VR; Esc is passed on while a text field of the window is being edited or a popup is open (they close first). Build 90's Esc read inside ImGui only worked while the window had the keyboard.
- **The end of a mission:** the Mission-X window opens (when hidden) on the Flight page with the result; Settings > Appearance "Pause X-Plane when a mission ends" (off by default) also pauses X-Plane, never in VR. In the log.
- **The map in flight:** "Flight" (the start colour) at the start of the toolbar goes back to the Flight page; colour roles: view toggles (the plane, follow, labels, the targets) light green when on, actions (zoom to the plane, focus) orange, navigation in the button colour; the group dividers are 2 px in the dim text colour with more room. A plate opened from the airport card zooms to 9.0 centred on the plane (it fitted the whole plate before: zoom 6.6); in the Designer the fit stays.
- **The floating deck is slim:** every button an icon with a tooltip (Mission-X, Map, Notes, Markers, Save, Details, End now, Stop) in one row; End now and Stop still need two clicks (the first turns the button bright yellow, its tooltip says "Click again ..."); no footer line (the pin's tooltip says how the deck hides itself). The Flight page in the Mission-X window and VR keep their labels.
- **Last messages:** a fixed warm dark panel with warm bright text (time sand, information off-white, warnings amber, errors coral), the same in every theme; each colour at least 7:1 (in the contrast test).
- **Overpass:** a failure lists each server once with a short reason ("did not answer (localhost:8080: no connection, overpass-api.de: 504)"); curl's full text stays in the log. A server written twice (another case, a trailing "/") is asked once, dropped from the list (also from an older v3 import), and "Add" says it is in the list already.
- **X-Plane's own map:** one label per place: the target's name first; a task's label at the same place (its id) is left out; another label there moves down a line. No box under the labels (it could hide what is behind).
- Tests: the short reasons, the repeated servers, one entry per server; the Last messages colours. The probe, Esc and the end of a mission run in X-Plane only.

## Build 92: ramps by plane and use, the ways to finish, "End this leg here"
- **Ramps by plane size:** helicopters: helipads, then prop and turboprop ramps away from the jet gates; GA (props, floats, turboprops) up to jet ramps, never a ramp only for heavies; jets up to the largest; airliners and heavies down to jet ramps. Used for the start ramp, every generated leg at an airport, and the map's ramp picks.
- **Ramps by use:** the ramp list reads each ramp's operation type, location type and airlines (they were in the database already: no rebuild). Airliners and heavies look for an airline gate first (location "gate", operation "airline" or a name with "term"); cargo ramps ("cargo") first for a cargo wish (ready for the cargo mission type). Placeholder: the airline (where it comes from is not decided): empty = any airline's gate; when set, its own gates first. Nothing for that use: any ramp that suits the plane. The log says which ramp and why ("generate: leg_03 parks at ramp A3: jets ramp, an airline gate (of 42 at the airport)").
- **The ramp to park at:** a generated leg at an airport (or a heliport, or back to a ramp start: that ramp) gets `"target": { ..., "park": { "lat", "lon", "heading_deg", "name" } }` in the mission file (and the schema).
- **The ways to finish:** after the last leg, when it has a ramp, the mission waits ("LAST STOP" on the deck, with the distance): park at the ramp (within 15 m, slower than 1 kt, for 5 s; no parking brake needed), park at an OpenSAM gate (placeholder: the `opensam_parked` hook; its datarefs come later; the deck says so), or "End now", which is a success then. Before the last leg is done "End now" stays "ended early". A checkpoint saved while waiting at the ramp keeps waiting.
- **"End this leg here"** on the airport card (the map in flight): a generated mission (also one flown from its own pack, or made from a template), a leg running, the plane on the ground at that airport (inside its runways' area + 150 m, or within 300 m of one of its ramps or helipads); two clicks. The next leg starts; on the last leg the mission is a success ("the last leg ended here"). Designers' own missions: not yet (how a designer allows it is to be decided).
- **"End now"** is also on the deck for a generated mission flown from its pack (no Generate session follows it).
- **How it finished** (kept for the stats): the last leg done, parked at the planned ramp, parked at an OpenSAM gate, End now, the last leg ended here, ended early, ended by the mission, failed, stopped; and how many legs ended with "End this leg here" (kept in checkpoints). In the flight's events, the log and the result on the deck.
- Tests: the size orders and heavy-only ramps, cargo / airline / the airline's own gate, "at the airport"; the generated leg's ramp (its airport only, back to a ramp start), generated missions only, the file and schema; parking (rolling does not count), End now before / after the last leg, End this leg here, the checkpoint at the ramp, no ramp = as before.

## Build 93: navigation, route shapes, object checks
- **Esc takes one step back** in the Mission-X window, the same everywhere: (1) a text field being typed in stops (the text stays: X-Plane's key sniffer takes the key, so ImGui never undoes it), (2) an open popup, combo list or menu closes, (3) one step back: the map's focus view, the mission details -> the list (one page at a time), Generate's steps (result -> settings -> what to fly; the result stays), About and Settings -> the page before, (4) on a top-level page (Home, Missions, Generate's first step, Flight, Map) the window hides. The header's Back uses the same steps (and also leaves top-level pages). Not in VR; a text field of another Mission-X window (Designer, Inspector, Map ...) keeps its Esc. In the log ("ui: Esc: ...").
- **Notes** moved from the left rail to the main window's header (next to the clock). The Designer, Inspector and Map had it in their bars already; the deck keeps its icon.
- **Generate's step bar:** "1 What to fly > 2 Settings > 3 Result". After generating, Back (or the steps) shows the settings again and the result stays (step 3) until "Generate again"; the result has "Fly this mission" and "Open in missions". The mission just generated is first in Missions with a "NEW" mark (until the next one).
- **Route shapes (GA explore):** each next airport is picked by direction, measured from the way the plane flew in: straight on (within 30 deg), a turn (left or right), back (within 60 deg of the way back). Settings: Wander 25 / 70 / 5 (the default), Straight on 70 / 28 / 2, Loop 10 / 85 / 5 with every turn to the side of the first one, Custom (three sliders 0-100); the screen shows the percentages. Kept in the settings and in the plan (a reloaded save builds the same leg). A direction with no airport gives its share to the others; 0 = never unless nothing else is left. Before (build 85): only "not within 60 deg of the way back", any other direction equally likely (straight on about 25%).
- **Not near an earlier stop:** a later airport is not within half the shortest leg of any earlier stop (the start too; a Loop's last leg may come back near the start). Soft: dropped when nothing else is left. The log line of each pick says how many were kept away and the direction picked.
- **3D object checks:** "marker" and "ring_marker" count as used by a land / hover task (the scene uses them without the task naming them); "ring_marker" only with rings. Generate adds "ring_marker" only with the first land / hover leg (GA explore with planes has none: no "never used" warning).
- **The virtual "temp" pack:** a mission file outside the missions folder (a save in the plugin folder, a test file) is also searched as if it were `<missions folder>/temp/` ("temp" is never created): `../random/obj/x.obj` finds `<missions folder>/random/obj/x.obj`. "random" and "temp" are reserved pack names (the Designer refuses them).
- The arrow between the start and the last stop on a mission row ("KPDX ? Walker") is the icon font's arrow now (the text font has no U+2192).
- Tests: the direction parts and weights (shares over 4000 draws, 0 = never, the loop's side, a weight-0 part alone), not near an earlier stop (and dropped), the loop's side from the route, the shape in the plan; the virtual pack (outside / inside / not known), reserved names; the land / hover markers used, opted-out rings, no "ring_marker" in a plane's mission. Esc, Notes and the step bar run in X-Plane only.

## Build 94: airports by size, landings by plane, distance buttons, Esc rule B
- **Airports by size (GA explore):** each airport from the database gets a size class: large (a hard runway of 2500 m or more, or airliner ramps with a hard runway of 1800 m or more), small (the longest runway under 1500 m, no airliner ramps), medium (the rest). The next airport's size is drawn first: GA (props, floats, turboprops) small 70%, medium 25%, large 5%; jets and bigger small 0, medium 40, large 60; helicopters any. A size with no airport in range gives its share away; 0 = never unless nothing else is left. Then the direction (build 93). The log line says the size drawn.
- **Landings by plane:** GA and turboprops 1-4 (Random: 40 / 40 / 15 / 5), jets and bigger 1-2 (Random: 80 / 20). "Landings" is a list: Random (the default) or a number within the plane's range. The number drawn is in the plan, the log and the mission's story on the Result step.
- **Airports follow the plane flown** (the tickbox "Airports for my plane ... instead of GA airports" is gone): the line under the leg length says the rule ("Airports for your plane (jets): a hard runway of 1200 m or more. Mostly medium and large airports."). "Any GA airfield (ignore my plane)" opts out (not shown for props, where nothing changes). The ramps follow the same plane type.
- **- / + buttons** on every distance (Generate's leg length, Medevac's distance to the calls), sized for VR; the value can still be dragged or typed (Ctrl+click). The step list: 1, 5, 10, 25, 50, 100, 500 nm; the default by plane: 5 nm GA, 50 nm jets, 100 nm airliners and heavies, 1 nm Medevac calls; the pick stays until the plane type changes. The longest leg: 150 nm for GA, 1500 nm for jets and bigger.
- **Esc rule B:** a page reached by a button on another page ("Open in missions", the Continue banner, ...) is a step: Esc goes back (as Back); a page opened from the rail (or a started mission's Flight page) is top-level: Esc hides the window. After going back, that page is top-level again.
- Tests: the size classes and weights, the pick by size (shares over 4000 draws, jets never small, only small: still found), the landings ranges and draws, the longest leg by plane.

## Build 95: Medevac "unknown exact location", the Result map
- **"Unknown exact location (search for the scene)"** (Medevac's settings, off by default; in the plan): each call's scene gets a search marker (`{random}/obj/marker01_q.obj`, 60 ft up as the other markers) 0.4-0.6 nm away in a random direction, on flat, dry ground when the terrain can be probed (8 tries; else the first point). The scene has no target marker and no rings; its 3D objects stay (the only clue). The landing rules do not change.
- **The pilot's maps and deck point at the search marker:** the Mission-X map and X-Plane's map show the target at the search marker ("... (search here)") and the marker, and no task area, rings, task line or scene objects for that leg; the route goes through the search marker; the deck's distance, bearing and ETA use it. The Designer sees everything. (No GPS is written yet; when it is, it uses the search marker too.)
- **The messages:** the start says the exact spot is not known ("Fly to the search marker and look around it"); 2 nm from the scene a vague hint, one of three, by the spot: a road ("You should be close now. Look along the road."), a trail ("... Look along the trail."), or a place ("The location should be somewhere around here."). Never who or what is there.
- **Mission format:** a leg's `"unknown_location": { "lat", "lon" }` (the search marker); in the schema; the engine, the maps and the deck read it (the Designer keeps it; no editor for it yet). The search marker is a normal single marker ("search_marker").
- **The Result step's map** (the world lines, zoom, "Open on the big map" fits it on the Map page): the start; GA explore with the legs shown: the numbered stops and the route; legs hidden or made on the way: the leg distance ring. Medevac: the first call's search area drawn by hand (a marker pen: a wobbly circle or box, 5-10 nm across, two strokes, never centred on the spot, a new sketch for each result); no call yet (leg by leg): the call distance ring around the base. The later calls and the hospital are not shown.
- Tests: the search marker (distance, a wet point passed over, no terrain), the unknown leg (the marker object and marker, the start and hint texts, road / trail / place), the file and schema; the shown target, the pilot's and the Designer's map cues; the sketch (size, off-centre, two strokes, circles and boxes, a new one per seed).

## Build 96: one start for every screen, landings as radio buttons, the target off the runway
- **One start** (Generate's "Fly this mission", the Missions list's "Start the mission"): (1) the plane is moved to the start by v3's rule: a start with a heading (an exact spot: a ramp) moves the plane when it is more than 20 m away or in the air; a start without one (Generate's "where the plane is") never does. "Start where the plane is" next to Start keeps it there (not saved: each start asks). The old "Move the plane to the start" button is gone. (2) The flight starts. (3) Generate follows the flight when the mission is its current result, or when a Generate plan is next to the mission file (the generated slot, a pack saved with "Keep it as its own mission pack", which now writes the plan too): legs made on the way, End now. A checkpoint still puts the plane where it was saved (no start move).
- **The pause between legs is in the mission file:** a leg's `"wait_after": { "sec", "text" }` (schema); the runner counts it down itself. Generate writes it (pick-up 40 s "Loading the patient", hospital and others 5 s). Older files without it: Generate's countdown as before when it follows.
- **Generated starts keep the ramp's heading** in the mission file (the start rule above needs it).
- **Landings as radio buttons:** 1 2 3 4 and "Random (mostly 1 or 2)" for GA and turboprops; 1 2 and "Random" for jets and bigger. Choosing "GA: explore nearby airports" picks a number for you by the weights (40 / 40 / 15 / 5), so you know how many legs to fly; Random still draws at Generate.
- **A plane's landing target is never on the runway:** its task area's centre and its marker go over the leg's ramp to park at; without a ramp, beside the nearest runway's middle (half its width + 40 m), on the side away from the other runways. The area (1500 m) still holds the runway, so landing completes the task as before. The log says where ("leg_01 target: over the ramp New Ramp Start 156 (220 m from the airport's point)").
- The mission's end line no longer repeats itself ("mission success (last leg done)").
- Tests: wait_after (the countdown and its text, the file), the start rule (no heading, 11 m, 1 km, in the air), the target beside the runway (the offset, away from another runway, none without runways), the leg over the ramp, the ramp start's heading in the mission.

## Build 97: messages read aloud, the engine's leg messages, the Flight page's map, METAR fallback
- **Read messages aloud** (Settings > Sound, on by default): a mission message without a sound file is read with X-Plane's speech (Windows and macOS; X-Plane has no speech on Linux), "label: text". A designer marks a message `"text_only": true` (schema) to show it only. The mission's result is read too ("Mission complete.", "The mission failed.", "The mission ended.").
- **The engine's leg messages:** a leg done without its own message gets one: "Leg 1 of 2 done: Trout Lake. Next: Tieton State, 42 nm, heading 023." (the next part only when the next leg may be seen; its distance and heading from the plane then; "Leg 3 done" while more legs are coming). Shown on the deck, in the log, read aloud by the setting. Generated legs keep their own messages.
- **VR: the Flight page after a landing:** a leg done with the plane on the ground opens the Mission-X window on the Flight page (in VR only; in 2D the deck shows itself, as before).
- **The Flight page's map:** under the deck (as tall as it needs), the flight map fills the rest of the page (the Map page's features and toolbar; at least 10 lines of room). It follows the plane when a mission starts (a pan stops following, as on the Map page).
- **METAR from the nearest station:** an airport without a METAR shows "Nearest METAR: KDLS, 27 nm:" and its report (the map's weather stations, else the stations read 1 deg around it; at most 60 nm).
- **Weather requests while moving the map:** the view must stay still 1 s before its stations are asked for; an area read in the last 10 minutes is not asked again (the last 8 areas are kept, their stations shown together).
- Tests: read aloud / text only / the setting, the engine's leg message (wording, next leg, read aloud); the nearest station (distance, a station without a report, too far, the airport itself).
- **97 fix1:** (1) when a mission starts, the flight map (the Map page and the Flight page's map: the same map) centres on the plane and zooms in as "Zoom to the plane" does, and follows it (a pan or zoom of yours wins after that); (2) the map's floating cards (a plate, a fix note, the airport card, the notes card) stay inside the map's drawing area: never over its tool row or status line (pushed in, shrunk to fit); (3) no "Flight" button in the map's tool row on the Flight page itself.
- **97 fix2:** the map's status line (position, scale, zoom) was pushed up into the map by fix1's card limit (it is a floating child itself): it is drawn without the limit again, at the bottom.
- **97 fix3:** the plate cards: on the Flight page's map they are docked (the main card in the top-left corner; the profile kept in view); on the Map page they are pinned to the map again and pan away with their procedure (fix1's limit had stopped them at the top edge). The Missions list: the armed delete button ("Delete? click again") has its full width.
- **97 fix4:** (1) the Map page's pinned plate cards are cut at the map's area (they slide under the tool row and the status line, the tool row stays on top and takes the clicks). (2) Panning: the last known mouse place is kept while the mouse is briefly not known (the pan goes on from there instead of losing its start); trace lines ("ui") tell why a press did or did not pan: "map: press at x,y (on a card's area: no pan)", "pan starts (past the dead zone)", "the mouse is outside the window and its place is not known (popped out)", "press ends (after a pan / no pan; moved N px)". A popped-out window: X-Plane gives no mouse place outside it, so the pan waits until the mouse is back. (3) The Missions list: a generated mission's delete button lies over its row (bottom right; shown on hover, on the chosen row, while armed, and always in VR); the row keeps its full width.
- **97 fix5:** a crash (ImGui assert "SetCursorPos used to extend the parent") in the Missions list: after the overlaid delete button the cursor went back below the row with no item after it (the last row). An empty item follows now.
- **97 fix6:** (1) the map's navaid read took about 13.5 s (each DME looked for its VOR through the whole navaid table): the VOR next to a DME is looked up through the R-tree now (a few ms); same result (test). (2) The Flight page's map: its plate cards behave as on the Map page (pinned to the map, cut at the map area under the tool row); the docked corner of fix3 is off.
- **97 fix7:** a freeze button (snowflake) on the procedure's profile card: frozen, the card keeps the size and text it had (the map and the procedure still zoom; its place still follows the map; it never turns into an outline); click again to follow the zoom. Only for the current plate; shown only while the card is readable and the cards follow the zoom (Settings). The main card is not frozen. Test: the frozen scale stays.
- **97 fix8:** the size pin moved to where it was meant: a "pin the size" button (an "A" with a small pin; the pin is green while on) on the main card's title row and on the profile card. One shared pin: pinned, the main, top and profile cards all keep the size and text they had (the procedure still zooms; their places still follow the map; they never turn into outlines). Replaces the fix7 snowflake. Shown while the cards are readable and follow the zoom (Settings); this plate only. The title row: the icons keep a readable size (12 px or more); a short row first drops the procedure id from the title, then cuts it with "..."; when even that has no room, the tools (but close) go into a "..." menu. Fixed: the tools could sit on top of the title (the old code measured from the next line). Tests: the pinned scale; the title row fit.
- **97 fix9:** "End this leg here" is no longer on the airport card (the deck has End now; the runner keeps the code). "Flight" in the left rail has a thin green outline while a mission runs. The deck's buttons in four groups with a divider between them: [Map Notes Markers] | [Details] | [Save] | [Stop End now], the last group on the right edge (Stop first, End now last); a group that does not fit goes to the next line whole. The plate cards' title rows (folded too) are never lower than their icons (fix8 cut them). The map's Notes button is gone inside the Mission-X window (the header has one); the map's own window keeps it.
- **97 fix10:** the map toolbar in the Mission-X window had two dividers side by side (the Designer's hidden group kept its divider). The deck's dividers lost the extra gap, and the right group (Stop, End now) uses its real width (from the last frame), so it goes to the next line whole or not at all. The deck's Bearing is magnetic now (the sketch is unchanged). Test: true to magnetic.

## Build 98: target markers by distance, the search area on the flight maps

- **"Show target markers within"** (Settings > General > Flying): 2 nm (default), 5 nm or 10 nm. A leg's target markers and rings appear in X-Plane only within it. A designer's own distance (the object's `show_distance_m`, 100 m - 50 nm, unchanged format) wins; other 3D objects keep theirs (10 nm when none). A change applies at once, also during a mission (logged once). Older missions without a distance follow the setting.
- **"Unknown location" legs on the maps** (Map page, Flight page map, X-Plane's map): no star and no marker; a hand-drawn search area (red marker pen, two strokes) about 1 nm round the search ("?") marker, the same for the whole leg (its shape comes from the marker's place, so a checkpoint draws it again the same). The route line ends at the area's middle. The scene is never shown. The Designer still sees everything.
- **"Unknown location" legs on the deck:** farther than 5 nm from the search marker: Bearing (magnetic) to 10° and Distance in whole nm ("~090°", "~12 nm"), the compass sketch with the rounded bearing, no ETA. Within 5 nm: one tile, "Navigation: Assistance is inactive", no sketch.
- **"Start looking" (as v3):** once per leg, when the plane comes within the target markers' distance of the search marker: "You are near the search area. Start looking for the scene."
- Tests: the markers follow the setting and a change mid-flight, the designer's distance wins; the hint comes once; the search area cues (no star or marker, the same sketch every frame, near the marker); the rounded readout (360, not 000; off at 5 nm). The map cue test for unknown legs changed (no star now).
- **98 fix1:** a shorter deck, more map. The readouts are one line of "label value" pairs (Distance, Bearing, ETE, Time left; a pair that does not fit goes to the next line whole), in the Mission-X window on a monitor and in VR. "ETA" is now "ETE" (it is the time left to get there). The compass sits on the right, beside the readouts and the buttons (as tall as both, 3.5-4.5 text lines); the buttons keep its room free, and Stop / End now follow Save after a divider (no longer pushed to the right). The time left no longer shows twice. A thin line between the deck and the map. The window header is thinner: its buttons have 60% of the vertical padding, the page title is 2 px larger than the text (was 4), no extra space under the row (every page).
- **98 fix2:** the readouts moved out of the deck. **Flight page:** a nav bar right under the header, in an instrument look (near black, white values, dim labels, amber warnings, a teal line; the same in every built-in theme, new palette entries a custom theme may change): a turning arrow (the target from the nose, as the compass needle), then DIST, BRG (magnetic), ETE, LEFT (a timed leg). Its left end folds it; folded, a small chip on the map (arrow and distance) opens it again. **Map page:** the same numbers as a chip in the map's top-left corner (no map height lost), folded at first (arrow and distance), one click opens / folds it. Both states are remembered (`nav_bar_folded`: open at first; `nav_chip_folded`: folded at first). "Unknown location" legs: "~12 nm  ~090°" far away, "Navigation assistance is inactive" (amber; the chip folded: "off") close in. The round compass is gone; the deck lost its "NOW", "LAST STOP" and "NEXT" headings (the active leg's line starts with an arrow icon). Not tested by a test case (the UI tests do not hold the flight panel).
- **98 fix3:** the floating deck has its own button rules: one row of icons with no dividers (a button goes to the next line alone, only when the deck is too narrow) and a small gap before Stop / End now; the Mission-X window keeps its groups. The leg line's icon is a target (the nav bar's turning arrow is the only arrow).

## Build 99: the deck's description card

- **"i" on the leg line** (both decks, shown when there is text): a click opens a card above the deck's buttons with the mission's description (its briefer text) and, under "This leg", the active leg's description; a second click closes it. Closed at first. The card grows with its text up to about 9 lines, then scrolls, so the map below does not jump. The texts are read once per leg (a text file is not read every frame).
- **The leg line is one line:** a long name or title is cut with "..." (the whole text in its tooltip).
- **Messages:** the text scrolls inside a box of about 7 lines; "Next" always stays in view.
- **Designer:** a warning (Problems) when a leg's title is longer than 60 characters: the deck shows one line; longer text belongs in the leg's "description".
- Tests: the two descriptions from the runner (lines joined, none, unknown leg); the long-title warning.

## Build 100: access to the Designer screens, Donate, the build workflow

- **Access to the Designer screens** (`core/activation`, docs/DESIGNER_ACCESS.md): everything is open to everybody except the Designer screens. They open with a Designer access code: `MX-...`, bound to one e-mail address, signed with Ed25519 (Mission-X's own key pair; Shared Cockpit codes are refused). It is typed in About (e-mail and code) or read from `designer.key` in the plugin folder ("Activate from the file"); kept in the settings and checked at every start, offline. Never logged; the e-mail only masked. No "Free" / "Pro" words anywhere.
- **The 2D map cues** in a normal flight are open to everybody now.
- **About** (first in the rail), in this order: the version and the bug report line ("Designer screens: open / closed"), **Access to the Designer screens** (open for s***@... with Remove, or how to get a code: a donation, the proof to snagar.dev@protonmail.com, then Activate from the file, or the e-mail and code fields), then "Designed by Snagar.Dev" and **Donate** (PayPal or Ko-fi; it also says where to send the proof), then the libraries (Ed25519 added). No amount is stated.
- **Home:** a Donate button while the Designer screens are closed (with access: About only).
- **The closed Designer** (Outline, Inspector): the same access section (and Donate) instead of a line of text.
- **Internal build:** CMake `MX_INTERNAL=ON` (OFF by default): the Designer screens open without a code; "INTERNAL BUILD" in the version text and the log. CMake stops when it is ON in CI.
- **tools/mx_activation:** `--new-keys` (once), `--issue <seed> <e-mail> [--key-file designer.key]`, `--check`.
- **.github/workflows/build.yml:** Linux, Windows, macOS (Universal 2) from a tag (release / beta / test) or by hand; runs the tests on Linux; packs `missionx_v4-<tag>.zip`. Never internal: `-DMX_INTERNAL=OFF` on every configure, the CMake CI stop, and a check of CMakeCache.txt and of the plugin file after each build. Warns when no activation public key is set.
- Tests: a code passes for its e-mail (any case, spaces, no dashes) and fails for another e-mail, another key pair, a changed or cut code, a Shared Cockpit code; designer.key lines; the masked e-mail; hex; designer.key missing / without code= / without a public key.
- **To do once (the developer):** `mx_activation --new-keys <private seed file>`, then put the printed public key in CMakeLists.txt (`MX_ACTIVATION_PUBKEY_BUILTIN`) or the repository variable `MX_ACTIVATION_PUBKEY`. Until then a build cannot accept codes (About says so on Activate).
- **100 fix1:** the window header can show the frame rate: "FPS 42 | PC 21:52 | Sim ..." (Settings > Appearance > Mission-X window > Header shows: Frame rate (off at first), PC time, Sim time; all off: no text). The Settings tab "Generate" is now "External sources": the internet METAR switch moved here too (the map's globe button still works), then the Overpass servers. Fixed: "Programmer error: 2 visible items with conflicting ID" in that tab (the third server's Test button had the column header's ID).

## Build 101: the hidden cheat, a shorter About

- **The cheat:** a click on the "X" of "Mission-X" in About's banner (no highlight, no tooltip) opens a small card with a hidden code field. The code word, then Enter, turns it on; the same again turns it off. While on, "unknown location" legs show their real spot on the maps (Map page, Flight page map, X-Plane's map) as a small hand-drawn red X (two slightly crooked strokes, about 0.12 nm arms). Nothing else changes (the deck still says "Navigation assistance is inactive"). This X-Plane run only: never saved. The log says "cheat: on / off (this run)", never the code.
- **About:** no "Internet: curl ..., OpenSSL ..." line (the libraries list has them); "Copy for a bug report" still copies it.
- Test: the cheat adds the X's two strokes near the real spot, and they go when it is off.
- **101 fix1: where a generated leg is done.**
  - **Helicopters land precisely on a known pad** (20 m, the target marker only, no rings; a hover counts only over the pad, 15 m): an airport / heliport / oil rig: the ramp picker's helicopter choice (a helipad, else a ramp up to turboprops away from jet gates), else a point on the longest runway (its start or end 150 m in, or its centre: a seeded draw). Back to base: the picked helipad / ramp, else the start spot itself.
  - **Hospitals:** the hospital's helipad from OpenStreetMap (Overpass: `aeroway=helipad` within 250 m; the hospital query reads them too), else an X-Plane helipad within 250 m: 20 m. None known: 100 m with the rings and a warning ("No helipad is known at ...: land close to the building (within 100 m)") in the leg's start message, the leg's note on the result step, the status bar and the log.
  - Road / trail pick-ups: 150 m with the rings (unchanged). Nothing known at a place: 500 m. Every landing radius is clamped to 20-500 m (named constants in leg_builder.hpp).
  - **Planes:** done on the ground inside the airport (10 s): the airport's boundary (apt.dat) when it holds every runway's middle, else the runways' outline grown by 150 m; the 1500 m circle only when neither is known. The area is a polygon in the mission (drawn on the maps as the task area); the target marker stays over the ramp (or beside the runway).
  - The airport features read for a leg now hold the airport at the point (its boundary and its own runways).
  - Tests: every landing rule (road, hospital: OSM pad / X-Plane pad / none, airport: ramp / runway point / nothing, back to base: ramp / start spot), the 20-500 m clamp, the plane's area (no boundary, a boundary, a boundary round the terminal only), an Overpass helipad given to its hospital.

## Build 102: the header's tool row: Flight, the timer, Settings and About

- **Flight** moved from the rail to the header, right after the page title: shown while a mission runs (and on its result), lit on the Flight page, outlined in green while the mission runs; one click opens the Flight page from any page.
- **The timer chip** right after Flight: the timer that ends soonest (`mission_runner_cai::running_timers_cai()`: a task holding - "Landed: stay", "Hover: stay", "Inside: stay", "On the ground: stay" -, parked at the finish ramp, the wait after a leg, the time left on a timed leg). When it ends, the next one running takes its place. Icon and time on its own colour (white text): hold blue, green from 4 s down; wait teal, green from 4 s down; time left grey, amber under 5 min, red under 1 min. The words in the tooltip.
- **The nav bar** (Flight page) shows the same timer right after ETE: its icon, its words (cut with "..." when the bar is short) and the time, in its colour. Between legs the bar shows the timer alone; the Map page chip too.
- **Settings and About** moved from the rail to the header: after the clock and a small spacer, Settings then About (the rightmost tool, before the window's size button); lit on their page.
- The rail keeps Home, Map, Missions, Generate, Flight plan, Approaches, Stats (and the version at its foot). A narrow window: the clock text gives way first; the buttons stay.
- Test: the running timers (none before the start, a task holding with its time left, then the wait after the leg).
- **102 fix1:**
  - **A generated mission flown again from Missions** (from the start, not a checkpoint) shows its legs one at a time, as when it was generated: legs 2 and on are hidden until they start (`mission_shows_legs_one_by_one_cai`: the id starts "generated_", or the mission names the type it is based on). Hand-made missions: the designer's `hidden` per leg, as before. A checkpoint brings back what was shown.
  - **Missions page preview:** a generated mission shows the start and its first leg ("?" for the others); an "unknown location" leg shows the search marker ("Search area"), never the scene.
  - **Checkpoints:** a Delete button on each row (two clicks; each row's buttons inside the row's own ID).
  - **The window size:** every X-Plane start is the normal size; the header's size button makes it smaller for this run only, and is lit amber while smaller (tooltip says so). Appearance shows the size and "Reset the window" (no choice there).
  - **The header's icon buttons** (size, Settings, About) draw their icon in white (was the text colour: black on teal).
  - **Settings tabs:** General, Appearance, External sources, Maps ("Mission map" and "Map cues" in one tab), Sound, Designer, Database.
  - Test: the later legs of a generated mission hidden until they start (a hand-made one: shown).
- **102 fix2:** how the legs are shown on the maps is the mission's own attribute: `flight_plan.legs_shown`: `"all"` (the default) or `"one_by_one"` (each leg when it starts; legs done stay). Generated and hand-made missions follow the same rule (fix1's "is it generated?" guess is gone); a leg's `hidden` and `reveal_leg` still apply; checkpoints restore what was shown. Generate writes `"one_by_one"` when its "revealed one at a time" choice is on (the saved copy keeps it). The Missions page preview reads it too. Designer: Outline "GPS, legs on the map": a "Legs on the map: All / One by one" choice. Schema: the new optional field (an unknown value is an error). Tests: the runner (the file decides, not the id), read / write / schema.
- **102 fix3:** the default Overpass servers: overpass-api.de and maps.mail.ru (VK Maps), then kumi.systems and private.coffee as backups (not ticked). A settings file keeps its own list: External sources has "Use the default list" (two clicks) to take the new one. Under the list, a box about other services: Geofabrik Overpass (paid, with your key; a copy button for its address) and that others may need only a free registration.
- **102 fix4: checkpoints: 3 cycled slots per mission, out of the plugin folder.**
  - Where: `<missions folder>/saves/<mission id>/slot1.json .. slot3.json` (default `Custom Scenery/missionx_v4/saves/`); a generated mission's copy in `slot<N>/` next to it, replaced with its slot. They survive a plugin update. Older checkpoints (named by time, in the plugin's `saves` folder) are ignored.
  - Save fills an empty slot first, else the oldest (`k_checkpoint_slots = 3`): the slots cycle, across flights too. The Save button shows the slot written last in this flight: "Save [ ]", "Save [1]", "[2]", "[3]", "[1]" .. (the floating deck: the icon and the mark); its tooltip names the next slot and what it replaces. The status bar: "Checkpoint saved in slot N".
  - The Missions page shows each checkpoint's slot ("#2 ..."); Delete removes the slot and its copy (the next Save fills it). Deleting a generated mission deletes its checkpoints too.
  - Reserved mission pack names: random, temp, tmp, generated, saves, templates.
  - Tests: the slots (1, 2, 3, then the oldest; an emptied slot first), the button's mark, listing one mission or all, deleting a slot with its copy, a generated mission's copy beside its slot.
- **102 fix5: Medevac hospital landing.**
  - X-Plane's helipad (the nearest to the hospital, within 250 m) wins: land within 20 m, no rings.
  - Else OpenStreetMap's helipad: land within 50 m (`k_osm_pad_land_radius_m`), with the rings and "This helipad comes from OpenStreetMap and may not be in X-Plane's scenery: land within 50 m."
  - A hospital with no helipad at all is skipped: another hospital is picked, at most 2 hospitals (`k_hospital_pad_tries`). The last one tried is used anyway: within 100 m, with "No helipad is known at ..: land close to the building (within 100 m), wherever the scenery allows." The log says which hospital was skipped and why.
  - The hospital scene (the ambulance) stands 25-40 m from the helipad, off it (the keep-off check still runs); with no helipad, at the hospital.
  - No placed helipad object for now (later: a movable pad from the mx_library).
  - Tests: X-Plane's pad beats OSM's; OSM-only gives 50 m, the rings and the warning; no pad leads to another hospital, the second one is kept.
- **102 fix6: the timer stands out.**
  - The nav bar (Mission-X window): the timer's icon and words in yellow (`k_timer_label_colour`); the time keeps the timer's colour (blue / teal / green, amber and red for time left).
  - The floating deck: a dark strip with the soonest timer (yellow icon and words, a larger time on the right in its colour; the words are cut first, never the time; the tooltip has the full text). Not shown with the "Next leg in" countdown (the same wait).
  - The floating deck comes back (auto-hide) when a timer starts or another timer becomes the soonest.
- **102 fix7: Medevac land / hover rules, scene limits, object fallback, ski pistes.**
  - Mission format: `land_hover` `"hover": { "allowed": false }` = landing only (a hover does not finish the task; no hover ring on the map or in 3D; no hover-vs-land radius check). Schema and Designer ("Landing only (no hover)" in the task's inspector). Without it, as before (a hover counts, default 40 m).
  - Generated Medevac legs: a road scene: land within 300 m (`k_scene_land_radius_m`, was 150), landing only. A trail or piste scene: land within 300 m, or hover within 20 m (`k_hover_radius_m`). Hospitals, pads, ramps, runway points, the base: landing only (no hover any more on a pad).
  - The scenario's hint `"pickup": { "task": "land" | "land_hover" }` wins over the rule; an unknown value is logged and ignored. medevac.json: mountain_rescue `land_hover`.
  - The hover spot: 35 m from the scene (`k_hover_offset_m`), on the side away from its objects (the rotor wash off the people); objects all around or none: beside the way; else south. The task's centre is that spot (the 300 m landing zone around it).
  - Generated scenes only: objects pulled back to their limit from the spot: road 100 m (people and vehicles), a fire truck 50 m; trail / piste: people 50 m, vehicles 80 m. Pulled onto a runway / pad / ramp: left out. The leg note and the log say so. Hand-made and template missions keep their objects.
  - A pool's objects are tried in a shuffled order: the first one in X-Plane's library is used (asked once per object for the session, on the main thread); none: the object is left out and logged once per pool. The hospital ambulance pool: the two mx_library ambulances, plus the four RescueX ones when installed.
  - Ski pistes: `way: "piste"` (Overpass `piste:type` downhill / nordic; the OSM database's trails marked as a piste), the `piste` filter, a new "Ski slope rescue" scenario (weight 5, the mountain trail scene). Where there are no pistes, it is not picked.
  - `k_runway_point_in_m`'s comment back on its line.
  - Tests: road / trail / hint / unknown hint / hospital; the hover spot's side; trail leg 300 m + 20 m hover; a pad without hover; the limits (road, fire truck, wilderness); the pool fallback; landing only in the engine and in the mission checks.
- **102 fix8: a test that failed only in a Release build** (found by the GitHub build): "the full flight plan .. revealed one at a time" stayed 12 s at each place, but the countdown after the pick-up is 40 s in a Release build (10 s in Debug), so the next leg never started. The test now stays `k_pickup_countdown_sec` + 2 s. The plugin is unchanged.
- **102 fix9: macOS build** (found by the GitHub build): `ui/common/fields.cpp` read numbers with `std::from_chars` for a double, which Apple's C++ library does not have: it now uses our own `mx::util::parse_double_cai` (the same rules: a decimal comma, spaces, ".5", "-3"). `core/util/http.cpp`: `linux_ca_file_cai()` is built on Linux only (an "unused function" warning on macOS and Windows).
- **102 fix10: Generate remembers its choices; every mission says which build wrote it.**
  - The Generate page's choices (the mission type, the scenario, the flight plan (how the legs are made and shown), unknown exact location, the call distances, the GA choices, the start and its ICAO) are kept in the settings (`generate_last_choices`) when Generate is pressed, and come back after a restart. Before, they were in memory only: after a restart "Flight plan" was back to "the whole route is shown".
  - `choices_to_json_cai()` / `choices_from_json_cai()`: one place for the choices as JSON (generate.json uses them too; the same keys as before).
  - Mission files: `mission.made_with` (for example "v4.0.0 build 102 fix 10"), written by every save (Designer and Generate), read and kept; informative only. Schema. The file name stays `random/mission/generated.json`.
  - Tests: the choices to JSON and back (and the defaults); made_with written and read; the round-trip tests leave made_with out when comparing.
- **102 fix11: the map's airport card, a plate's fit, Generate's distance step.**
  - The airport card steps aside only during a mission (running), after a pan or zoom by hand (drag, wheel, double-click: `world_map_view_cai::hand_moves_cai()`), never with the mouse inside it. The plugin's own moves (a plate's fit, zooming in on a clicked airport, following the plane) move its anchor along, so they never count. No timer any more (`k_card_away_sec` removed: a small airport's card tucked after 1 s while a plate was open). No mission: the card never steps aside by itself. `card_steps_aside_cai()`.
  - A click on empty map does nothing (before: it closed the card). The card closes with its X or Esc.
  - The Mission-X map (with or without a mission): a plate opens on its main approach (the final approach's fixes, the runway and the room past it; the transitions left out), never zoomed out past zoom 9 (`k_plate_main_min_zoom`, `plate_main_fit_ppd_cai()`). Before: centred on the plane during a mission, else the whole plate (zoom ~7.4). The Designer fits the whole plate as before.
  - Settings > General > Generate: "Distance step" (1, 5, 10, 25, 50, 100, 500 nm; default 5 nm), for every mission and plane type (before: 1 nm for Medevac, 5 / 50 / 100 nm by plane). The step picked on the Generate page is kept with the last choices (a restart keeps it) until the mission or plane type changes.
  - Tests: the card rule (no mission, a pan, a zoom, the mouse inside, a nudge); the plate fit's lowest zoom; the step setting (default, saved, a wrong value).
- **102 fix12: no help near a Medevac scene; the map's arrow; the window size button.**
  - Mission format: a leg's `target.no_help_within_nm`: closer than this, the distance, bearing, ETE and arrow stop ("Navigation assistance is inactive"), the pilot finds the place by eye. Left out: help to the end. Schema. (JSON only for now: no Designer field yet.)
  - Generate: every Medevac scene (a road, a trail, a piste) gets 5 nm (`k_scene_no_help_nm`); hospitals, helipads, airports and the base help to the end.
  - The maps' nav chip: the arrow points the target's direction on the map (north up, the way the line goes); before it was the turn from the nose, which matched the line only when flying north. The Flight page's bar keeps the turn arrow. The tooltip says so. Once a leg, the log has the target's true and magnetic bearing and the plane's heading.
  - The window size button: the state comes from the window's real width (the closer of the normal and smaller sizes; a window resized by hand too), so the icon, the amber colour and the click agree after a restart (X-Plane brings the window back at its last size). `main_window_size` is read again (kept for the next start). `xp_window_cai::width_now_cai()`, `window_is_smaller_cai()`.
  - Tests: a scene leg has 5 nm, a hospital none; the field read and written; smaller or normal by the width.
- **102 fix13: a plate opens on its airport at zoom 9.6, on every map** (the Mission-X map and the Designer, approaches, SIDs and STARs alike): the airport in the middle of the free part of the map (the cards keep their room), the zoom reset to 9.6 for each new plate (`k_plate_open_zoom`, `plate_ppd_for_zoom_cai()`); the cards have their normal size at that zoom. Replaces fix11's main-approach fit (removed) and the whole-plate fit (zoom ~7.4).
- **102 fix14: the plate's airport really in the middle:** fix13 still shifted the airport by half the plate's card column (or the title / profile cards), which, with the airport card's own room, put the airport at the map's left edge. Now the airport is the centre of the map's free part (left of the airport card), nothing else. Test: the airport's place on screen at zoom 9.6, with the airport card open and the map elsewhere before.
- **102 fix15: plates: zoom 9, the cards' own place, auto zoom opt-out.**
  - A plate opens at zoom 9.0 (was 9.6), its airport in the middle.
  - The cards' first place is their own place on the plate's paper, even outside the view (zoom out to see them); before, they were pushed into the view, over the airport. When every card is outside, the status bar says "The plate's cards are outside the view: zoom out to see them" (once).
  - The plate card's "..." menu: "Centre and zoom on the airport when a plate opens" (on by default; settings `plate_auto_zoom`). Off: a plate (or another transition) leaves the map where it is; "Zoom to the plate" still moves it. Every map (Designer too).
  - Tests: zoom 9; auto zoom off: the map stays, the cards stay off screen, the note; "Zoom to the plate"; the setting saved and read.
- **102 fix16: a clean map for every new run** (Fly this mission, Generate, a checkpoint, a restart): the airport card closes (with its tab), any plate and shown procedures close; the view centres on the plane and follows it (as before). The layers and the plate settings stay. A new run is told by `flight_session_cai::run_number_cai()` (counts each start; the runner's address can be reused, so it is no longer the test). `map_panel_cai::reset_for_new_run_cai()`. Test: the run number counts each start, the same mission twice too.
- **102 fix17: the Night theme: the map's airport card readable.** The card's background was always near white (and its METAR box white), so the Night theme's light text was pale or unreadable and the check boxes black. A dark theme now uses the theme's card colour (and its panel colour for the METAR box); the light themes look as before.
- **102 fix18: the plate's profile right after the missed approach:** in the column layout the main card shows the profile (or the other bottom card) right after the briefing, so it is seen without scrolling; the descent table, Legs, navaids and MSA follow. The rows layout (the profile as its own card) is unchanged. Test: a wide map (the column), the profile above the descent table.

## Build 102 fix19 (2026-12-29): the Generate data folder is now `templates`

- [x] `assets/generate/` is renamed `assets/templates/`: `medevac.json` is a template (the stories,
  the 3D scenes and the rules to build a mission), not the `generated` mission it makes. Later
  templates go next to it (`cargo.json`, ...). A user's own template stays in their mission pack
  as `template.json`.
- [x] `k_medevac_data_file` is `templates/medevac.json`. `scenario_data_file_cai(file, old_file,
  from_old)`: with no `custom_medevac.json` in `templates/`, one left in the old `generate/`
  folder is used, with one warning in the log. For this build only (ROADMAP).
- [x] CMake: the copy next to the plugin, the install rule and the deploy (`TEMPLATES_DIR`).
  The Generate page's warning text and `tools/convert_v3_medevac.py` name the new folder.
- [x] Test: the template is in its new place, and the old-folder fallback.
- Git: `git mv assets/generate assets/templates`, then force-add the new folder like the old
  one (`git add -f assets/templates`). Clean build needed.

## Build 102 fix20 (2026-12-29): the template check tool

- [x] `tools/missionx_template_check`: a designer tests a template (`assets/templates/*.json`, or a
  mission pack's `template.json`). The X-Plane folder and the template file (typed, with the file
  name) at the top; the folder is found from `x-plane_install_12.txt` and can be changed at any
  time; both are remembered in `missionx_template_check.json` next to the program. Three pages:
  1. **JSON check**: the line and column of a JSON error; what the plugin would skip without a word
     (an object without a pool, a scenario without an id, chance / distance / spread out of range,
     a bad pickup task, "calls"); the references (scenes, pools, filters); unused scenes and pools.
  2. **3D objects**: every pool's files, found / found in some regions only / private / missing,
     and the pack that gives each. The library is built as X-Plane does: the enabled packs of
     `scenery_packs.ini` in order (and packs not listed yet), then X-Plane's own
     `Resources/default scenery`; EXPORT, EXPORT_EXTEND, EXPORT_BACKUP, EXPORT_RATIO,
     EXPORT_SEASON, EXPORT_EXCLUDE, REGION, PRIVATE / PUBLIC. `{random}/` is the missions folder's
     random pack.
  3. **Scene sets**: a scenario, a scene or the hospital scene; 4 random sets, each from a seed
     (type a seed to see that set again). Each object is a circle (its pool's colour, its kind's
     size: people, items, cars, big vehicles) with a heading line, on a fake road through the spot;
     hover for its name, pool, file and status; the files are listed beside. "As in X-Plane" (on):
     made by the same code as Generate (`place_scene_cai`, `cap_scene_cai`, the hover spot), so a
     missing file is replaced from its pool or left out; off: every object, missing ones ringed red.
- [x] The command line: `missionx_template_check --validate <file> [--xplane <folder>]` (exit 1 on
  an error). Built without a window when the test app is off (the CI); the CI checks the plugin's
  templates with it.
- [x] Core: `core/generate/template_check` (no UI); `placed_object.pool`. UI:
  `ui/tools/template_check_panel` (plain ImGui, run by the UI tests).
- [x] Tests: a fake X-Plane (packs, a disabled pack, a pack not listed, regions, private, exclude,
  X-Plane's own library); the JSON check; the plugin's own templates have no errors; seeds give the
  same set; the window's pages, the 4 sets, the hover tooltip and the remembered paths.
  `tests/ui_snapshot`: with MX_UI_SNAPSHOT_DIR set, a UI test saves pictures of its frames (drawn in
  software), to look at a screen without a GPU.
- Clean build needed (new files, CMake).

## Build 102 fix21 (2026-12-29): the alpha build says so

- [x] `info.hpp` `k_stage = "alpha"` ("" only for a release). Every version text carries it:
  "v4.0.0 alpha build 102 fix 21 (sha, time)": About, the status bar, the log's first line, the
  bug-report copy, `made_with` in generated missions, the template check tool.
- [x] The window title is "Mission-X (alpha)"; the rail's foot shows "alpha" ("b102.21a" when
  narrow); X-Plane's Plugin Admin shows "Mission-X (alpha): ..." (`stage_suffix_cai()`).
- [x] Home: "Alpha build: features and file formats may still change. Please report problems
  (About > Copy for a bug report)." (only while k_stage is set).
- [x] CI: a tag with "alpha" publishes a pre-release. While k_stage is set, a release tag (no kind
  word, or "release") fails with an error, so an alpha build can never be published as a release.
- [x] Test: the stage is in each version text exactly once.

## Build 102 fix22 (2026-12-30): macOS link (curl and LDAP)

- [x] The macOS plugin did not link: libcurl.a holds curl's LDAP code, which needs the system's
  libldap. CMake linked `ldap` with the mac curl (replaced by fix23).

## Build 102 fix23 (2026-12-30): macOS uses the system's curl, as v3

- [x] The Mac links the system's curl (`find_package(CURL)`, /usr/lib/libcurl.4.dylib, on every
  Mac), as Mission-X v3 does: it brings its own LDAP and TLS. The static libs/curl/libs/x64/mac
  is no longer used. Linux and Windows are unchanged.

## Build 103 (2026-12-30): the Flight plan page, phase 1 (docs/FLIGHT_PLAN_DESIGN.md)

- [x] **Core** (`core/flightplan/`): the plan (From / To / Alternate with runways, the route as
  text, cruise, departure time, the stage notes, the source, the AIRAC); JSON in
  `<missions folder>/flight_plans/<name>.json`; `current.json` (the last plan, written 2 s after a
  change and at shutdown, read at start); the saved plans list (newest first; unreadable files
  shown as such) and delete; the route parser (airports, fixes, navaids, airways, DCT, SID / STAR
  and their transitions, map points `45.532N/122.613W` and the ICAO forms, speed / level words;
  the same name in many places: the nearest wins); the X-Plane FMS export (format 1100, to
  `Output/FMS plans/`); the runway the METAR wind favours.
- [x] Airways are not walked yet (phase 4): the fix after an airway is joined directly, with a
  grey note; the .fms keeps the airway name, so X-Plane's FMS walks it.
- [x] **The page** (`ui/user/flight_plan_page`): the tool bar (New, SimBrief (later), Load, Save,
  X-Plane FMS, Map) and From / To / Alternate stay in place; runway picks ("wind"); the plane's
  name; the route as words (a word not found: red and underlined; click to edit; A- / A+, one
  waypoint per line, Copy); Direct (VFR / IFR later; "Back to your route"); Takeoff (open),
  Cruise, Descent fold, each with notes; the status line and Build a mission (later).
- [x] **In flight** the page stays open (the rail no longer locks it): New, Load, Save and Direct
  are inactive; the From runway is fixed once airborne; a yellow line says changes do not change
  the running mission; the next waypoint is lit.
- [x] **The map** (Map button, remembered): beside the plan, the route in magenta; "Bigger map"
  gives it the page below the fixed rows. An airport's card: From / To / Alternate / Add to the
  route; a navaid click: Add to the route (or its note); a right-click: Add a point here.
- [x] Plugin: the nav index is shared with the map's procedures (one copy in memory);
  `procedures_service_cai::index_cai()` / `request_index_cai()`; `nav_index_cai::places_by_ident_cai()`;
  `sim_interface_cai::plane_name_cai()` (acf_ui_name / acf_descrip and acf_ICAO).
- [x] Settings: `plan_route_size`, `plan_route_lines`, `plan_map`.
- [x] Tests: the parser, the JSON, the list, delete, the FMS text, the wind runway, the nav index
  lookup, and the page in the UI harness (plan, Save, list, export, current.json, in flight, map
  picks, focus).
- Clean build needed.

## Build 103 fix1 (2026-12-30): the plugin builds again

- [x] `xplane_sim.cpp` `plane_name_cai()`: the lambda used a local constant without a capture (GCC
  refused it) and returned a pointer into a temporary string. The constant is static now, and the
  lambda returns the text itself (cut at its first 0).
- The X-Plane files (plugin, X-Plane sim, sound, objects, data refs, window) were compiled again
  with the real X-Plane SDK headers before this zip.

## Build 103 fix2 (2026-12-30): the Flight plan page in the test app

- [x] The test app showed "coming in a later build" for Flight plan: it never made the page. (The
  plugin always makes it.)
- [x] New `ui/user/flight_plan_wiring.hpp/.cpp`: the page's connections (airport database, the
  map's nav data, METAR, plane, plans folder, FMS folder, running flight, map picks) in one place.
  `plugin.cpp` and `tools/test_app/main.cpp` both use it (about 130 lines out of `plugin.cpp`).
- [x] Test app: the page, its map picks, and `current.json` saved on exit. Plans go to
  `examples/flight_plans/` (when no missions folder is set); FMS export to
  `<X-Plane folder>/Output/FMS plans`, or `Output/FMS plans` in the current folder.
- [x] The fake sim names its plane "Fake plane (C172)". In-flight mode works with the fake plane.
- No unit test for the wiring itself: it needs the full UI library (OpenGL), which the test
  build does not make. `plugin.cpp`, the wiring and the test app were compiled with the real
  X-Plane SDK headers / GL stubs, warnings on; all tests pass (Debug and Release).
- To do in the repo: add `examples/flight_plans/` to `.gitignore`.

## Build 103 fix3 (2026-12-30): Flight plan page, first round of your notes

- [x] The rows at the top stay (toolbar, From / To / Alternate, plane line); only the part below
  scrolls, with or without the map.
- [x] "Build a mission" moved to the toolbar's right end, in green (like "Fly this mission"). It is
  on only when From and To are set and known and the route has no unknown words; its hover text
  says what is missing. The "Set From and To" line at the bottom is gone.
- [x] Runways: an empty runway is "Auto (wind)": the METAR's wind picks it (none when calm or no
  METAR). The combo shows "auto 28L"; picking a runway chooses it yourself. The plan keeps "Auto";
  the X-Plane FMS export writes the wind's runway at the time of the export.
- [x] The map opens on the plane (about 50 nm across); with no plane position, on the route.
- [x] Airport card: From / To / Alternate / + Route right after the name, above the weather.
- [x] Map bottom line: the scale bar no longer covers the coordinates (it was placed from the
  wrong spot); a map narrower than 640 px shows 4 decimals.
- [x] Route tools (A−, A+, one per line, copy, edit): on a line of their own when there is no
  room after "Make it for me", so all of them show.
- Tests: map opening, Auto runway in the FMS file, and the page in a small window
  (820 × 500, the plugin's default window size without the rail), with and without the map.
- Still open, for build 104: stage tabs, a smaller airport card at normal map size, route
  planning from the Map page, and the bigger map's layout (stages under the map).

## Build 103 fix4 (2026-12-30): two Save buttons with one ID

- [x] Flight plan: the Save row's "Save" had the same ID as the toolbar's "Save" (Dear ImGui's
  "2 visible items with conflicting ID" message). It has an ID of its own now.
- [x] UI tests: `ui_harness_cai::sweep()` moves the mouse over a grid so every item is hovered
  once, and `id_conflicts()` counts the frames where Dear ImGui found two items with one ID. The
  Flight plan tests sweep the page (small window, with the Save row open, with the map), the
  list and the in-flight view.

## Build 104 (2026-12-30): Flight plan page layout (clean build needed)

- [x] Takeoff / Cruise / Descent are tabs now (Takeoff first). A narrow column (the map beside
  it) shows a drop-down list instead; the stage chosen stays chosen when the tabs come back.
- [x] Beside the plan, the map's airport card is smaller (`k_plan_card_scale` 75%: text, icons,
  spacing), so it is narrower too. The bigger map and the Map page keep the normal card.
- [x] Bigger map: the map takes the whole width and is as tall as the window allows, with the
  stage tabs' row under it; the stages and the route follow below (scroll down). The top rows stay.
- [x] Map page: "Route planning" button (setting `plan_on_map_page`). When it is on, the map works
  as the Flight plan page's map (airport card From / To / Alternate / + Route, "Add a point here",
  the route line), with the plan's summary and "Open the plan". The Map page keeps its own view.
- `flight_plan_services::draw_map` takes `compact`; `map_panel_cai::ui_plan_draw_cai(route, compact)`.
  The page's frame work (parse, autosave, next point) is `tick_cai()`, also run from the Map page.
- Tests: tabs and the list in a narrow window (600 px), compact card flag, no ID conflicts with the
  bigger map; snapshots 7-10.

## Build 105 (2026-12-30): Flight plan map modes (clean build needed)

- [x] The toolbar's Map button is now four buttons: Off, Beside, Wide, Full (icons; the words in
  their tooltips; the navigation data line in the map icon's tooltip). Setting `plan_map_mode`
  (0-3); an old settings file's `"plan_map": true` reads as Beside.
- [x] Wide: the "Back to the plan" line and the plane line are gone, so the map is taller; the
  stage tabs stay under it, the stages and the route below (scroll down).
- [x] Full: the toolbar hides; From / To / Alternate on one fixed line (ICAO and runway, the
  name on hover; a plane icon when a mission runs) with "Exit full screen". The rail folds as on
  the Map page's focus view (rest the mouse on the edge or click); the header stays. Esc goes
  back to the mode before.
- [x] The smaller airport card (75%) in every mode of the Flight plan page (the Map page keeps
  the normal card). Its scrollbar is scaled too.
- [x] Airport card "back to the top": in the card's corner, sized and spaced from the card's own
  font; the list ends with room for it, so it never covers the last row.
- Tests: Beside / Wide / Full in the small window (820 x 500) with the ID check, Esc from Full,
  the settings migration.

## Build 105 fix1 (2026-12-30): the wheel over the Wide / Full map scrolled the page

- [x] Zooming out with the wheel over the Flight plan's Wide or Full map scrolled the page (zooming
  in looked fine only because the page was already at its top). The map now owns the wheel while
  the mouse is over it (`SetItemKeyOwner(ImGuiKey_MouseWheelY)` in `world_map_view.cpp`); the
  cards on the map and the page below it still scroll with the wheel.
- Test: a map inside a scrolling page (`test_ui_plate.cpp`): out and in zoom the map and leave
  the page still; below the map the wheel scrolls the page. It fails without the fix.

## Build 105 fix2 (2026-12-30): Wide / Full map: the route under the map

- [x] Under the Wide and Full map the route comes first (its title row shows under the map),
  then the stage tabs. Beside the plan and without the map the order stays: route, then stages.

## Build 106 (2026-12-30): Flight plan phase 2, VFR routes (clean build needed)

- [x] "Make it for me: VFR" works: up to two options, **Navaids** (VOR, VOR-DME, NDB and airports;
  no IFR fixes, no TACANs, no DME alone) and **Airports** (land airports only, hard runways
  first). The corridor is 15% of the distance (10-25 nm) each side of the line; a waypoint about
  every 40 nm, legs up to 60 nm when a point allows it. Same input, same route.
- [x] The search runs on a worker thread with the turning hourglass and Cancel; it stops after
  5 s (`k_plan_search_limit_sec`) with what it found. The first option fills the route at once;
  the other card switches to its route (cards stack when the column is narrow). The other option
  is a faint line on the map. "Back to your route" keeps the typed route.
- [x] Suggested VFR cruise altitude (the hemispheric rule, magnetic course From - To): planes
  3 000 ft above the highest airport of the route, east odd / west even thousands + 500;
  helicopters 1 500 ft above it. It fills an empty cruise altitude only; with VFR a grey line
  shows the suggestion, or a note when the altitude does not follow the rule. The ground between
  the points is not checked (the hover text says so).
- New: `core/flightplan/vfr_route` (the search, the altitude), `core/flightplan/vfr_data` (the
  candidates: nav data in memory, a database reader of the worker's own). Services
  `vfr_finder`, `helicopter`, `magnetic_variation`; `plan_airport_info::elev_ft`;
  `plan_map_point::line` / `plan_line_point::line` (the faint lines).
- "Back to your route" goes to its own line in a narrow column (it was cut).
- Tests: `tests/test_vfr_route.cpp` (corridor, legs, styles, hard runways, nothing found, Cancel,
  the altitude rule), `test_db.cpp` (candidates from the sample database), the UI test (cards,
  switch, Cancel, faint line, ID check at 820 x 500).

## Build 107 (2026-12-30): Flight plan phase 5, SimBrief (clean build needed)

- [x] The toolbar's SimBrief button fetches the pilot's latest SimBrief plan
  (`https://www.simbrief.com/api/xml.fetcher.php?userid=<Pilot ID>&json=1`, as v3 with JSON) on a
  worker thread (hourglass; the button is Cancel meanwhile; 20 s limit; answers up to 8 MB).
  No Pilot ID yet: a row under the toolbar to type it (kept in the settings). A plan that is not
  saved under a name, or changed: the first click asks "replace your plan?". Not in flight.
- [x] The plan: From / To / Alternate with SimBrief's planned runways, the route text (through
  the parser: SID / STAR), the cruise altitude, the departure time (Z, from the scheduled time),
  the AIRAC (the status line says when it is not the one of your navigation data). The Cruise
  stage shows a read-only "SimBrief" part: flight, aircraft and registration, cost index, block /
  trip / reserve fuel, payload, takeoff weight (kg or lb as the plan), top of climb wind, OAT and
  ISA deviation, the METARs. Only this small set is kept in the plan.
- [x] Settings, External sources: "SimBrief (flight plans)": on / off and the Pilot ID.
- The Pilot ID is never logged (the request logs the host, status, size and time only), never
  kept in a plan, and SimBrief's user id in the answer is not copied.
- [x] `set_stage_cai()` now also selects the tab (the tabs only followed the list before).
- [x] Wording: the map cues settings' "Pilot (Pro)" is "Pilot"; the map cues window's
  "Flight (Pro, opt-in)" is "Flight (opt-in)"; "Pro" / "Free" out of three code comments.
- [x] The old `assets/generate/` folder is not read any more (102 fix19's one-build fallback and
  its log warning are gone; only `assets/templates/` is read).
- New: `core/flightplan/simbrief.hpp/.cpp`. Service `simbrief_fetch`.
- Tests: `tests/test_simbrief.cpp` (an invented answer: fields, alternate as a list / none, an
  error answer, not JSON, no ids kept), the UI test (no Pilot ID row, "replace?", a wrong Pilot
  ID, the plan, the Cruise part, saved without the id; ID check at 820 x 500), `test_generate`.
  Also checked here, not kept anywhere: the user's SimBrief sample reads as KPDX 10L -> KSFO 28R,
  alternate KSMF 17R, FL370, 20:55 Z, AIRAC 2613, without the user id.

## Build 108 (2026-12-31): Flight plan phase 6a, Build a mission (clean build needed: schema too)

- [x] "Build a mission" opens a row under the toolbar: the start (a ramp at From for the plane,
  the default; or where the plane is now, with a warning when it is more than 3 nm from From:
  the pilot decides), "Load the route into the GPS" (opt-in), Build / Cancel. Build makes the
  mission, saves it as `<missions folder>/random/mission/flight_plan.json` (its own slot:
  Generate's generated.json stays) and opens its briefing ("Fly this mission"; "Back to the
  flight plan" and the header's Back return to the plan). Off while a mission runs.
- [x] The mission (`core/flightplan/plan_mission`, with Generate's start finder and leg
  builder): one leg From -> To, done on the ground inside To's boundary (planes) or on its pad
  (helicopters), a ramp at To for the plane (the planned ramp); title "XAL77 KPDX to KSFO" or
  "KPDX to KSFO"; a briefing from the plan (route, SID / STAR, runways, cruise, departure time,
  stage notes, SimBrief's facts and METARs; "waypoints are a suggestion"). The id starts with
  "generated_", so End now / End this leg here are offered.
- [x] The alternate: landing there during the last leg (on the ground, stopped, inside its
  boundary or its runways' outline, 5 s) ends the mission as a success, "diverted to KSMF"
  (`finish_how::diverted`). Mission file: `flight_plan.alternate` {icao, name, area}.
- [x] The GPS: `flight_plan.gps.fms_file` (relative to the mission file's folder) with
  `auto_load_to_fms`: at the start the route goes into X-Plane's own GPS / FMS
  (`XPLMLoadFMSFlightPlan`, `sim_interface::load_fms_cai`). The .fms is saved next to the mission
  (removed when the option is off). Add-on FMCs may need it loaded by hand (the hover says so).
- [x] For every mission (Generate's too): "End now" after the last leg and "End this leg here"
  on the last leg are a success only inside the destination's area (the last leg's task area: the
  airport's boundary / runways' outline, or the landing ring); outside they end early.
- Schema: `flight_plan.gps.fms_file`, `flight_plan.alternate`.
- The plan's airports: their own boundary and runways are used even when "the airport at the
  point" misses (a datum off its area).
- Titles use "to", not an arrow sign: the plugin's font (Noto Sans) has no arrow.
- Tests: `test_db` (the mission from the sample database, saved, read back, schema-checked;
  "where I am" far away; an unknown To), `test_engine` (diverted; End now / End this leg here
  outside the area), the UI test (the row, the request, the briefing opens, an error; 820 x 500,
  ID check).

## Build 108 fix1 (2026-12-31): Flight plan page, test notes

- [x] Typing in the route box: Enter (or a pasted new line) types a space. Before, the box kept a
  new line while the plan kept a space, so the box counted as "changed" at every frame and the
  route was read again many times a second while the box was open (each read asks the database
  and the SID / STAR reader). A likely cause of the Windows crash while editing (not reproduced
  here: Linux, AddressSanitizer, UB checks and bounds checks all clean). Also: while typing, the
  route is read after a 0.3 s pause (`k_route_read_pause_sec`), or when the box is left.
- [x] "One waypoint per line" and "Edit the route" are orange while on (as the window size
  toggle).
- [x] SimBrief's part is under the stage tabs, whichever tab is shown (a header that folds; open
  at first), not only in Cruise.
- [x] SimBrief's METARs go into the notes when the plan is fetched: From's in Takeoff, To's and
  the alternate's in Descent. An older METAR of the same airport there is replaced; the rest of
  the notes stays (`put_metar_in_notes_cai`).
- [x] The live METAR line in Takeoff / Descent has a "+" button: into that stage's notes (same
  rule).
- [x] Notes: a "Clear" button beside "Notes" (shown when there are notes): the first click asks
  "Clear the notes?" (orange), the second clears.
- Tests: METARs into the notes (`test_flight_plan`), typing into the route box with Backspace,
  Delete, Enter, Home / End and a long route, with the map on and off; read after the pause
  (`test_ui_flight_plan`); the harness can type (`type()`, `key()`).

## Build 108 fix2 (2026-12-31): SimBrief: Cruise notes, the map, kg and lb

- [x] Fetching a SimBrief plan writes the Cruise notes as v3 did (`cruise_info`), with the cost
  index: "TOC: FL450, wind 218/43, OAT -49 °C, ISA +8, airway Q1" and "Cost index: 10". An
  older such block there is replaced; the rest of the notes stays. SimBrief's set keeps the top of
  climb's altitude and airway too (`toc_feet`, `toc_airway`).
- [x] After a SimBrief fetch or a Load, the map goes to the plan's route (when it is shown, or
  when it is opened next), not to the plane. Words not found are left out of the line (the notes
  name them).
- [x] "Build a mission" is no longer blocked by words not found: they are left out.
- [x] SimBrief's weights show both units, the plan's first: "2298 kg (5066 lb)".
- Tests: `test_simbrief` (the Cruise notes, both units), the UI test (the notes after a fetch;
  the map goes to the route).

## Build 108 fix3 (2026-12-31): SIDs and STARs by their names

- [x] The route parser knows the SID / STAR coded designator (ICAO Annex 11, Appendix 3): the
  basic indicator (the name-code of the point where the SID ends / the STAR begins, 2-5 letters),
  the validity indicator (a digit 1-9), and the route indicator when needed (one letter, never I
  or O): MINNE5, BDEGA4, LUGEN1N (`procedure_basic_indicator_cai`).
- [x] The first / last word shaped like that, when the navigation data does not have it (another
  AIRAC than SimBrief's, or not read yet), is a SID / STAR "by its name": a grey note (not "not
  found"), its basic indicator (MINNE, BDEGA) is a waypoint on the line and in the .fms, and no
  SID / STAR line is written in the .fms (X-Plane would not find it). The stages show
  "SID: MINNE5.EASON (by its name)". Found in the data: as before (`sid_checked`, `star_checked`).
- [x] Dotted forms: "MINNE5.EASON" (SID.transition) and "MLBEC.BDEGA4" (transition.STAR) are two
  words; "KPDX/10L" at the ends is the airport; "SID" / "STAR" written as words are left out.
- A word that is a known place stays a place (a small airport like "AK5" has the same shape).
- Tests: `test_flight_plan` (the designator, the three forms of a SimBrief route, the .fms without
  SID / STAR lines, a place kept, the data's SID checked).

## Build 108 fix4 (2026-12-31): "Read as" under the route, in a box of its own

- [x] Under the route, the notes are in a box of their own: it grows up to 4.5 lines
  (`k_reading_max_lines`) and then scrolls, so many notes do not push the stage tabs off screen.
- [x] "Read as" (smaller text, 85%: `k_reading_scale`), first in the box: From, each word as it was
  read, To. SID / STAR names in bold ("SID MINNE5 (by its name, ends at MINNE)"); transitions,
  airways ("not followed") and points marked; words not found in red. The route text itself is
  never changed: the names stay as written (they pick the right procedure).
- [x] A SID / STAR read by its name: when the navigation data has a procedure at the same point
  (another revision), "Your navigation data has SID MINNE6 (same point, another revision)" with
  "Use MINNE6": only that button changes that one word of the route.
- [x] Then the words not found (red, with a warning sign), then other remarks. The airway and
  "by its name" remarks are in "Read as" only.
- Parser: each word keeps how it was read (`route_word::reading`, `detail`); `read_as_parts_cai`,
  `replace_word_cai`; `place_finder::procedures_named` (the data's SIDs / STARs at a point,
  newest first), `parsed_route::sid_in_data` / `star_in_data`.
- Tests: `test_flight_plan` (readings, "Read as" parts, the offer, the word replaced, dotted
  too), the UI test (many words not found: the box scrolls, the tabs stay; ID check).

## Build 108 fix5 (2026-12-31): route views, the table, notes

- [x] The route has three views, one button lit at a time: the words (default), the table ("one
  waypoint per line" button) and Edit. Clicking a lit button goes back to the words. Only the
  buttons change the view: clicking elsewhere keeps editing (the route is still read after a
  pause in typing, and when the box is left).
- [x] The table, in its own box (it scrolls): # | Via | Waypoint | Type | Leg nm | Total nm. From
  and To are the first and last rows; a word not found is a red row where it was written; a
  row's click moves the map there (`k_table_focus_deg`).
- [x] Edit: the text box as tall as its text wraps (2 lines at least, 5 at most), no longer the
  height of the old one-per-line view. The words view always wraps (one per line is the table).
- [x] "Read as" at the normal text size.
- [x] The stages' notes boxes are taller: 5.5 lines (`k_notes_lines`, was 3.5).
- [x] A METAR goes into the notes on one line: line breaks, returns and tabs become spaces and
  spaces are squeezed (SimBrief's METARs have line breaks inside).
- Tests: the views (Edit / table exclusive, clicking elsewhere keeps editing), the table's rows
  (order, a word not found, the SID shown in Via), a row's click moving the map, a METAR on one
  line.

## Build 108 fix6 (2026-12-31): the map and the plan, the ends' cards

- [x] The map opens on the route when the plane is farther than 50 nm from every point of it
  (`k_map_plane_near_nm`): a plan made elsewhere is in view at once. Near it (or no route): on
  the plane, as before. (The route was always drawn; the view was on the plane.)
- [x] Map toolbar: "Zoom to the flight plan" (route icon), right after "Zoom to the plane", while
  the map shows a plan (the Flight plan page; the Map page with Route planning on). It fits the
  route, the alternate and the other options, and stops following the plane.
- [x] The notes boxes wrap long lines on screen (a METAR stays one line in the text).
- [x] Build a mission: "Start" reads "Pick the starting location:".
- [x] From / To / Alternate are shaded cards with rounded corners and an icon in the title.
- Test: the map opens on a far route (UI test, ID check).

## Build 108 fix7 (2026-12-31): the Missions page in a small window, the route sketch's end

- [x] The Missions page always shows two panes: the list keeps its cards at every size and only
  gets narrower; the one-page-at-a-time mode is gone.
- [x] The briefing pane shrinks to fit: the picture/route header takes about a quarter of the
  pane's height (`k_header_height_part`, at least `k_header_min_em`); below `k_tiles_min_em` the
  Start/Plane/Legs tiles become one line ("KPDX Portland Intl · props · 1 leg"); the bottom bar's
  height comes from what it holds, and below `k_bar_stack_below_em` the start box sits above
  "Start the mission" (the note under the checkbox no longer runs out of the window).
- [x] The route sketch knows a leg's end inside an airport's outline (the middle of the polygon's
  corners, else the target's ramp) and labels it with the ICAO: a flight-plan mission shows
  "KPDX - KSFO", no "?". The same for Generate's GA missions.
- Test: the saved flight-plan mission's list entry has a known, labelled end (test_db).
- Not in a test: the Missions page layout (the UI tests do not build the user panel); checked to
  compile with all warnings.

## Build 108 fix8 (2026-12-31): the Flight plan page in a small window

- [x] The toolbar is one line: a small plan icon (its name and "changed" in the tooltip), New,
  SimBrief, a File button (save icon) with Load, Save and X-Plane FMS (a file that is there asks
  once more, the menu stays open for that click), Build a mission (green; the icon only when the
  line is short), the map modes on the right. The navigation data line is now in the map icon's
  tooltip.
- [x] From / To / Alternate: "From: Portland Intl" on the title line, the name in the theme's
  amber (`palette::name_accent`, set per theme), then the ICAO and the runway; tighter padding.
- [x] Rule: names are cut at the end ("San Francisco Int..."), never in the middle
  (`ui_text_ellipsis_cai`), the whole name in a tooltip.
- [x] Make it for me: Direct is the Direct-To sign ("D->"), its name in the tooltip.
- [x] The rail shows icons only in every small window (narrower than 64 or shorter than 36 font
  sizes); hovering shows the names.
- [x] The map's airport search box is about 10 characters wide; the search icon is after it (it
  covered the cursor).
- [x] The map beside the plan is never lower than 14 font sizes: a short window scrolls the page.
- [x] The window changed size (its toggle): the plan map fits again, so a smaller map starts
  zoomed out enough.
- Test: the small window (map height, a resize fits again, ID check); snapshot 19.

## Build 108 fix9 (2026-12-31): the Flight page's map, the search icon

- [x] The map's search icon is a button: with text it searches (as Enter: the first airport);
  with an empty box it puts the cursor in the box. Tooltip "Find: KSFO".
- [x] The Flight page: the map is never lower than 14 font sizes (`k_flight_map_keep_em`); a short
  window scrolls the page (was: no map at all below 10).
- [x] The card is tighter: smaller padding, a thinner legs strip (`k_leg_strip_em`).
- [x] A small Mission-X window (narrower than 64 or shorter than 36 font sizes): Map, Notes,
  Markers, Details and Save as icons (names in the tooltips); Stop and End now keep their text.
- [x] A fold button before the mission's title: the card shrinks to its title line (this
  session; a finished mission always shows its end).
- Not done: the map toolbar's smaller padding in a short window (it saved only a few pixels).
- Not in a test: the Flight page (the UI tests do not build the deck or the user panel); the
  files compile with all warnings.

## Build 108 fix10 (2026-12-31): the From / To / Alternate cards' colour

- [x] The cards have their own theme colours: `palette::end_card_bg` and `end_card_line` (the
  border), set in each theme, a step darker than the page (Night: a step lighter).
- [x] The amber names are darker where the card needed it, for at least 4.5:1 contrast
  (Slate 5c3300, Banana 734100, Teal and Sand 8a4f00).
- Test: snapshots of the cards in the five themes (flight_plan_20_cards_*).

## Build 108 fix11 (2026-12-31): Full mode's From / To / Alt in the card colours

- [x] Full mode: From, To and Alt are each a small rounded box in the theme's card colours
  (`end_card_bg`, `end_card_line`), on one line; a box that does not fit goes to the next line.
- [x] Hovering a box shows the airport's name in the theme's amber.
- [x] "Exit full screen" is its icon only when the line is short (it was cut off).
- Test: the Full mode snapshot (flight_plan_11_small_map_full) and the ID check.

## Build 109 (2027-01-01): Build a mission's Advanced settings

- [x] An "Advanced settings ..." button on the Build row opens a window with three tabs; a
  summary line under it says what is on. All off by default (X-Plane's own time, weight and
  weather); kept in the settings (`plan_advanced`, JSON text); "All off" resets.
- [x] Date and time: six choice cards (X-Plane's own; the plan's departure, Zulu turned into
  local time at From by its longitude; the computer's; any time, daytime unless "also the night
  hours"; an exact day and time; preferred months and part of the day). Random picks: on a
  5-minute step, made when Build is pressed.
- [x] Weight: crew (1 x 85 kg by default), SimBrief payload or your own payload (the crew is
  added), SimBrief block fuel; weight boxes take kg or lb ("187 lb"); the loads are shown.
- [x] Weather: X-Plane's own; the plan's METARs and weather sets are shown as a later build.
- [x] The mission keeps them: `info.start_time` (local), new `start.payload_kg` / `start.fuel_kg`
  (schema, reader, writer); the briefing lists them.
- [x] When any mission starts (the Missions page): its start time is set
  (`sim/time/local_date_days`, `local_time_sec`) and its payload / fuel (`m_fixed`; `m_fuel[]` by
  the tank ratios, never above the plane's capacity). Note: missions that already had a
  `start_time` (v3 style) now set it too; before, it was ignored.
- Core: `core/flightplan/plan_advanced.hpp/.cpp` (reusable by Generate).
- Tests: tests/test_plan_advanced.cpp (choices, JSON, weights, kg/lb), test_db (the built
  mission and its file), UI test (the three tabs, IDs, settings, Build sends them); snapshots 21.
- Clean build needed (headers, CMake, schema).

## Build 110 (2027-01-01): the Advanced settings on Generate

- [x] Generate has a step 3, "Advanced": 1 What to fly > 2 Settings > 3 Advanced > 4 Result.
  Step 2's bar: "Next: Advanced" and Generate (the step can be skipped); step 3's bar: Back,
  All off, Generate. The step bar and the header's Back move between the steps.
- [x] The tabs are shared (`ui/common/advanced_panel`): the Flight plan page shows them in its
  window, Generate in its step 3. Without a flight plan, "The plan's departure" and SimBrief's
  payload and fuel are greyed out ("Flight plan only").
- [x] Your fuel: a weight box (kg or lb) on both screens; SimBrief's fuel wins when chosen;
  never more than the plane holds.
- [x] Generate keeps its own Advanced settings (`generate_advanced`, apart from the Flight
  plan's). They are resolved when Generate is pressed (a random time is picked then), kept in
  generate.json (a checkpoint), put in the generated mission, and set when it starts. The Result
  step lists them ("Start: 21 Jun, 09:30 (local) · Payload 85 kg (187 lb)").
- Tests: own fuel (test_plan_advanced), the generated mission and the plan file keep the
  values (test_generate), the shared tabs without a flight plan (UI, snapshots 22, IDs).
- Not in a test: the Generate page itself (the UI tests do not build the user panel); it
  compiles with all warnings.
- Clean build needed (headers, CMake).

## Build 111 (2027-01-01): parts of the day, the Designer's Fly, Generate in a narrow window

- [x] Advanced settings: the parts of the day are four toggles (Morning 06-12, Afternoon 12-17,
  Evening 17-21, Night 21-06); several can be on, none = any hour. "Any time" and "Preferred
  months" both use them ("Also the night hours" is gone). A random start falls in one of the
  chosen parts (each 5-minute step as likely). Older settings: one part becomes one toggle;
  "any time" without the night becomes Morning + Afternoon + Evening.
- [x] The start time, payload and fuel are set in the flight session's start, so every start
  sets them: the Missions page and the Designer's Fly (was: the Missions page only).
- [x] Generate in a narrow window: the step bar keeps only the current step's name (the others
  show their number, the name in a tooltip); the bar's buttons are as wide as their text; its
  notes are cut at the end.
- Approaches: still the "coming" page (nothing to fit yet).
- Tests: the parts (test_plan_advanced: morning or night only, older settings), every start
  sets the time and weights (test_engine), the toggles' snapshot and IDs (UI).
- Clean build needed (headers).

## Build 111 fix1 (2027-01-01): the status bar, the start time in X-Plane, the Advanced settings fit

- [x] Status bar: a success clears the warnings and errors before it (a warning after it stays;
  the history keeps every line).
- [x] The start time is set as v3 did it: `local_date_days` (0..364), then `zulu_time_sec` moved
  by the difference between the wanted and the current local time (`local_time_sec` can only be
  read: build 109 gave up on it: "this sim cannot set it").
- [x] Rule: design for the smallest plugin window first; the normal size then just works.
- [x] The Advanced settings fit with nothing to scroll: the time cards are one line (icon and
  title, three columns when there is room; their words in the tooltip and under the cards for
  the chosen one), the months on one row when their names fit, no line above the tabs; the
  window stays centred (a taller tab grows both ways).
- Tests: the status board; every tab and time choice at 820 x 500 and 700 x 440 (no scrolling,
  inside the window, IDs) and Generate's step 3 in a 300 px body; snapshots 23.

## Build 111 fix2 (2027-01-01): the start time kept, the bin on every mission card

- [x] The start time: X-Plane's "Always track real date and time" (`sim/time/use_system_time`)
  put the clock back every frame. When a mission sets its time and it is on, it is turned off
  first (a status line says so). About a second later the clock is read back: kept, or a warning
  "X-Plane did not keep the start time (asked 13:45, it shows 10:26)" (and the log says which).
- [x] The Missions list: the bin is on every card, in the same place; greyed out where deleting
  here is not allowed, with the reason ("Only missions made by Generate or Build a mission can be
  deleted here..."). Generated missions wear a "Generated" pill (a new one: "NEW").
- Test: every start turns "track real date and time" off when it sets a time (test_engine).
- Not in a test: the read-back (the fake sim has no clock) and the cards (the UI tests do not
  build the user panel).

## Build 111 fix3 (2027-01-01): the plan's departure as Zulu, the direction arrow setting

- [x] "The plan's departure" is kept and set as Zulu: `start_time.zulu` (new, optional; schema,
  reader, writer); X-Plane's `zulu_time_sec` is set as it is (no time-zone guess by longitude).
  The briefing and the Result say "(Zulu)"; the read-back compares Zulu.
- [x] Settings > Flying > Direction arrow: "Map north" (default: the arrow points to the target
  as the map shows it) or "Turn (from the nose)" (a ring with a tick for the nose). A tooltip
  says it in words ("Turn left 100° (the target is behind you)").
- Tests: the departure as Zulu (test_plan_advanced), a local time stays local (test_engine).
- Clean build needed (headers, schema).

## Build 112 (2027-01-01): one logic loop with gears, "Get ready", batched probes

- [x] One logic loop (was: one every frame and one every second). Gears: once a second; every
  frame for 2 s after a worker posts a job (Generate's terrain probes); twice a second while a
  start runs. The once-a-second chores (the log, the sim clock) run inside it. Once a minute the
  log says how many ticks ran and their average time. (`core/util/loop_gears.hpp`)
- [x] An "after" queue (v3's "next flight loop" list): after N ticks, after N seconds, or once a
  condition is true (with a time to give up). (`core/util/after_queue.hpp`)
- [x] Start: a "Get ready" card (an icon by the mission's plane: helicopter, small plane,
  airliner; a pulse and a progress line; animations later), at least 1.5 s. The start runs in
  steps outside the window's drawing: the move first; the flight (and its time) once X-Plane
  shows the plane at the start (or after 3 s). The time read-back waits 1.5 s (not 60 frames).
- [x] Generate's landing-spot check asks its five places in one job (one trip to the main
  thread instead of five).
- [x] The deck in the Mission-X window has no Notes button (the window's toolbar has it).
- [x] The floating deck: fold-up / open icons (chevrons; the window icons looked like "open the
  Mission-X window"); folded, its header has its background (it was fully transparent).
- [x] A Designer warning (-Wmissing-field-initializers) after `start_time.zulu` was added.
- Tests: tests/test_loop.cpp (gears, the after queue), a spot check is one main-thread job
  (test_generate).
- Not in a test: the plugin loop, the card, the deck (they need X-Plane or the user panel).
- Note: scoring (pitch, roll, g-force) is now sampled once a second; the faster stats reading
  near touchdown comes with the stats work.
- Clean build needed (headers, CMake).

## Build 112 fix1 (2027-01-01): a generated mission starts where it was made

- [x] Start did not move the plane for a generated mission started from the Missions list: a
  "where the plane is" start was saved without a heading, and a start without a heading means
  "start wherever the plane is" (build 96). A medevac's targets are around its start, so it must
  start there.
- [x] Generate's "where the plane is" start on the ground keeps the plane's heading (the ramp
  heading for a ramp start, as before); in the air it keeps none (a flight state cannot be made
  again: it starts wherever the plane is).
- [x] Older generated files (no heading): one made on the ground (its start has an airport's
  ICAO) is moved back too; the plane keeps its own heading then (the edge case: a new place, no
  known heading).
- [x] The briefing says why a plane is not moved: "Made in the air (or away from an airport): it
  starts wherever the plane is." or "This mission starts wherever the plane is."
- Tests: test_generate (the heading on the ground, none in the air), test_engine (moved back,
  an older file, a hand-made mission is not).

## Build 112 fix2 (2027-01-01): crew buttons, the Weight tab fits, the folded deck

- [x] Crew "+" / "-": one step per click; holding does not repeat (ImGui's InputInt buttons did);
  0..20; the number can still be typed.
- [x] The Weight tab fits Generate's step 3 in the smallest window (it scrolled): Payload and
  Fuel are one line each ("Payload: [ ] Yours [100] kg"; their notes in tooltips); no SimBrief
  choices on Generate (it has no flight plan); "To load" on one line. The fit test uses a 250 px
  body (what the small window leaves).
- [x] The folded deck's header: 50% opacity by default (Settings: "Folded deck opacity", 10 to
  100%); other windows stay solid when folded. The "Deck opacity" slider's width no longer goes
  to the checkbox above it.
- [x] The deck's top-right corner: the window's fold "^" shows (the deck's green "open the
  Mission-X window" button covered it and looked like a minimize button); that button is gone
  from the header (the buttons row has it).
- Clean build needed (headers).

## Build 112 fix3 (2027-01-01): the deck's "^" shows

- [x] The window's fold "^" is drawn after the content while open: the deck paints its own
  background over the whole window, which covered the button (greyed outline, no icon).
- [x] Deck opacity: the least is 20% (Snagar's change); `k_max_deck_opacity` = 100 keeps the
  limits in one place (settings.hpp).
- Clean build needed (headers).

## Build 112 fix4 (2027-01-01): the windows drew at the right edge (fix3)

- [x] Fix3 moved the fold button after the content but left the cursor at the button's x: every
  Mission-X window drew its content from the right edge (an empty page, the rail on the right).
  The cursor goes back to the top-left before the content.

## Build 112 fix5 (2027-01-01): the start time across summer time; the nav bar's note and timer

- [x] The start time was an hour off when the sim's date moved across summer time (the log: a
  mission on day 344 started while X-Plane still had a May date: asked 16:25, it showed 15:25;
  started again with the date already in December: kept). The date is set first; the clock a
  tick later, with the new date's offset. A whole number of hours off at the read-back: the
  clock is set once more. The log shows the local time, Zulu and the offset when the clock is set.
- [x] The nav bar: "Navigation assistance is inactive" and a timer ("Loading the patient 00:04")
  are on one line (they were drawn on top of each other); the note is cut at the end, the timer
  stays whole.
- Clean build needed (headers).

## Build 113 (2027-01-01): two clocks, and a settle wait after loading (in the build 114 zip)

- [x] Two clocks by name (`core/util/clocks.hpp`): the sim clock (X-Plane seconds; stops while
  paused or loading) for the flight: tasks, countdowns, the time read-back, the settle wait. The
  OS clock (the computer's steady clock) for the pilot and the computer: the "Get ready" card's
  least time, the start steps' give-up limits, so nothing waits forever while X-Plane is paused.
- [x] A settle wait, as v3: after X-Plane loads a plane or scenery, Mission-X waits 4 sim seconds
  (setting `settle_after_load_sec`, 0-20) before it starts a mission or moves the plane from the
  map. The OS clock ends the wait after 30 s whatever happens. The "Get ready" card says
  "Waiting for X-Plane to settle..." meanwhile.

## Build 114 (2027-01-01): the mission's weather (as v3)

- [x] Advanced settings, Weather tab: X-Plane's own / Save X-Plane's (read when the mission is
  made and kept in it) / Weather sets: v3's nine X-Plane 12 sets (Clear, Few clouds, Scattered,
  Broken, Overcast, Low visibility, Foggy, Rain showers, Stormy; names to confirm) and the change
  modes, several can be on (none: any; Static by default). One set and one change mode are
  picked at random when the mission is built (Flight plan) or generated (Generate).
- [x] The mission file keeps `info.weather` (name, change_mode, values: dataref -> value text);
  the schema has it. Every start sets it a tick after the date, then change_mode and
  update_immediately. The briefing lines and Generate's summary show it.
- [x] Fits the smallest window (no scrolling; names never cut in the middle).
- Clean build needed (headers, CMake, schema).

## Build 114 fix1 (2027-01-02): the departure time, the map's tool row, Departure / Arrival, a long move

- [x] The Takeoff tab's departure is no longer an input: a line says where the start time comes
  from ("Start: 20 Dec 20:55Z (the plan's departure)", "Start: preferred months (Advanced
  settings)") with a clock button that opens the Advanced settings. The old "Sim 10:05L 17:05Z"
  beside it (the sim's clock now, not the departure) is gone. The log showed the confusion: the
  field said 08:00Z, the mission started at 08:00 local (preferred months).
- [x] The plan's departure is set in the Advanced settings ("The plan's departure" card: day and
  time, Zulu; the same controls as the exact time). SimBrief's departure keeps its date now
  ("2026-12-20T20:55Z"; it was the time alone, so "the plan's departure" never used it). An older
  plan with a time alone ("08:00") counts as today, Zulu.
- [x] The map's tool row never cuts buttons off: the search box narrows first ("ICAO"), then
  the least needed tools go behind a "..." button (the same tools in a menu). Kept longest:
  zoom in / out, the back-to-flight button, zoom to the plane / the plan, Details, ramp warnings.
- [x] "From" / "To" are "Departure" / "Arrival" everywhere (the cards, the map's airport card,
  messages, tips). The "A ramp for my plane" tip names the airport: "A ramp at Tel Aviv Ben
  Gurion (LLBG) ..." (the ICAO alone when the name is not known).
- [x] A start after a long move (the log: LLBG, 11 000 km): X-Plane loads the scenery inside the
  move call and after it, so the settle wait had started too early and the 3 s "is the plane
  there?" wait ran out on the computer's clock ("starting anyway"). Now the settle wait starts
  again after the move, and the 3 s count X-Plane seconds after it; the computer's clock only
  as the last limit (60 s).
- [x] The loop's timing log counts a tick that waited for X-Plane (a move, a load) apart: "...;
  1 waited for X-Plane (a plane move or a load), the longest 4.2 s" (it was averaged in: 182 ms).
- Clean build needed (headers, CMake).

## Build 114 fix2 (2027-01-02): the tool row knows its width; names in "..."; SimBrief's plane; map toggles

- [x] The map's tool row showed "..." with room to spare (wide map: twice the room), and cut
  "Details" off in the beside map: it learned each button's width by drawing it and kept old or
  guessed widths for the hidden ones. Now every tool declares its width from the current font,
  every frame (nothing kept): a wide window shows every tool, a narrow one hides only what
  does not fit. A test checks the declared widths against the drawn ones, nothing hidden when
  all fit, and nothing past the row's end.
- [x] The "..." menu: a line per tool with its icon and name ("Show the plane", "Follow the
  plane", "Labels", "Details: what the map shows", ...); toggles show as on / off and keep the
  menu open.
- [x] SimBrief's plane beside X-Plane's: "Plane in X-Plane: Cessna Citation X (C750) · SimBrief:
  FA8X FALCON 8X", amber with a tip when the types differ (SimBrief's fuel, payload and speeds
  are for its plane). The plan keeps SimBrief's type ("aircraft_icao"); older plans use the first
  word of the aircraft text.
- [x] The map mode buttons toggle: a click on the mode that is on hides the map; the "hide"
  button is gone (beside, wide, full). Full screen is left with Esc or its own button, as before.
- Clean build needed (headers).

## Build 114 fix3 (2027-01-02): the full-screen line on one line

- [x] The runway list was 7.5 characters wide for at most "auto 28L": it is as wide as that
  text and its arrow now (the list that opens is as wide as it needs). The ICAO field fits four
  characters. Departure, Arrival, Alternate and "Exit full screen" fit one line in the smallest
  window (the Alternate box went to a second line); the cards above get the room too.
- [x] The line decides where to break from widths worked out this frame, not the last frame's.
- Clean build needed (flight_plan_page.hpp).

## Build 114 fix4 (2027-01-02): the map's own "Flight" button is gone

- [x] The map showed its "Flight" button (build 91) during every mission on the Flight plan and
  Map pages, beside the header's "Flight" (build 102, on every page); and could show it on the
  Flight page when that page's map was drawn through the other call (no "Flight page" flag
  there). The map's button, its tool-row entry and its hook (plugin, test app) are removed: the
  header's button is the way back. The map's tool row has one button more room.
- Clean build needed (map_panel.hpp).

## Build 115 (2027-01-02): airways (IFR, part 1)

- [x] X-Plane's airways (earth_awy.dat, format 1100) are read with the fixes and navaids, from
  the same source (Custom Data or X-Plane's own), on the worker thread, and kept in memory
  (about 110 000 segments: an invented network that size reads in 0.15 s Release, 0.9 s Debug).
  The log has counts only: "nav data: ...: N fixes, N navaids, N airway segments on N airways".
- [x] The route text follows airways: "ORRCA Q120 GALLI" walks Q120 fix by fix, one-way segments
  respected. Problems: "Q120: does not join ORRCA and GALLI", "one way only: not from ... to ...",
  "no airway of that name in the navigation data", "ORRCA is not on it"; before the data is
  read: "the airways are not read (yet)" (a remark, the line goes direct).
- [x] "Read as": "Q120 (airway, 3 fixes between)"; the map, the route list and the .fms file get
  the fixes in between (the .fms names the airway for each of its fixes).
- [x] Decided for build 116: the IFR button is a menu: Low IFR / High IFR; the cruise level
  heuristics by plane type (FLIGHT_PLAN_DESIGN.md 4.3).
- Clean build needed (headers, CMake).

## Build 116 (2027-01-02): "Make it for me: IFR" (Low IFR / High IFR)

- [x] "IFR" is a menu: Low IFR (the low airways, below FL180) and High IFR (the high airways,
  from FL180), each with the level it will search at (props list Low first, jets High first).
  Helicopters: greyed out, with a note.
- [x] The level: the plan's cruise, kept within the chosen airways (Low: up to 17 000 ft; High:
  FL180 at least); none in the plan: jets FL350 over 300 nm, FL250 shorter; props 9 000 ft.
  The chosen route fills an empty cruise with that level.
- [x] On: the departure runway's SIDs whose exit fix is on a usable airway (else a direct leg to
  airway fixes within 30 nm, then 60 nm); off: the same with the arrival runway's STARs. A
  segment is usable at the chosen level (low / high), with the cruise between its floor and
  ceiling, one-way segments in their direction.
- [x] The search (A*: nm flown + 10 nm a change of airway), up to three options (20% new fixes,
  at most 30% longer than the first; twice the straight line at most), cards like VFR's
  ("130 nm · 1 airway"), the route text like SimBrief's ("TRUKN2 ORRCA Q120 GALLI ... STAR").
  5 s limit with Cancel. An invented network of 115 000 segments, 2 900 nm across: 0.1 s Release.
- [x] Nothing found says why: no airway near the departure / arrival at that level (try the other
  IFR or VFR), no route between them, no airway data.
- Clean build needed (headers, CMake).

## Build 116 fix1 (2027-01-02): IFR levels, the pilot's runway, radar vectors

- [x] The cruise level when the plan has none, in order: the plane type (jets FL350,
  turboprops FL240, pistons 9 000 ft); no higher than the route's length allows (the climb and
  the descent in 80% of it: descent 3 nm per 1 000 ft, climb 2 / 3 / 4 nm for jets / turboprops /
  pistons); the airways' band (Low: up to 17 000 ft; High: FL180 at least, "short for High IFR"
  in the menu when the length does not allow it); above the highest grid MORA on the way
  (earth_mora.dat, when the data has it); then the semicircular rule (east odd, west even
  thousands: a thousand down, or up when down is below the floor).
- [x] A level typed is never changed: the Cruise tab shows an amber hint when it breaks the rule,
  is higher than the route's length allows, or is below the grid MORA; else "Suggested IFR".
- [x] The menu shows feet below FL180 ("Low IFR · 8000"); turboprops list High first on long
  routes; helicopters: "IFR routes for helicopters are not supported by this planner".
- [x] The runway: the pilot's pick, else the wind's (Auto), goes to the IFR search (Auto used to
  search every runway's SIDs / STARs). Never another runway: without a SID from it onto the
  airways, "No SID from 28R reaches the low airways: radar vectors (ATC) to them."
- [x] No SID / STAR: the route text says "VECTORS" there (an IFR flight has ATC): "VECTORS
  PAAA1 V1 PAAA5 VECTORS"; the parser reads VECTORS (and RV) as ATC's vectors: direct on the map
  and in the .fms file, "radar vectors (ATC)" in "Read as" and on the Takeoff / Descent tabs.
- [x] A route's SID / STAR that does not serve the runway: an amber hint on the Takeoff /
  Descent tab ("ALPHA1 does not serve runway 28R: pick IFR again, or change the runway").
- [x] The grid MORA is read with the nav data (counts in the log only).
- Clean build needed (headers).

## Build 116 fix2 (2027-01-02): two ways of IFR route, no zig-zags

- [x] Two ways, both offered as cards ("Airways + direct · 470 nm · 1 airway"):
  "Airways + direct" (SimBrief's way: a direct leg off the airways to the arrival, or onto them
  when there is no SID, up to 35% of the straight line (60-250 nm), each direct nm costing 15%
  more) and "Airways only" (on the airways until 30 / 60 nm from the arrival). The best of each
  first, then the next different one; the shortest first. A route longer than 1.4 x the straight
  line says "(long)". KSFO-KTWF made NIITE4 ... BVL J154 TCH J12 TWF (685 nm) where SimBrief flies
  TRUKN2 ORRCA Q120 GALLI DCT TWF (467 nm): the direct leg was missing.
- [x] A long direct leg is written "DCT" (as SimBrief); a short one "VECTORS" (ATC).
- [x] No zig-zags: flying away from the arrival costs twice the extra distance in the search;
  a route that crosses itself, turns more than 120 degrees at a fix in mid-route, or flies away
  from the arrival for more than 10% of it is dropped. When only such routes exist: "the
  airways there only make a zig-zag: try the other IFR, VFR or Direct".
- [x] "KTWF has no STARs: radar vectors (ATC) to the approach" (it said "No STAR for 30" for an
  airport with none); the same for SIDs. The arrival runway changes the route only through its
  STARs (build 117: the approach's first fix when there is no STAR).
- [x] An invented network of 115 000 segments, 2 900 nm: both ways in 0.3 s Release.
- Clean build needed (headers).

## Build 116 fix3 (2027-01-02): distances, runways for a route, the mission's wind, METAR opt-in

- [x] The Arrival card shows its distance from the departure, the Alternate card its distance
  from the arrival (the diversion leg), after the runway field; the full-screen boxes in their
  tooltip. Worked out again at every ICAO change.
- [x] The wind for a runway, the mission's first: its weather set (Advanced: one set picked;
  several: picked at Build, so none yet); else X-Plane's real weather METAR (X-Plane's own data,
  the current time only: a past date needs a test); else X-Plane's wind around the plane
  (manual weather, XPLMGetWeatherAtLocation: "only within the surrounding region"). Online
  METARs are never used for it. The Auto tooltip names the source.
- [x] A VFR / IFR route gives each Auto runway a real one: among the SID's / STAR's runways, the
  one the wind favours (3 kt or more), else the one most aligned with the route (the runway
  number as its heading); the status line says why ("Runways: KSFO 28R (TRUKN2), KTWF 08 (most
  aligned with the arrival)"). A runway the pilot picked is never changed; one the plan picked
  follows the route when another option is chosen.
- [x] The log has a "weather check" line for each airport (the wind, its source, the runway), for
  the tests of X-Plane's real weather with a past date.
- [x] The internet METAR (aviationweather.gov) is opt-in: off by default, and an older settings
  file (with the old default, on) turns it off once. Settings: "Read the METAR from the internet".
- Clean build needed (headers).

## Build 116 fix4 (2027-01-02): the plane's airport, the METAR kept, simpler words

- [x] A small button in the Departure, Arrival and Alternate boxes puts in the airport the plane
  is at (inside its boundary, or on / near a runway: the database, looked up every 2 s). The
  full-screen line has it on the Departure box only (the line still fits the smallest window).
- [x] An empty Departure is filled from the plane's airport once, when the plane is on the
  ground there: a new plan, or the page opened; a typed departure (even an emptied one) stays.
- [x] X-Plane's METAR is kept 5 minutes per airport: the log showed the call empty for a moment
  (the runway pick read "wind 000/0 around the plane" while the page showed 07010KT). A wind of
  000/0 around the plane counts as not known.
- [x] The weather check line in the log adds the sim's day of the year and the METAR's time
  ("sim day 1, X-Plane METAR 011556Z"): the test of real weather with a past date. Snagar's
  first test: with real weather and a date two days back, X-Plane gave a METAR from the day
  before (KSFO 011556Z).
- [x] Simpler words: "Mission start time: ...", "No SID: ATC will guide you to the airways
  (vectors)", "No STAR in the route", the Auto runway tip, the IFR cruise notes ("Flying east
  (072°): IFR uses odd thousands, like 9000 or FL350"; "Too high for this distance ...";
  "Lower than the safe height over the terrain on the way ...").
- Clean build needed (headers).

## Build 116 fix5 (2027-01-02): the airways on the map

- [x] A map layer "Airways" (Details; off by default): low airways in blue, high in purple,
  from the navigation data already read for IFR. By zoom: nothing far out (a blur), the lines
  from zoom 5.5, the names (the labels button) from zoom 7, one-way arrows from zoom 8. Only
  the segments in view are drawn (1 degree squares, made when the data is read).
- [x] Options: Both / Low / High; "Show them while choosing IFR routes" (off by default): the
  chosen IFR level's airways under the route while its cards are shown, even with the layer off.
- [x] The airways the route flies are drawn thicker.
- [x] Drawing only: nothing of the data is written anywhere.
- Clean build needed (headers, CMake, settings).

## Build 116 fix6 (2027-01-02): airways: low / high you can tell apart, names that show

- [x] Low airways thin, dashed, blue; high airways thicker, solid, purple (the route's airways
  thicker still). "Low" and "High" on the layer's row in Details: the legend and the switches.
- [x] The names: one per airway in view, at the middle of its longest piece inside the map (cut
  at the map's edges), so a name stays on screen at any zoom (checked at zoom 11.5); from zoom 6
  (was 7); the name only has to fit on its piece (was: 60 px segments, which hid nearly all).
  The name's box has a border in its level's colour.
- [x] Point at a line: "Q120 · High · FL180-FL450 · one way: A to B" and its two ends.
- Clean build needed (headers).

## Build 116 fix7 (2027-01-02): airway colours you can see

- [x] Low airways green (dashed), high airways amber (solid): apart from the map's blues, the
  blue navaid symbols and the route's magenta (blue / purple were lost on the map).
- [x] "Low" / "High" on the layer's row: filled in their line's colour with white text when on,
  grey when off (blue text on the teal button could not be read).

## Build 116 fix8 (2027-01-02): highlight an airway with a click

- [x] A click on an airway's name (or within a few pixels of its line) highlights the whole
  airway in cyan, thicker, with a white edge, on top of the others; its name box filled cyan.
  Click again: off. Several at once. Navaids and procedures are above the airways: their
  clicks still go to them. On the Flight plan map a click on an airway only highlights it.
- [x] The Airways row shows "N marked"; its options list them, with "Clear highlights".
  Highlights last while X-Plane runs (not saved).
- Clean build needed (airway_layer.hpp).

## Build 117 (2027-01-02): finishing IFR

- [x] **No STAR: the IFR route ends at an approach's first fix.** The search ends at the arrival
  runway's approaches' first fixes (their IAFs) when no STAR joins the airways. The route text
  ends "... FIX [DCT] IAF" (no VECTORS at the end). The chosen option keeps its approach, and
  the Auto arrival runway becomes that approach's runway. So the arrival runway now changes
  the route at airports without STARs (e.g. KTWF).
- [x] **SID / STAR suggestions for your own route.** Takeoff tab: no SID in the route, and a SID
  of the runway ends at the route's first fix -> "Suggested SID: X" + Add (it takes the place of
  VECTORS). Descent tab: the same for a STAR that starts at the route's last fix.
- [x] **Approach hint (Descent tab).** The arrival runway's approaches, best first: ILS / GLS,
  RNAV / RNP / GPS, LOC / LDA / SDF, VOR, NDB (3 shown + "N more"). A hint only: never in the
  route or the FMS file. When the route ends at an approach's first fix, it says so.
- [x] **Transition altitude / level.** From the navigation data (the SIDs at the departure: the
  transition altitude; the STARs / approaches at the arrival: the transition level), shown on
  the Takeoff / Descent tabs. The cruise display (feet or FL) follows the departure's transition
  altitude (18000 ft when the data has none).
- Core: `ifr_request::approach_entries`, `ifr_option::approach / approach_fix`;
  `mx::nav::approach_first_fixes_cai`, `approach_rank_cai`. Services: `airport_procedures`.
- Tests: 282 core / 52 UI (Debug and Release). Invented data only.
