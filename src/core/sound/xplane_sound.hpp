#pragma once
// =====================================================================================
// core/sound/xplane_sound.hpp
// Developer: Snagar.Dev
//
// Role:
//   The X-Plane sound backend: .wav -> 16-bit PCM -> XPLMPlayPCMOnBus on the UI bus (or
//   the COM1 radio bus). X-Plane's own volume sliders and pause apply. Plugin only.
//
// Memory:
//   The PCM buffer must live until X-Plane finished with it: each play keeps its buffer
//   in a shared block; the completion callback (any thread) sets an atomic flag;
//   update_cai() (main thread) frees finished blocks.
// =====================================================================================

#include <memory>
#include <vector>

#include "core/sound/sound_backend.hpp"

namespace mx::sound
{

// xplane_sound_cai
// Role: see the file comment.
class xplane_sound_cai : public sound_backend_cai
{
public:
  explicit xplane_sound_cai(bool on_com_radio) : m_on_com(on_com_radio) {}
  ~xplane_sound_cai() override;

  std::string not_available_cai() const override { return {}; }
  double      play_cai(const std::filesystem::path& file, double volume, std::string& error) override;
  bool        is_playing_cai() const override;
  void        stop_cai() override;
  void        update_cai() override;

  void set_on_com_cai(bool on) { m_on_com = on; }

  struct playing;   // public for the completion callback

private:
  bool                                  m_on_com{ false };
  std::shared_ptr<playing>              m_current;
  std::vector<std::shared_ptr<playing>> m_finished;   // stopped, waiting for X-Plane to let go
};

} // namespace mx::sound
