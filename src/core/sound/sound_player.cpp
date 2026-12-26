// =====================================================================================
// core/sound/sound_player.cpp
// Developer: Snagar.Dev
//
// Role:
//   Message sounds (see sound_player.hpp).
// =====================================================================================

#include "core/sound/sound_player.hpp"

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::sound
{

void sound_player_cai::attach_cai(mx::engine::mission_runner_cai& runner)
{
  m_runner      = &runner;
  auto previous = runner.on_message;
  runner.on_message = [this, previous](const mx::engine::shown_message& msg) {
    if (previous)
      previous(msg);
    message_started_cai(msg);
  };
}

void sound_player_cai::message_started_cai(const mx::engine::shown_message& msg)
{
  m_backend.stop_cai();
  m_playing_for.clear();
  if (!msg.sound || msg.sound->empty())
  {
    // build 97: no sound file: read it aloud (the pilot's setting; never a "text only" message)
    if (!msg.text_only && speak && read_aloud && read_aloud() && !msg.text.empty())
    {
      LOG_TRACE(sound, "sound: reading message {} aloud", msg.id);
      speak(msg.label.empty() ? msg.text : msg.label + ": " + msg.text);
    }
    return;
  }
  if (const auto why = m_backend.not_available_cai(); !why.empty())
  {
    m_problems.push_back("sound off: " + why);
    return;
  }

  const auto  file = m_root / "sound" / mx::util::from_utf8_cai(*msg.sound);
  std::string error;
  const double length = m_backend.play_cai(file, m_volume, error);
  if (length <= 0.0)
  {
    m_problems.push_back("sound " + *msg.sound + ": " + error);
    LOG_WARN("sound: {}: {}", mx::util::to_utf8_cai(file), error);
    return;
  }
  m_playing_for   = msg.id;
  if (m_runner != nullptr)
    m_runner->set_message_duration_cai(length + 0.5);
}

void sound_player_cai::update_cai()
{
  m_backend.update_cai();
  if (m_playing_for.empty() || m_runner == nullptr)
    return;
  const auto& msg = m_runner->message_cai();
  if (!msg || msg->id != m_playing_for)
  {
    m_backend.stop_cai();
    m_playing_for.clear();
  }
}

} // namespace mx::sound
