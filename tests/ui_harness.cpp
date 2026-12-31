// =====================================================================================
// tests/ui_harness.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 63 fix3: see ui_harness.hpp.
// =====================================================================================

#include "ui_harness.hpp"
#include <imgui_internal.h>

namespace mx::test
{

ui_harness_cai::ui_harness_cai(body_fn body, ImVec2 display) : m_body(std::move(body))
{
  IMGUI_CHECKVERSION();
  m_ctx = ImGui::CreateContext();
  ImGui::SetCurrentContext(m_ctx);
  ImGuiIO& io     = ImGui::GetIO();
  io.DisplaySize  = display;
  io.DeltaTime    = k_harness_frame_s;
  io.IniFilename  = nullptr;
  io.LogFilename  = nullptr;
  // the "renderer" takes every font texture at once (nothing is uploaded anywhere), so
  // fonts of any size work as in the app (PushFont(nullptr, size))
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  io.Fonts->AddFontDefault();
  ImGui::StyleColorsLight();
  m_mouse = ImVec2(display.x - 2.0f, display.y - 2.0f);
  io.AddMousePosEvent(m_mouse.x, m_mouse.y);
}

ui_harness_cai::~ui_harness_cai()
{
  ImGui::DestroyContext(m_ctx);
}

void ui_harness_cai::one_frame_cai()
{
  ImGui::SetCurrentContext(m_ctx);
  ImGui::GetIO().DeltaTime = k_harness_frame_s;
  ImGui::NewFrame();
  if (m_body)
    m_body();
  ImGui::Render();
  if (m_ctx->DebugDrawIdConflictsId != 0 || m_ctx->DebugDrawIdConflictsCount > 0)
    ++m_id_conflicts;
  // honour the font texture requests (no GPU: only the status changes)
  for (ImTextureData* t : ImGui::GetPlatformIO().Textures)
  {
    if (t->Status == ImTextureStatus_WantCreate)
    {
      t->SetTexID(static_cast<ImTextureID>(1));
      t->SetStatus(ImTextureStatus_OK);
    }
    else if (t->Status == ImTextureStatus_WantUpdates)
      t->SetStatus(ImTextureStatus_OK);
    else if (t->Status == ImTextureStatus_WantDestroy && t->UnusedFrames > 0)
    {
      t->SetTexID(ImTextureID_Invalid);
      t->SetStatus(ImTextureStatus_Destroyed);
    }
  }
}

void ui_harness_cai::frames(int n)
{
  for (int i = 0; i < n; ++i)
    one_frame_cai();
}

void ui_harness_cai::move(ImVec2 at)
{
  m_mouse = at;
  ImGui::SetCurrentContext(m_ctx);
  ImGui::GetIO().AddMousePosEvent(at.x, at.y);
  one_frame_cai();
}

void ui_harness_cai::click(ImVec2 at, int settle)
{
  move(at);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  one_frame_cai();
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  one_frame_cai();
  frames(settle);
}

void ui_harness_cai::double_click(ImVec2 at)
{
  click(at, 0);
  click(at, 3);
}

void ui_harness_cai::press_and_move(ImVec2 from, ImVec2 to)
{
  move(from);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  one_frame_cai();
  for (int i = 1; i <= k_harness_drag_steps; ++i)
  {
    const float t = static_cast<float>(i) / static_cast<float>(k_harness_drag_steps);
    move(ImVec2(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t));
  }
}

void ui_harness_cai::release()
{
  ImGui::SetCurrentContext(m_ctx);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  one_frame_cai();
  frames(2);
}

void ui_harness_cai::drag(ImVec2 from, ImVec2 to)
{
  press_and_move(from, to);
  release();
}

void ui_harness_cai::wheel(ImVec2 at, int steps, bool ctrl)
{
  move(at);
  if (ctrl)
  {
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
    one_frame_cai();
  }
  for (int i = 0; i < (steps < 0 ? -steps : steps); ++i)
  {
    ImGui::GetIO().AddMouseWheelEvent(0.0f, steps < 0 ? -1.0f : 1.0f);
    one_frame_cai();
  }
  if (ctrl)
  {
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
    one_frame_cai();
  }
  frames(2);
}

void ui_harness_cai::type(const char* text)
{
  for (const char* at = text; *at != '\0'; ++at)
  {
    ImGui::GetIO().AddInputCharacter(static_cast<unsigned int>(static_cast<unsigned char>(*at)));
    one_frame_cai();
  }
}

void ui_harness_cai::key(ImGuiKey pressed)
{
  ImGui::GetIO().AddKeyEvent(pressed, true);
  one_frame_cai();
  ImGui::GetIO().AddKeyEvent(pressed, false);
  one_frame_cai();
}

void ui_harness_cai::sweep(ImVec2 min, ImVec2 max, float step)
{
  for (float y = min.y; y <= max.y; y += step)
    for (float x = min.x; x <= max.x; x += step)
      move(ImVec2(x, y));
}

} // namespace mx::test
