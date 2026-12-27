// =====================================================================================
// core/activation/activation.cpp
// Developer: Snagar.Dev
//
// Role: access to the Designer screens. See activation.hpp.
//   (After Shared Cockpit's licence code, 0.9.84: the same base32 and Ed25519; Mission-X's own
//   prefix, message and key pair.)
// =====================================================================================

#include "core/activation/activation.hpp"

#include "core/log/log.hpp"
#include "core/settings/settings.hpp"

#include "Ed25519.h"

#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>
#include <vector>

#ifndef MX_ACTIVATION_PUBKEY
#define MX_ACTIVATION_PUBKEY ""
#endif
#ifndef MX_INTERNAL
#define MX_INTERNAL 0
#endif

namespace mx::activation
{

namespace
{

constexpr const char* k_alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";   // RFC 4648 base32
constexpr std::size_t k_payload  = 3;                                    // access, day (2 bytes)
constexpr std::size_t k_bytes    = k_payload + 64;

// this run
bool                  g_activated = false;
bool                  g_open_for_tools = false;
std::string           g_activated_for;   // masked
std::filesystem::path g_plugin_folder;

// What the signature covers.
std::string message_cai(const std::string& email, std::uint8_t access, int day)
{
  return fmt::format("MissionX|{}|{}|{}", access, day, normalise_email_cai(email));
}

// Bytes -> base32, no padding.
std::string base32_cai(const std::vector<std::uint8_t>& bytes)
{
  std::string out;
  unsigned    buffer = 0;
  int         bits   = 0;
  for (const std::uint8_t byte : bytes)
  {
    buffer = (buffer << 8) | byte;
    bits += 8;
    while (bits >= 5)
    {
      out += k_alphabet[(buffer >> (bits - 5)) & 31];
      bits -= 5;
    }
  }
  if (bits > 0)
    out += k_alphabet[(buffer << (5 - bits)) & 31];
  return out;
}

// Base32 -> bytes; spaces, dashes and lower case are fine; 0/1/8 read as O/I/B. False on other characters.
bool from_base32_cai(const std::string& text, std::vector<std::uint8_t>& out)
{
  unsigned buffer = 0;
  int      bits   = 0;
  for (const char raw : text)
  {
    char letter = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
    if (letter == '-' || letter == ' ' || letter == '\t' || letter == '\r' || letter == '\n')
      continue;
    if (letter == '0')
      letter = 'O';
    if (letter == '1')
      letter = 'I';
    if (letter == '8')
      letter = 'B';
    const char* found = std::char_traits<char>::find(k_alphabet, 32, letter);
    if (found == nullptr)
      return false;
    buffer = (buffer << 5) | static_cast<unsigned>(found - k_alphabet);
    bits += 5;
    if (bits >= 8)
    {
      out.push_back(static_cast<std::uint8_t>((buffer >> (bits - 8)) & 0xff));
      bits -= 8;
    }
  }
  return true;
}

std::string trim_cai(const std::string& text)
{
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

// Checks with this build's key.
check_result check_here_cai(const std::string& email, const std::string& code)
{
  check_result result;
  public_key   key{};
  if (!built_in_key_cai(key))
  {
    result.why = "this build cannot check Designer access codes (no public key)";
    return result;
  }
  result = check_code_cai(email, code, key);
  if (result.ok && result.access != k_access_designer)
  {
    result.ok  = false;
    result.why = "this code is not for the Designer screens";
  }
  return result;
}

void save_cai(const mx::settings::settings_data& settings)
{
  std::string error;
  if (!settings.file.empty() && !settings.save_cai(error))
    LOG_WARN("activation: the settings were not saved: {}", error);
}

} // namespace

// ---- the code ------------------------------------------------------------------------

check_result check_code_cai(const std::string& email, const std::string& code, const public_key& key)
{
  check_result result;
  std::string  text = code;
  text.erase(std::remove_if(text.begin(), text.end(), [](char letter) { return std::isspace(static_cast<unsigned char>(letter)) != 0; }), text.end());
  if (normalise_email_cai(email).find('@') == std::string::npos)
  {
    result.why = "enter the e-mail address the code was made for";
    return result;
  }
  if (text.size() < k_code_prefix.size() || std::toupper(static_cast<unsigned char>(text[0])) != k_code_prefix[0] ||
      std::toupper(static_cast<unsigned char>(text[1])) != k_code_prefix[1])
  {
    result.why = "this is not a Mission-X Designer access code (it starts with MX-)";
    return result;
  }
  std::vector<std::uint8_t> bytes;
  if (!from_base32_cai(text.substr(k_code_prefix.size()), bytes) || bytes.size() != k_bytes)
  {
    result.why = "the code is not complete: copy all of it";
    return result;
  }
  const std::uint8_t access  = bytes[0];
  const int          day     = bytes[1] | (bytes[2] << 8);
  const std::string  message = message_cai(email, access, day);
  if (!ed25519::Verify(bytes.data() + k_payload, reinterpret_cast<const std::uint8_t*>(message.data()), message.size(), key.data()))
  {
    result.why = "the code does not match this e-mail address";
    return result;
  }
  result.ok         = true;
  result.access     = access;
  result.issued_day = day;
  return result;
}

std::string issue_code_cai(const std::string& email, std::uint8_t access, int issued_day, const secret_seed& seed)
{
  const std::string         message = message_cai(email, access, issued_day);
  std::vector<std::uint8_t> bytes{ access, static_cast<std::uint8_t>(issued_day & 0xff), static_cast<std::uint8_t>((issued_day >> 8) & 0xff) };
  bytes.resize(k_bytes);
  ed25519::Sign(bytes.data() + k_payload, reinterpret_cast<const std::uint8_t*>(message.data()), message.size(), seed.data());
  const std::string text = base32_cai(bytes);
  std::string       out(k_code_prefix);
  for (std::size_t index = 0; index < text.size(); index += 5)
    out += "-" + text.substr(index, 5);
  return out;
}

public_key public_of_cai(const secret_seed& seed)
{
  public_key key{};
  ed25519::PublicKey(key.data(), seed.data());
  return key;
}

bool built_in_key_cai(public_key& key)
{
  return from_hex_cai(MX_ACTIVATION_PUBKEY, key);
}

std::string mask_email_cai(const std::string& email)
{
  const std::string clean = normalise_email_cai(email);
  const std::size_t at    = clean.find('@');
  if (at == std::string::npos || at == 0)
    return "***";
  return clean.substr(0, 1) + "***" + clean.substr(at);
}

std::string normalise_email_cai(const std::string& email)
{
  std::string out;
  for (const char letter : email)
    if (std::isspace(static_cast<unsigned char>(letter)) == 0)
      out += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  return out;
}

bool from_hex_cai(const std::string& hex, std::array<std::uint8_t, 32>& out)
{
  if (hex.size() != 64)
    return false;
  auto lmbda_nibble = [](char letter) -> int {
    if (letter >= '0' && letter <= '9')
      return letter - '0';
    if (letter >= 'a' && letter <= 'f')
      return letter - 'a' + 10;
    if (letter >= 'A' && letter <= 'F')
      return letter - 'A' + 10;
    return -1;
  };
  for (std::size_t index = 0; index < 32; ++index)
  {
    const int high = lmbda_nibble(hex[2 * index]);
    const int low  = lmbda_nibble(hex[2 * index + 1]);
    if (high < 0 || low < 0)
      return false;
    out[index] = static_cast<std::uint8_t>(high * 16 + low);
  }
  return true;
}

std::string to_hex_cai(const std::array<std::uint8_t, 32>& bytes)
{
  std::string out;
  for (const std::uint8_t byte : bytes)
    out += fmt::format("{:02x}", byte);
  return out;
}

int today_cai()
{
  using namespace std::chrono;
  const auto today = floor<days>(system_clock::now());
  return static_cast<int>((today - sys_days{ year{ 2000 } / January / 1 }).count());
}

std::string day_text_cai(int day)
{
  using namespace std::chrono;
  const year_month_day ymd{ sys_days{ year{ 2000 } / January / 1 } + days{ day } };
  return fmt::format("{:04}-{:02}-{:02}", static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()));
}

bool parse_key_file_cai(const std::string& text, std::string& email, std::string& code)
{
  email.clear();
  code.clear();
  std::istringstream in(text);
  std::string        line;
  while (std::getline(in, line))
  {
    const std::string clean = trim_cai(line);
    const std::size_t equal = clean.find('=');
    if (clean.empty() || clean[0] == '#' || equal == std::string::npos)
      continue;
    const std::string name  = trim_cai(clean.substr(0, equal));
    const std::string value = trim_cai(clean.substr(equal + 1));
    if (name == "email")
      email = value;
    else if (name == "code")
      code = value;
  }
  return !email.empty() && !code.empty();
}

// ---- the state of this run ------------------------------------------------------------

bool internal_build_cai()
{
  return MX_INTERNAL != 0;
}

bool designer_open_cai()
{
  return internal_build_cai() || g_open_for_tools || g_activated;
}

bool activated_cai()
{
  return g_activated;
}

std::string activated_for_cai()
{
  return g_activated ? g_activated_for : std::string{};
}

std::filesystem::path key_file_path_cai()
{
  return g_plugin_folder / std::string(k_key_file_name);
}

void load_cai(mx::settings::settings_data& settings, const std::filesystem::path& plugin_folder)
{
  g_plugin_folder = plugin_folder;
  if (internal_build_cai())
    LOG_WARN("activation: INTERNAL BUILD - the Designer screens are open without a code (never publish this build)");
  if (!settings.designer_code.empty())
  {
    const check_result result = check_here_cai(settings.designer_email, settings.designer_code);
    g_activated     = result.ok;
    g_activated_for = result.ok ? mask_email_cai(settings.designer_email) : std::string{};
    if (result.ok)
    {
      LOG_INFO("activation: Designer access for {} (code from {})", g_activated_for, day_text_cai(result.issued_day));
      return;
    }
    LOG_WARN("activation: the Designer access code in the settings is not valid: {}", result.why);
  }
  check_result from_file;
  if (activate_from_file_cai(settings, from_file))
    return;
  if (!internal_build_cai())
    LOG_INFO("activation: no Designer access code (the Designer screens are closed; everything else is open)");
}

check_result activate_cai(mx::settings::settings_data& settings, const std::string& email, const std::string& code)
{
  const check_result result = check_here_cai(email, code);
  if (!result.ok)
  {
    LOG_INFO("activation: a code was not accepted: {}", result.why);
    return result;
  }
  settings.designer_email = normalise_email_cai(email);
  settings.designer_code  = code;
  g_activated             = true;
  g_activated_for         = mask_email_cai(email);
  save_cai(settings);
  LOG_INFO("activation: Designer access for {} (code from {})", g_activated_for, day_text_cai(result.issued_day));
  return result;
}

bool activate_from_file_cai(mx::settings::settings_data& settings, check_result& result)
{
  const auto      file = key_file_path_cai();
  std::error_code error;
  if (g_plugin_folder.empty() || !std::filesystem::exists(file, error))
    return false;
  std::ifstream      in(file, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  std::string email;
  std::string code;
  if (!parse_key_file_cai(text.str(), email, code))
  {
    result     = check_result{};
    result.why = std::string(k_key_file_name) + " has no email= or code= line";
    LOG_WARN("activation: {}", result.why);
    return true;
  }
  result = activate_cai(settings, email, code);
  if (result.ok)
    LOG_INFO("activation: from {}", k_key_file_name);
  return true;
}

void remove_cai(mx::settings::settings_data& settings)
{
  settings.designer_email.clear();
  settings.designer_code.clear();
  g_activated = false;
  g_activated_for.clear();
  save_cai(settings);
  LOG_INFO("activation: the Designer access code was removed");
}

void open_for_tools_cai()
{
  g_open_for_tools = true;
}

} // namespace mx::activation
