#pragma once
// =====================================================================================
// tests/ui_harness.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 63 fix3: Dear ImGui without a window or OpenGL, for the UI tests. It makes an
//   ImGui context with a screen size and a font, and runs frames: the test's code runs
//   between NewFrame and Render, exactly as in the app, but nothing is drawn on a screen.
//   Mouse moves, presses, releases and the wheel are fed frame by frame (one change a frame,
//   as a real mouse does).
//
// Classes:
//   ui_harness_cai - the context, the frames and the mouse.
// =====================================================================================

#include <functional>

#include <imgui.h>

namespace mx::test
{

inline constexpr float k_harness_frame_s  = 1.0f / 60.0f;   // each frame's time
inline constexpr float k_harness_width    = 1400.0f;
inline constexpr float k_harness_height   = 900.0f;
inline constexpr int   k_harness_drag_steps = 10;           // a drag moves in this many frames

class ui_harness_cai
{
public:
  using body_fn = std::function<void()>;

  explicit ui_harness_cai(body_fn body, ImVec2 display = ImVec2(k_harness_width, k_harness_height));
  ~ui_harness_cai();
  ui_harness_cai(const ui_harness_cai&)            = delete;
  ui_harness_cai& operator=(const ui_harness_cai&) = delete;

  // n frames with the mouse where it is
  void frames(int n = 1);
  // the mouse moves (one frame)
  void move(ImVec2 at);
  // a click: move there, press, release (3 frames), then "settle" idle frames (more than the
  // double-click time, so the next click is a new one)
  void click(ImVec2 at, int settle = 30);
  // a double-click (no settle frames before it ends)
  void double_click(ImVec2 at);
  // press at "from", move to "to" in k_harness_drag_steps frames, release, then 2 frames
  void drag(ImVec2 from, ImVec2 to);
  // press at "from" and move to "to", without releasing (then release())
  void press_and_move(ImVec2 from, ImVec2 to);
  void release();
  // the wheel over "at" (steps: + zooms in, - out), one frame each; ctrl = Ctrl held (build 64)
  void wheel(ImVec2 at, int steps, bool ctrl = false);

  // 109: typing: each character in its own frame (as a person types); a key pressed and let go
  void type(const char* text);
  void key(ImGuiKey key);

  // 103 fix4: the mouse visits a grid of points in the box (one frame each), so Dear ImGui sees
  // every item hovered once; id_conflicts() then tells whether two items had the same ID
  void sweep(ImVec2 min, ImVec2 max, float step);
  [[nodiscard]] int id_conflicts() const { return m_id_conflicts; }

  [[nodiscard]] ImVec2 mouse() const { return m_mouse; }

private:
  void one_frame_cai();

  ImGuiContext* m_ctx{ nullptr };
  body_fn       m_body;
  ImVec2        m_mouse{ 0.0f, 0.0f };
  int           m_id_conflicts{ 0 };   // frames in which Dear ImGui found two items with one ID
};

} // namespace mx::test
