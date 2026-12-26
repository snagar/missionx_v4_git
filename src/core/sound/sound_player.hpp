#pragma once
// =====================================================================================
// core/sound/sound_player.hpp
// Developer: Snagar.Dev
//
// Role:
//   Plays the sound of each message the engine shows, and makes the message last as long
//   as its sound. Stops the sound when the message ends early ("Next") or the mission
//   is cleared.
//
// Flow:
//   runner.on_message(msg) -> msg.sound? -> <root>/sound/<file> -> backend.play
//                          -> runner.set_message_duration_cai(sound length + 0.5 s)
//   update_cai() each frame -> the message changed or ended -> stop the sound
// =====================================================================================

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/engine/runner.hpp"
#include "core/sound/sound_backend.hpp"

namespace mx::sound
{

// sound_player_cai
// Role: message sounds (see the file comment).
class sound_player_cai
{
public:
  // "root": the mission root (sound/ is below it). "volume": 0..1.
  sound_player_cai(sound_backend_cai& backend, std::filesystem::path root, double volume)
    : m_backend(backend), m_root(std::move(root)), m_volume(volume)
  {
  }
  ~sound_player_cai() { m_backend.stop_cai(); }
  sound_player_cai(const sound_player_cai&)            = delete;
  sound_player_cai& operator=(const sound_player_cai&) = delete;

  // Hooks into the runner (call before runner.start_cai()).
  void attach_cai(mx::engine::mission_runner_cai& runner);

  // Stops the sound when its message is gone.
  void update_cai();

  const std::vector<std::string>& problems_cai() const { return m_problems; }

  // build 97: a message without a sound file is read aloud (X-Plane's speech: Windows and Mac;
  // Linux has no sound) when read_aloud() says so, unless the message is "text only"
  std::function<void(const std::string& text)> speak;
  std::function<bool()>                        read_aloud;

private:
  void message_started_cai(const mx::engine::shown_message& msg);

  sound_backend_cai&               m_backend;
  std::filesystem::path            m_root;
  double                           m_volume{ 1.0 };
  mx::engine::mission_runner_cai*  m_runner{ nullptr };
  std::string                      m_playing_for;   // message id
  std::vector<std::string>         m_problems;
};

} // namespace mx::sound
