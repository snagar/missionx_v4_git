# Mission-X UI Guidelines

Simple English. This file is the rule book for all Mission-X windows and screens.
It works together with `CODING_STANDARD.md`.

---

## 1. Sizes

- **All windows are designed for a 1280×720 space.** This is what a 1920×1080 screen gives us when X-Plane's UI scale is 150%.
- A window must never need more than 1280×720 to be usable.
- Every window has:
  - a sensible **default size** that fits inside 1280×720,
  - a **minimum size**, below which it does not shrink,
  - **scrolling** when its content does not fit.
- Windows that are meant to be open together (for example, the Designer outline and inspector) must fit side by side inside 1280×720.
- Sizes are written in points (ImGui units), not in screen pixels, so they follow X-Plane's UI scale.
- Default and minimum sizes are given for normal text and multiplied by `theme::layout_scale_cai()` for the other text sizes.

---

## 2. VR

### 2.1 User screens
- **Every user screen must work in VR.**
- Use fixed sizes that work in VR.
- Use larger buttons and spacing, easy to hit with a VR controller.
- Do not rely on hover: tooltips may add help, but nothing important may be shown only in a tooltip.
- No pop-out windows in VR mode.

### 2.2 Designer screens
- Desktop first.
- Moving a Designer window into VR is only a window setting, so it is allowed, but we do not design or test for it.

---

## 3. Every window

- **Minimize to header:** every window has a minimize button. When minimized, only the title bar stays. The X-Plane window itself shrinks to the header height, so it does not block mouse clicks on the world below.
  - This is done once, in `ui/common/`, so all windows behave the same.
- **Remembered position and size:** each window remembers where it was and how big it was. This is saved in the settings.
- **Unsaved changes** are shown in the title bar (for example, a `*` after the name).
- **Closing with unsaved changes** asks first, using the shared "are you sure" popup.
- **Icons:** Font Awesome 5, always with a text label or a tooltip on desktop. In VR, important buttons have a text label.
- **Text sizes:** the settings' "Text size": Small 15, **Normal 17 (default)**, Large 19, Extra large 21 px body text (Noto Sans looks small, so Normal is 17). Help markers, tooltips and messages are body + 2 (`theme::help_font_size_cai()`). Badges 90% of the body size. Each window pushes its size at the start of its frame (`theme::push_text_size_cai()`); never write `style.FontSizeBase` during a frame (ImGui undoes it).
- **Text colour:** black on the light panels; text fonts are drawn heavier (`fonts::k_text_ink`, ImGui RasterizerMultiply 1.35) so thin glyphs stay dark. Secondary text is dark grey, never light grey.
- **Text size changes:** default and minimum window sizes grow by the size ratio (`theme::layout_scale_cai()`), and open windows grow or shrink when the setting changes. Windows still stay within 1280×720.
- **Text on yellow** (warnings) is dark (`theme::k_text_on_warn`), not white.
- **Text:** UTF-8 everywhere. Fonts must cover the characters we support.
- **No right-to-left support.** Text is always drawn left to right.
- **No FreeType for now.** ImGui's built-in font rasterizer is used. FreeType is added only if needed.

---

## 3.1 Units and fields

- The Designer can show lengths in **metric** (m) or **imperial** (ft), with one toggle. The file always keeps its own unit (`radius_m`, `elev_ft`, ...); fields convert when they show and when they write.
- Next to a length, the other unit is shown as a small grey hint (`40 m  = 131 ft`).
- Nautical miles stay nautical miles in both systems.
- An edit is kept when the field is left (Enter, Tab or a click elsewhere): one undo step per edit, not per key press.
- Optional true/false keys use a three-way choice, for example **Any** (key left out) / **On the ground** / **In the air**.

---

## 4. Shared UI parts (`ui/common/`)

