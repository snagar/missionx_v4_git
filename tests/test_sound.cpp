// =====================================================================================
// tests/test_sound.cpp
// Developer: Snagar.Dev
//
// Role:
//   Tests for core/sound: .wav reading (8 / 16 / float, odd chunks, errors) and the
//   message sound player with the fake backend.
// =====================================================================================

#include <doctest/doctest.h>

#include <cstring>
#include <filesystem>
#include <fstream>

#include "core/engine/flight_session.hpp"
#include "core/sim/fake/fake_sim.hpp"
#include "core/sound/wav.hpp"

namespace fs = std::filesystem;
namespace mm = mx::mission;
using namespace mx::sound;

namespace
{

void put32_cai(std::vector<std::uint8_t>& b, std::uint32_t v)
{
  for (int i = 0; i < 4; ++i)
    b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

void put16_cai(std::vector<std::uint8_t>& b, std::uint16_t v)
{
  b.push_back(static_cast<std::uint8_t>(v));
  b.push_back(static_cast<std::uint8_t>(v >> 8));
}

// A .wav with "format", "bits", "channels", 8000 Hz and the sample bytes; an odd "LIST" chunk first.
std::vector<std::uint8_t> make_wav_cai(int format, int bits, int channels, const std::vector<std::uint8_t>& data)
{
  std::vector<std::uint8_t> b{ 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E' };
  b.insert(b.end(), { 'L', 'I', 'S', 'T' });
  put32_cai(b, 3);
  b.insert(b.end(), { 1, 2, 3, 0 });   // 3 bytes + padding
  b.insert(b.end(), { 'f', 'm', 't', ' ' });
  put32_cai(b, 16);
  put16_cai(b, static_cast<std::uint16_t>(format));
  put16_cai(b, static_cast<std::uint16_t>(channels));
  put32_cai(b, 8000);
  put32_cai(b, static_cast<std::uint32_t>(8000 * channels * bits / 8));
  put16_cai(b, static_cast<std::uint16_t>(channels * bits / 8));
  put16_cai(b, static_cast<std::uint16_t>(bits));
  b.insert(b.end(), { 'd', 'a', 't', 'a' });
  put32_cai(b, static_cast<std::uint32_t>(data.size()));
  b.insert(b.end(), data.begin(), data.end());
  return b;
}

} // namespace

TEST_CASE("wav: 16 bit, 8 bit, float, errors")
{
  // 16 bit stereo: 2 frames
  auto w = parse_wav_cai(make_wav_cai(1, 16, 2, { 0x00, 0x40, 0x00, 0xC0, 0xFF, 0x7F, 0x00, 0x80 }));
  REQUIRE(w.error.empty());
  CHECK(w.channels == 2);
  CHECK(w.rate_hz == 8000);
  CHECK(w.samples == std::vector<std::int16_t>{ 16384, -16384, 32767, -32768 });
  CHECK(w.duration_sec() == doctest::Approx(2.0 / 8000));

  // 8 bit mono: 128 = silence
  w = parse_wav_cai(make_wav_cai(1, 8, 1, { 128, 255, 0 }));
  CHECK(w.samples == std::vector<std::int16_t>{ 0, 127 << 8, -128 << 8 });

  // float
  float                      f[2] = { 0.5f, -1.0f };
  std::vector<std::uint8_t>  fb(8);
  std::memcpy(fb.data(), f, 8);
  w = parse_wav_cai(make_wav_cai(3, 32, 1, fb));
  REQUIRE(w.error.empty());
  CHECK(w.samples[0] == 16384);
  CHECK(w.samples[1] == -32767);

  CHECK_FALSE(parse_wav_cai({ 'n', 'o', 'p', 'e' }).error.empty());
  CHECK_FALSE(parse_wav_cai(make_wav_cai(2, 4, 1, { 1, 2 })).error.empty());   // ADPCM
}

TEST_CASE("sound player: message lasts as long as its sound; Next stops it")
{
  mx::sim::fake_sim_cai sim;
  fake_sound_cai        sound;
  sound.m_length_sec = 6.0;

  mm::mission m;
  mm::leg     l;
  l.id = "leg_a";
  mm::task t;
  t.id = "never";
  mm::task_location loc;
  mm::area_circle   c;
  c.radius_m      = 1;
  c.center        = mm::center_ref{};
  c.center->at    = mm::point{ 10, 10, {}, {} };
  loc.where.shape = c;
  t.kind          = loc;
  l.tasks.push_back(t);
  l.on_start.push_back(mm::action{ mm::action_play_message{ "hello" }, {} });
  m.flight_plan.legs = { l };
  mm::message msg;
  msg.id    = "hello";
  msg.text  = mm::text_block{ mm::text_block::form::single, { "Hi." }, {}, {} };
  msg.sound = "hello.wav";
  m.messages = { msg };

  mx::engine::flight_session_cai flight(sim);
  flight.set_sound_cai(&sound, 0.8);
  flight.start_cai(m, fs::path("/missions/x"), false);
  flight.update_cai();
  REQUIRE(flight.runner_cai()->message_cai().has_value());
  CHECK(sound.m_count == 1);
  CHECK(sound.m_last == fs::path("/missions/x/sound/hello.wav"));
  CHECK(flight.runner_cai()->message_cai()->duration_sec == doctest::Approx(6.5));

  flight.runner_cai()->skip_message_cai();
  sim.m_time_sec += 0.1;
  flight.update_cai();
  CHECK_FALSE(flight.runner_cai()->message_cai().has_value());
  CHECK_FALSE(sound.is_playing_cai());
}
