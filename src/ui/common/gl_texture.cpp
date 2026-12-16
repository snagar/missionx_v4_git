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

gen_texture_fn  g_gen  = nullptr;
bind_texture_fn g_bind = nullptr;

void bind_cai(unsigned int id)
{
  if (g_bind != nullptr)
    g_bind(static_cast<int>(id), 0);
  else
    glBindTexture(GL_TEXTURE_2D, id);
}

} // namespace

void set_texture_hooks_cai(gen_texture_fn gen, bind_texture_fn bind)
{
  g_gen  = gen;
  g_bind = bind;
}

void gl_texture_cai::upload_cai(const std::vector<std::uint8_t>& rgba, int width, int height)
{
  if (width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * height * 4)
    return;
  const bool fresh = m_id == 0 || width != m_width || height != m_height;
  if (m_id == 0)
  {
    int id = 0;
    if (g_gen != nullptr)
      g_gen(&id, 1);
    else
    {
      GLuint gl_id = 0;
      glGenTextures(1, &gl_id);
      id = static_cast<int>(gl_id);
    }
    m_id = static_cast<unsigned int>(id);
  }
  bind_cai(m_id);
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
  if (m_id != 0)
  {
    const GLuint gl_id = m_id;
    glDeleteTextures(1, &gl_id);
  }
  m_id     = 0;
  m_width  = 0;
  m_height = 0;
}

} // namespace mx::ui
