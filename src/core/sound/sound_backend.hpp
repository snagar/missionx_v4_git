#pragma once
// =====================================================================================
// core/sound/sound_backend.hpp
// Developer: Snagar.Dev
//
// Role:
//   What plays a sound file (CODING_STANDARD 11.4). Two backends:
//     xplane    - X-Plane's own sound (XPLMPlayPCMOnBus): follows X-Plane's volume and
//                 pause; plays on the UI bus, or the COM1 radio bus (setting).
//                 .wav only (decoded by core/sound/wav).
//     miniaudio - independent of X-Plane, .wav / .mp3 / .ogg; comes when miniaudio.h
//                 is added to libs/ (until then it reports "not available").
//   fake_sound_cai: for tests and the test app (plays nothing, keeps the time).
// =====================================================================================

#include <filesystem>
#include <string>

namespace mx::sound
{

// sound_backend_cai
// Role: plays sound files (see the file comment). Main thread only.
class sound_backend_cai
{
public:
  virtual ~sound_backend_cai() = default;

  // "" when this backend can play; otherwise why not.
  virtual std::string not_available_cai() const = 0;

  // Starts a file. Returns its length in seconds (0 = could not play; "error" says why).
  virtual double play_cai(const std::filesystem::path& file, double volume, std::string& error) = 0;

  virtual bool is_playing_cai() const = 0;
  virtual void stop_cai()             = 0;

  // Called each frame (frees finished buffers).
  virtual void update_cai() {}
};

// fake_sound_cai
// Role: a backend that plays nothing (tests, test app): "plays" for m_length_sec.
class fake_sound_cai : public sound_backend_cai
{
public:
  std::string not_available_cai() const override { return {}; }
  double      play_cai(const std::filesystem::path& file, double /*volume*/, std::string& /*error*/) override
  {
    m_last    = file;
    m_playing = true;
    ++m_count;
    return m_length_sec;
  }
  bool is_playing_cai() const override { return m_playing; }
  void stop_cai() override { m_playing = false; }

  double                m_length_sec{ 4.0 };
  bool                  m_playing{ false };
  int                   m_count{ 0 };
  std::filesystem::path m_last;
};

// miniaudio_sound_cai
// Role: the miniaudio backend. Not available until miniaudio.h is in libs/.
class miniaudio_sound_cai : public sound_backend_cai
{
public:
  std::string not_available_cai() const override { return "miniaudio is not in this build yet"; }
  double      play_cai(const std::filesystem::path& /*file*/, double /*volume*/, std::string& error) override
  {
    error = not_available_cai();
    return 0.0;
  }
  bool is_playing_cai() const override { return false; }
  void stop_cai() override {}
};

} // namespace mx::sound
