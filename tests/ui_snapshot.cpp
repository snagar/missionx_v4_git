// =====================================================================================
// tests/ui_snapshot.cpp
// Developer: Snagar.Dev
//
// Role: see ui_snapshot.hpp (build 102 fix20).
// =====================================================================================

#include "ui_snapshot.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <vector>

#include <imgui.h>

namespace mx::test
{

namespace
{

constexpr float k_channel_max = 255.0f;

struct rgba
{
  float r{ 0 }, g{ 0 }, b{ 0 }, a{ 0 };
};

rgba unpack_cai(ImU32 colour)
{
  return { static_cast<float>((colour >> IM_COL32_R_SHIFT) & 0xFF) / k_channel_max, static_cast<float>((colour >> IM_COL32_G_SHIFT) & 0xFF) / k_channel_max,
           static_cast<float>((colour >> IM_COL32_B_SHIFT) & 0xFF) / k_channel_max, static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFF) / k_channel_max };
}

ImTextureData* texture_of_cai(const ImDrawCmd& cmd)
{
  if (cmd.TexRef._TexData != nullptr)
    return cmd.TexRef._TexData;
  for (ImTextureData* t : ImGui::GetPlatformIO().Textures)
    if (t->TexID == cmd.TexRef._TexID)
      return t;
  return nullptr;
}

float sample_cai(const ImTextureData* t, float u, float v, rgba& out)
{
  if (t == nullptr || t->Pixels == nullptr)
  {
    out = { 1, 1, 1, 1 };
    return 1.0f;
  }
  const int x = std::clamp(static_cast<int>(u * static_cast<float>(t->Width)), 0, t->Width - 1);
  const int y = std::clamp(static_cast<int>(v * static_cast<float>(t->Height)), 0, t->Height - 1);
  const unsigned char* p = t->Pixels + (x + y * t->Width) * t->BytesPerPixel;
  if (t->BytesPerPixel == 1)
    out = { 1, 1, 1, static_cast<float>(p[0]) / k_channel_max };
  else
    out = { p[0] / k_channel_max, p[1] / k_channel_max, p[2] / k_channel_max, p[3] / k_channel_max };
  return out.a;
}

} // namespace

std::string snapshot_dir_cai()
{
  const char* dir = std::getenv("MX_UI_SNAPSHOT_DIR");
  return dir != nullptr ? std::string(dir) : std::string{};
}

bool write_snapshot_cai(const std::filesystem::path& file)
{
  const ImDrawData* data = ImGui::GetDrawData();
  if (data == nullptr)
    return false;
  const int         width  = static_cast<int>(data->DisplaySize.x);
  const int         height = static_cast<int>(data->DisplaySize.y);
  std::vector<rgba> image(static_cast<std::size_t>(width * height), rgba{ 0.94f, 0.94f, 0.94f, 1.0f });
  for (const ImDrawList* list : data->CmdLists)
    for (const ImDrawCmd& cmd : list->CmdBuffer)
    {
      if (cmd.UserCallback != nullptr)
        continue;
      const ImTextureData* tex  = texture_of_cai(cmd);
      const int            clip_x0 = std::max(0, static_cast<int>(cmd.ClipRect.x - data->DisplayPos.x));
      const int            clip_y0 = std::max(0, static_cast<int>(cmd.ClipRect.y - data->DisplayPos.y));
      const int            clip_x1 = std::min(width, static_cast<int>(std::ceil(cmd.ClipRect.z - data->DisplayPos.x)));
      const int            clip_y1 = std::min(height, static_cast<int>(std::ceil(cmd.ClipRect.w - data->DisplayPos.y)));
      for (unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3)
      {
        const ImDrawVert& a = list->VtxBuffer[static_cast<int>(cmd.VtxOffset + list->IdxBuffer[static_cast<int>(cmd.IdxOffset + i)])];
        const ImDrawVert& b = list->VtxBuffer[static_cast<int>(cmd.VtxOffset + list->IdxBuffer[static_cast<int>(cmd.IdxOffset + i + 1)])];
        const ImDrawVert& c = list->VtxBuffer[static_cast<int>(cmd.VtxOffset + list->IdxBuffer[static_cast<int>(cmd.IdxOffset + i + 2)])];
        const float area = (b.pos.x - a.pos.x) * (c.pos.y - a.pos.y) - (b.pos.y - a.pos.y) * (c.pos.x - a.pos.x);
        if (std::fabs(area) < 1e-6f)
          continue;
        const int x0 = std::max(clip_x0, static_cast<int>(std::floor(std::min({ a.pos.x, b.pos.x, c.pos.x }))));
        const int y0 = std::max(clip_y0, static_cast<int>(std::floor(std::min({ a.pos.y, b.pos.y, c.pos.y }))));
        const int x1 = std::min(clip_x1, static_cast<int>(std::ceil(std::max({ a.pos.x, b.pos.x, c.pos.x }))));
        const int y1 = std::min(clip_y1, static_cast<int>(std::ceil(std::max({ a.pos.y, b.pos.y, c.pos.y }))));
        const rgba ca = unpack_cai(a.col), cb = unpack_cai(b.col), cc = unpack_cai(c.col);
        for (int y = y0; y < y1; ++y)
          for (int x = x0; x < x1; ++x)
          {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float w0 = ((b.pos.x - px) * (c.pos.y - py) - (b.pos.y - py) * (c.pos.x - px)) / area;
            const float w1 = ((c.pos.x - px) * (a.pos.y - py) - (c.pos.y - py) * (a.pos.x - px)) / area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0)
              continue;
            rgba texel;
            sample_cai(tex, a.uv.x * w0 + b.uv.x * w1 + c.uv.x * w2, a.uv.y * w0 + b.uv.y * w1 + c.uv.y * w2, texel);
            const float r     = (ca.r * w0 + cb.r * w1 + cc.r * w2) * texel.r;
            const float g     = (ca.g * w0 + cb.g * w1 + cc.g * w2) * texel.g;
            const float bl    = (ca.b * w0 + cb.b * w1 + cc.b * w2) * texel.b;
            const float alpha = (ca.a * w0 + cb.a * w1 + cc.a * w2) * texel.a;
            rgba&       dst   = image[static_cast<std::size_t>(x + y * width)];
            dst.r             = r * alpha + dst.r * (1 - alpha);
            dst.g             = g * alpha + dst.g * (1 - alpha);
            dst.b             = bl * alpha + dst.b * (1 - alpha);
          }
      }
    }
  std::ofstream out(file, std::ios::binary);
  out << "P6\n" << width << " " << height << "\n255\n";
  for (const rgba& p : image)
  {
    const unsigned char bytes[3] = { static_cast<unsigned char>(std::clamp(p.r, 0.0f, 1.0f) * k_channel_max),
                                     static_cast<unsigned char>(std::clamp(p.g, 0.0f, 1.0f) * k_channel_max),
                                     static_cast<unsigned char>(std::clamp(p.b, 0.0f, 1.0f) * k_channel_max) };
    out.write(reinterpret_cast<const char*>(bytes), 3);
  }
  return static_cast<bool>(out);
}

} // namespace mx::test
