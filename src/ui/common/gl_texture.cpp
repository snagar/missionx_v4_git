// =====================================================================================
// ui/common/gl_texture.cpp
// Developer: Snagar.Dev
//
// Role:
//   An RGBA texture with OpenGL 1.1 calls (see gl_texture.hpp).
// =====================================================================================

#include "ui/common/gl_texture.hpp"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#if defined(__APPLE__)
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F   // OpenGL 1.2; Windows' gl.h stops at 1.1
#endif

namespace mx::ui
{
namespace
{

create_texture_fn  g_create  = nullptr;
destroy_texture_fn g_destroy = nullptr;

GLuint gl_id_cai(ImTextureID tex)
{
  return static_cast<GLuint>(static_cast<std::intptr_t>(tex));
}

} // namespace

void set_texture_hooks_cai(create_texture_fn create, destroy_texture_fn destroy)
{
  g_create  = create;
  g_destroy = destroy;
}

void gl_texture_cai::upload_cai(const std::vector<std::uint8_t>& rgba, int width, int height)
{
  if (width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * height * 4)
    return;

  // X-Plane (ImgWindow / Panel Graphics): a new texture each time, the old one handed back
  if (g_create != nullptr)
  {
    const ImTextureID old = m_tex;
    m_tex                 = g_create(rgba.data(), width, height);
    if (old != ImTextureID{} && g_destroy != nullptr)
      g_destroy(old);
    m_width  = width;
    m_height = height;
    return;
  }

  // the test app: plain OpenGL 1.1, refilled in place when the size is the same
  const bool fresh = m_tex == ImTextureID{} || width != m_width || height != m_height;
  if (m_tex == ImTextureID{})
  {
    GLuint gl_id = 0;
    glGenTextures(1, &gl_id);
    m_tex = static_cast<ImTextureID>(static_cast<std::intptr_t>(gl_id));
  }
  glBindTexture(GL_TEXTURE_2D, gl_id_cai(m_tex));
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (fresh)
  {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
  }
  else
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
  m_width  = width;
  m_height = height;
}

void gl_texture_cai::release_cai()
{
  if (m_tex != ImTextureID{})
  {
    if (g_create != nullptr)
    {
      if (g_destroy != nullptr)
        g_destroy(m_tex);
    }
    else
    {
      const GLuint gl_id = gl_id_cai(m_tex);
      glDeleteTextures(1, &gl_id);
    }
  }
  m_tex    = ImTextureID{};
  m_width  = 0;
  m_height = 0;
}

} // namespace mx::ui
