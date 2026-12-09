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
- **Text:** UTF-8 everywhere. Fonts must cover the characters we support.
- **No right-to-left support.** Text is always drawn left to right.
- **No FreeType for now.** ImGui's built-in font rasterizer is used. FreeType is added only if needed.

---

## 4. Shared UI parts (`ui/common/`)

- When the same UI pattern appears in a second screen, it moves to `ui/common/` as a generic function.
- Each new shared part is listed in the delivery report, for approval.
- Known shared parts so far:
  1. `ui_confirm_popup_cai(...)`: "are you sure" popup for quit, cancel and confirm.
  2. Minimize-to-header handling for every window.

---

## 5. Designer screens (Pro feature)

The Designer screen builds missions inside the X-Plane world. The world (3D view and 2D map) is the main work area, so the Designer windows must leave it visible.

### 5.1 Layout: two windows and a toolbar

1. **Outline window** (left, tall, narrow)
   - The mission tree: info, legs, objectives, tasks, triggers, messages, objects, scripts.
   - Each item shows a status icon: OK, warning or error.
   - Buttons to add, delete and reorder items.
   - A search box.
   - Can be minimized to its header, so the world is fully visible.

2. **Inspector window** (one window only)
   - Shows the fields of the item selected in the outline.
   - Selecting another item replaces its content. It never opens a second inspector.
   - It is a free window. The first time it opens, it is placed next to the outline. After that it remembers where the designer moved it.

3. **Capture toolbar** (small, floating)
   - Buttons: use plane position, use camera position, show on map, fly there, reload, save.
   - Stays usable when the outline and inspector are minimized.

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

## 6. User screens

- To be defined in the next UI/UX discussion.
- They follow all the rules above, and must work in VR (section 2.1).

---

## 7. Open items

- The user screen list and layout.
- Font choice for wide character coverage (suggested: Noto Sans).
