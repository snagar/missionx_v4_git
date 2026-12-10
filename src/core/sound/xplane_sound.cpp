// =====================================================================================
// core/sound/xplane_sound.cpp
// Developer: Snagar.Dev
//
// Role:
//   X-Plane sound backend (see xplane_sound.hpp).
// =====================================================================================

#include "core/sound/xplane_sound.hpp"

#include <algorithm>
#include <atomic>

#include <XPLMSound.h>

#include "core/sound/wav.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::sound
{

struct xplane_sound_cai::playing
{
  pcm_data          pcm;
  FMOD_CHANNEL*     channel{ nullptr };
  std::atomic<bool> done{ false };
};

namespace
{

// X-Plane is done with the buffer (may be called from the audio thread).
void completed_cai(void* ref, FMOD_RESULT /*status*/)
{
  auto* holder = static_cast<std::shared_ptr<xplane_sound_cai::playing>*>(ref);
  (*holder)->done = true;
  delete holder;
}

} // namespace

xplane_sound_cai::~xplane_sound_cai()
{
  stop_cai();
  // buffers still in use stay alive in their callback holders until X-Plane calls back
}

double xplane_sound_cai::play_cai(const std::filesystem::path& file, double volume, std::string& error)
{
  stop_cai();
  std::string ext = mx::util::to_utf8_cai(file.extension());
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (ext != ".wav")
  {
    error = "X-Plane's sound plays .wav files only (" + ext + " needs the miniaudio sound setting)";
    return 0.0;
  }

  auto p = std::make_shared<playing>();
  p->pcm = read_wav_cai(file);
  if (!p->pcm.error.empty())
  {
    error = p->pcm.error;
    return 0.0;
  }
  p->channel = XPLMPlayPCMOnBus(p->pcm.samples.data(), static_cast<int>(p->pcm.samples.size() * sizeof(std::int16_t)), FMOD_SOUND_FORMAT_PCM16,
                                p->pcm.rate_hz, p->pcm.channels, 0, m_on_com ? xplm_AudioRadioCom1 : xplm_AudioUI, completed_cai,
                                new std::shared_ptr<playing>(p));
  if (p->channel == nullptr)
  {
    error = "X-Plane did not start the sound";
    return 0.0;
  }
  XPLMSetAudioVolume(p->channel, static_cast<float>(std::clamp(volume, 0.0, 1.0)));
  m_current = p;
  return p->pcm.duration_sec();
}

bool xplane_sound_cai::is_playing_cai() const
{
  return m_current && !m_current->done;
}

void xplane_sound_cai::stop_cai()
{
  if (!m_current)
    return;
  if (!m_current->done && m_current->channel != nullptr)
    XPLMStopAudio(m_current->channel);
  m_finished.push_back(m_current);
  m_current.reset();
}

void xplane_sound_cai::update_cai()
{
  m_finished.erase(std::remove_if(m_finished.begin(), m_finished.end(), [](const std::shared_ptr<playing>& p) { return p->done.load(); }),
                   m_finished.end());
  if (m_current && m_current->done)
    m_current.reset();
}

} // namespace mx::sound
