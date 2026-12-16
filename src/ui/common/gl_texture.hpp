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
// X-Plane: the plugin sets set_texture_hooks_cai() to ImgWindow::CreateTexture /
// DeleteTexture. Our ImgWindow draws through X-Plane's Panel Graphics API, where an
// ImTextureID is a Panel Graphics texture handle, not a GL texture number: a GL number
// there crashes X-Plane (fix4). Those textures cannot be refilled, so each new picture is
// a new texture and the old one is handed back (ImgWindow destroys it a few frames later).
// Without hooks (the test app, OpenGL 3 backend) plain GL 1.1 calls are used.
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

using create_texture_fn  = ImTextureID (*)(const unsigned char* rgba, int width, int height);
using destroy_texture_fn = void (*)(ImTextureID id);
void set_texture_hooks_cai(create_texture_fn create, destroy_texture_fn destroy);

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
  ImTextureID id_cai() const { return m_tex; }
  bool        valid_cai() const { return m_tex != ImTextureID{}; }
  int         width_cai() const { return m_width; }
  int         height_cai() const { return m_height; }
  void        release_cai();

private:
  ImTextureID  m_tex{};    // the hook's handle, or a GL texture number
  int          m_width{ 0 };
  int          m_height{ 0 };
};

} // namespace mx::ui
