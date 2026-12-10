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

Done in build 11 (`missionx_20261210_build11_full.zip`): D1-D10.
Done in build 12 (`missionx_20261210_build11_full_fix1.zip`): D11-D14.

## User screens / Mission window

(none yet)

## Engine / 3D objects / sound

(none yet)

## Open questions from earlier builds (still to confirm in X-Plane)

- [ ] Q1. Minimize-to-header behaviour of the windows.
- [x] Q2. Clipboard copy on Linux (wl-copy / xclip / xsel): works (build 11 test).
- [ ] Q3. Wing span from `sim/aircraft/view/acf_size_x` (C172 should be about 11 m).
- [ ] Q4. Larger text (+2 px) visible after a proper deploy.