- When the same UI pattern appears in a second screen, it moves to `ui/common/` as a generic function.
- Each new shared part is listed in the delivery report, for approval.
- Known shared parts so far:
  1. `ui_confirm_popup_cai(...)`: "are you sure" popup for quit, cancel and confirm (comes with the Designer).
  2. Minimize-to-header handling for every window (`xp_window_cai` in X-Plane, ImGui's collapse in the test app).
  3. Ported from Shared Cockpit: help markers, separator with help, badges, chips, coloured / icon buttons, status strip, text shortened in the middle, message popup, Donate button, clipboard, open link.
  4. Fields: lengths with units, numbers, texts, optional true/false.
  5. Fonts: Noto Sans Regular / Bold / Bold Italic with the icons merged in, and Font Awesome on its own; fallback: X-Plane's DejaVu Sans.

---

## 5. Designer screens (Pro feature)

The Designer screen builds missions inside the X-Plane world. The world (3D view and 2D map) is the main work area, so the Designer windows must leave it visible.

### 5.1 Layout: two windows (decided 2026-12-10, FIXES D1-D4)

1. **Outline window** (left, tall, narrow): the Designer's **main** window.
   - The Designer menu / command opens this window only.
   - Toolbar: New, Open, Save, Save as, Undo, Redo, Reload, Test fly / Stop; on the right
     Settings (units, text size) and Windows (open / close the Inspector, Missions,
     UI check; in the test app also the load report and the Fake sim).
   - The mission tree with a status icon per item: ✔ green (all required data, no
     problems), ○ grey (information still needed), ⚠ warning, ✖ error; add, delete and
     move buttons on the selected row; a search box; the problems list; the status strip.
   - The top items (Mission info, Start, Briefer, Variables, Scoring, GPS options) in two
     columns. Each section (legs, triggers, messages, 3D objects, instances) opens and
     closes (remembered); more than 8 rows scroll inside the section.
   - All Designer popups (Open, New, Save as, Discard, Unsaved changes) live here. A
     request from another window opens the outline first (one ImGui context per X-Plane
     window).
   - Can be minimized to its header, so the world is fully visible.

2. **Inspector window** (one window only), opened **on demand**
   - One click (or a double click) on an outline row selects it and opens the Inspector,
     also when the row was selected already; a click on a problem does the same. While it
     is closed the selected row shows a pencil. It remembers where it was moved.
   - Shows the fields of the selected item; selecting another item replaces its content.
   - At the bottom: where the plane and the camera are now (lat, lon, height above
     ground, heading), with copy buttons. The ✈ / 👁 capture buttons are next to the
     fields that take a position.

3. The former "Designer tools" window is gone; the map gets its own window later.

**Save as** explains that the name is a folder (`<missions folder>/<name>/mission.json`,
created when missing), lists the folders that exist (click = use the name), and refuses
reserved names: `random`, `generated`, `saves`, `templates`, and names starting with `_`.

### 5.2 Linked selection
- Selecting an item in the outline highlights it on the 2D map and in the 3D world.
- (Later) Clicking an area on the 2D map selects it in the outline.

### 5.3 Errors
- Load and check errors are shown in an error list, each with its JSON path.
- Clicking an error selects the item it belongs to in the outline.
- Each error has a "copy" button (useful for pasting into an editor or an LLM).

### 5.4 New mission
- "New mission" opens a short wizard: name, plane type, start location, first leg.
- The wizard creates the mission and hands it over to the outline.
- Power users can choose "Empty mission" and skip the wizard.

---

### 5.5 Keys and safety
- Shortcuts in any Designer window (not while typing in a field): Ctrl+S save, Ctrl+Z undo,
  Ctrl+Y or Ctrl+Shift+Z redo, Ctrl+O open, Ctrl+N new (Cmd on macOS).
- Open and New ask first when there are unsaved changes: "Save, then continue",
  "Continue without saving", "Cancel".
- Unsaved changes when the plugin stops (X-Plane quits) are written to
  `<missions folder>/_recovery/<id>_<time>.json` and logged. Nothing is lost.
- A new selection (from the problems list or the inspector) scrolls into view in the
  outline and opens its leg.
- Mockups: `docs/mockups/designer.md`.

## 6. User screens

- They follow all the rules above, and must work in VR (section 2.1): big buttons (1.6 x the
  frame height), nothing that is only shown on hover.
- **Mission-X window** (`ui/user/user_panel`, menu Plugins > Mission-X v4 > Missions, command
  `missionx_v4/missions`), one page at a time:
  - Missions: the list of the missions folder, Refresh.
  - Briefing: title, facts (written by, plane, difficulty, time, weather, scenery, start),
    the briefer text, the problems. Errors block "Start the mission".
    "Move the plane to the start": XPLMPlaceUserAtLocation (on the ground: terrain + 0.5 m;
    when the scenery there is not loaded: the start ICAO's airport, else a message).
  - Flying: the leg now and the task count, Stop.
  - End: success / fail, the end screen text, time, score, Back to the missions.
  - Settings: a **page** (`ui/common/settings_panel`, build 26), drawn in place of the
    window's content while its Settings toggle is on: the Missions window's Settings
    button and the Designer's ⚙ (lit while on); "← Back" returns. No Settings window.
    Tabs: General, Map cues (a table when wide; stacked Designer / Pilot sections in the
    narrow outline), Sound, Designer. Pro parts show only with their feature.
- **Designer start page** (build 26): while no mission is open, the outline shows a short
  explanation, New mission / Open..., and the last 5 recent missions; everything that
  edits is off until a mission is open. "Close mission" goes back to it.
- **Top-right corner:** in X-Plane the window draws its minimize button there; a panel
  that puts buttons at the top right of its first row moves them left by
  `ui_top_right_reserve_cai()` (FIXES D62).
- **Mission window** (`ui/flight/flight_panel`): opens when a mission starts. Message box
  (label in its colour, text at the help size, Next), the leg with its tasks
  (✔ done, ⏳ holding, ○ open, grey = waits for other tasks), time left, markers on/off,
  3D object count and problems, Stop / Close, "What happened" (the event lines).
- Mockups: `docs/mockups/user.md`.

---

## 7. Open items

- The user screen list and layout.

## 3D object preview (step 14b-1)

- One pane (`ui/common/object_preview`), used at the bottom of the Inspector and of the 3D
  object browser; no popup window. Everything heavy (finding, reading, drawing) is on the
  preview worker thread; the UI never waits for it ("loading..." meanwhile).
- Controls work without a mouse wheel (VR): ◀ ▶ + − Reset buttons beside drag, wheel and
  double-click.

