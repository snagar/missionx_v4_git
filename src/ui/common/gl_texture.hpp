#pragma once
// =====================================================================================
// ui/common/gl_texture.hpp
// Developer: Snagar.Dev
//
// Role:
//   One RGBA texture for an ImGui image (the 3D object preview; later the mission
//   pictures). Only OpenGL 1.1 calls, so it works in X-Plane, in the GLFW test app and on
//   Windows without a GL loader. Main thread only.
//
// X-Plane: the plugin sets set_texture_hooks_cai() to XPLMGenerateTextureNumbers /
// XPLMBindTexture2d, so X-Plane's texture state stays right. Without hooks (the test app)
// plain glGenTextures / glBindTexture are used.
//
// Functions:
//   upload_cai()  - makes or refills the texture from RGBA pixels (row 0 at the top).
//   id_cai()      - for ImGui::Image (0 = none yet).
//   release_cai() - deletes it (also in the destructor).
// =====================================================================================

#include <cstdint>
#include <vector>

#include <imgui.h>

namespace mx::ui
{

using gen_texture_fn  = void (*)(int* ids, int count);
using bind_texture_fn = void (*)(int id, int unit);
void set_texture_hooks_cai(gen_texture_fn gen, bind_texture_fn bind);

// gl_texture_cai
// Role: see the file comment.
class gl_texture_cai
{
public:
  gl_texture_cai() = default;
  ~gl_texture_cai() { release_cai(); }
  gl_texture_cai(const gl_texture_cai&)            = delete;
  gl_texture_cai& operator=(const gl_texture_cai&) = delete;

  void        upload_cai(const std::vector<std::uint8_t>& rgba, int width, int height);
  ImTextureID id_cai() const { return static_cast<ImTextureID>(static_cast<std::intptr_t>(m_id)); }
  bool        valid_cai() const { return m_id != 0; }
  int         width_cai() const { return m_width; }
  int         height_cai() const { return m_height; }
  void        release_cai();

private:
  unsigned int m_id{ 0 };
  int          m_width{ 0 };
  int          m_height{ 0 };
};

} // namespace mx::ui
