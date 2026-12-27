#pragma once
// =====================================================================================
// core/activation/activation.hpp
// Developer: Snagar.Dev
//
// Role:
//   Access to the Designer screens (build 100, docs/DESIGNER_ACCESS.md). Everything else in
//   Mission-X is open to everybody. A person who donates asks for a Designer access code: it
//   is bound to one e-mail address and signed with the developer's private key (Ed25519); the
//   plugin holds only the public key (CMake MX_ACTIVATION_PUBKEY).
//
//   A code: MX-<base32 of: access, issue day (2 bytes), the 64-byte signature>, in groups of 5.
//   The signature covers "MissionX|<access>|<day>|<e-mail, trimmed, lower case>", so a code of
//   another product (Shared Cockpit's SC-...) never works here.
//
//   It comes as text (the e-mail and the code, in About) or as the file designer.key in the
//   plugin folder (lines "email=..." and "code=...").
//
//   The internal build (CMake MX_INTERNAL=ON, never published) needs no code.
//
//   Never in the log: the code. The e-mail only masked ("s***@example.com").
//
// Functions:
//   check_code_cai()          - checks a code against an e-mail and a public key.
//   issue_code_cai()          - makes a code (tools/mx_activation).
//   built_in_key_cai()        - the public key of this build.
//   load_cai()                - at start: the code in the settings (or designer.key).
//   activate_cai()            - a code typed in About: checked, saved in the settings.
//   activate_from_file_cai()  - the same from designer.key.
//   remove_cai()              - forgets the code.
//   designer_open_cai()       - true when the Designer screens may be used now.
// =====================================================================================

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace mx::settings
{
struct settings_data;
}

namespace mx::activation
{

inline constexpr std::string_view k_code_prefix     = "MX";             // the codes start with MX-
inline constexpr std::string_view k_key_file_name   = "designer.key";   // in the plugin folder
inline constexpr std::uint8_t     k_access_designer = 1;                // what a code opens
inline constexpr std::string_view k_proof_email     = "snagar.dev@protonmail.com";   // the proof of a donation goes here

using public_key = std::array<std::uint8_t, 32>;
using secret_seed = std::array<std::uint8_t, 32>;

struct check_result
{
  bool          ok{ false };
  std::uint8_t  access{ 0 };
  int           issued_day{ 0 };   // days since 2000-01-01
  std::string   why;               // when not ok: for people
};

// ---- the code ------------------------------------------------------------------------
check_result check_code_cai(const std::string& email, const std::string& code, const public_key& key);
std::string  issue_code_cai(const std::string& email, std::uint8_t access, int issued_day, const secret_seed& seed);
public_key   public_of_cai(const secret_seed& seed);
bool         built_in_key_cai(public_key& key);   // false: this build has no public key
std::string  mask_email_cai(const std::string& email);        // "s***@example.com"
std::string  normalise_email_cai(const std::string& email);   // trimmed, lower case
bool         from_hex_cai(const std::string& hex, std::array<std::uint8_t, 32>& out);
std::string  to_hex_cai(const std::array<std::uint8_t, 32>& bytes);
int          today_cai();                // days since 2000-01-01 (UTC)
std::string  day_text_cai(int day);      // "2026-12-27"

// "email=" and "code=" from a designer.key text ("#" lines and blanks skipped). False when one is missing.
bool parse_key_file_cai(const std::string& text, std::string& email, std::string& code);

// ---- the state of this run ------------------------------------------------------------
bool        internal_build_cai();        // MX_INTERNAL
bool        designer_open_cai();         // internal, or a valid code
bool        activated_cai();             // a valid code (not the internal build)
std::string activated_for_cai();         // the masked e-mail ("" when not activated)

// At start: the plugin folder (for designer.key) and the code in the settings. A designer.key
// is used when the settings hold no valid code.
void         load_cai(mx::settings::settings_data& settings, const std::filesystem::path& plugin_folder);
check_result activate_cai(mx::settings::settings_data& settings, const std::string& email, const std::string& code);
// False when there is no designer.key; else "result" says what happened.
bool         activate_from_file_cai(mx::settings::settings_data& settings, check_result& result);
void         remove_cai(mx::settings::settings_data& settings);
std::filesystem::path key_file_path_cai();   // where designer.key is looked for

// The test app and the UI tests (never the plugin): the Designer open without a code.
void open_for_tools_cai();

} // namespace mx::activation
