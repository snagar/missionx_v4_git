// =====================================================================================
// core/sound/wav.cpp
// Developer: Snagar.Dev
//
// Role:
//   .wav reading (see wav.hpp). Chunks: RIFF/WAVE, then "fmt " and "data" in any order;
//   other chunks are skipped (chunks are padded to an even size).
// =====================================================================================

#include "core/sound/wav.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace mx::sound
{
namespace
{

std::uint32_t u32_cai(const std::uint8_t* p)
{
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16)
       | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t u16_cai(const std::uint8_t* p)
{
  return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

} // namespace

pcm_data parse_wav_cai(const std::vector<std::uint8_t>& bytes)
{
  pcm_data out;
  if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
  {
    out.error = "not a .wav file";
    return out;
  }

  int                 format   = 0;
  int                 bits     = 0;
  const std::uint8_t* data     = nullptr;
  std::size_t         data_len = 0;
  std::size_t         pos      = 12;
  while (pos + 8 <= bytes.size())
  {
    const std::uint8_t* chunk = bytes.data() + pos;
    const std::size_t   len   = u32_cai(chunk + 4);
    const std::size_t   avail = std::min(len, bytes.size() - pos - 8);
    if (std::memcmp(chunk, "fmt ", 4) == 0 && avail >= 16)
    {
      format       = u16_cai(chunk + 8);
      out.channels = u16_cai(chunk + 10);
      out.rate_hz  = static_cast<int>(u32_cai(chunk + 12));
      bits         = u16_cai(chunk + 22);
      if (format == 0xFFFE && avail >= 26)   // WAVE_FORMAT_EXTENSIBLE: the real format is in the sub-format
        format = u16_cai(chunk + 32);
    }
    else if (std::memcmp(chunk, "data", 4) == 0)
    {
      data     = chunk + 8;
      data_len = avail;
    }
    pos += 8 + len + (len & 1);
  }

  if (data == nullptr || out.channels <= 0 || out.rate_hz <= 0)
  {
    out.error = "the .wav file has no sound data";
    return out;
  }
  const bool is_pcm   = format == 1;
  const bool is_float = format == 3 && bits == 32;
  if (!is_pcm && !is_float)
  {
    out.error = "the .wav file is compressed (only PCM and float .wav files can be played)";
    return out;
  }

  const int         bytes_per = bits / 8;
  const std::size_t count     = bytes_per > 0 ? data_len / static_cast<std::size_t>(bytes_per) : 0;
  out.samples.reserve(count);
  for (std::size_t i = 0; i < count; ++i)
  {
    const std::uint8_t* s = data + i * static_cast<std::size_t>(bytes_per);
    std::int32_t        v = 0;
    if (is_float)
    {
      float f = 0.0f;
      std::memcpy(&f, s, 4);
      v = static_cast<std::int32_t>(std::lround(std::clamp(f, -1.0f, 1.0f) * 32767.0f));
    }
    else if (bits == 8)
      v = (static_cast<std::int32_t>(s[0]) - 128) << 8;
    else if (bits == 16)
      v = static_cast<std::int16_t>(u16_cai(s));
    else if (bits == 24)
      v = static_cast<std::int32_t>((static_cast<std::uint32_t>(s[0]) << 8) | (static_cast<std::uint32_t>(s[1]) << 16) | (static_cast<std::uint32_t>(s[2]) << 24)) >> 16;
    else if (bits == 32)
      v = static_cast<std::int32_t>(u32_cai(s)) >> 16;
    else
    {
      out.error = "unsupported .wav sample size: " + std::to_string(bits) + " bits";
      out.samples.clear();
      return out;
    }
    out.samples.push_back(static_cast<std::int16_t>(v));
  }
  return out;
}

pcm_data read_wav_cai(const std::filesystem::path& file)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
  {
    pcm_data out;
    out.error = "cannot open the file";
    return out;
  }
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return parse_wav_cai(bytes);
}

} // namespace mx::sound
