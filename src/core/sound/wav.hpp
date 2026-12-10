#pragma once
// =====================================================================================
// core/sound/wav.hpp
// Developer: Snagar.Dev
//
// Role:
//   Reads a .wav file into 16-bit PCM, for X-Plane's sound (XPLMPlayPCMOnBus takes raw
//   PCM). PCM 8, 16, 24 and 32 bit and float 32 are read; everything becomes 16 bit.
//   Other formats (.mp3, .ogg) come with miniaudio.
//
// Functions:
//   read_wav_cai()  - from a file.
//   parse_wav_cai() - from bytes (tests).
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mx::sound
{

struct pcm_data
{
  std::vector<std::int16_t> samples;   // interleaved
  int                       channels{ 0 };
  int                       rate_hz{ 0 };
  std::string               error;     // not empty = could not be read

  double duration_sec() const
  {
    return channels > 0 && rate_hz > 0 ? static_cast<double>(samples.size()) / channels / rate_hz : 0.0;
  }
};

pcm_data parse_wav_cai(const std::vector<std::uint8_t>& bytes);
pcm_data read_wav_cai(const std::filesystem::path& file);

} // namespace mx::sound
