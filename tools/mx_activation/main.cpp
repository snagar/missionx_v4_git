// =====================================================================================
// tools/mx_activation/main.cpp
// Developer: Snagar.Dev
//
// Role:
//   The developer's tool for Designer access codes (build 100). Never shipped with the plugin.
//
//   mx_activation --new-keys <seed file>
//       Makes the key pair once: writes the private seed (64 hex digits) to <seed file> (it
//       refuses to overwrite one) and prints the public key for CMake MX_ACTIVATION_PUBKEY.
//       Keep the seed file private: never in the repository, a zip, a log or an AI prompt.
//
//   mx_activation --issue <seed file> <e-mail> [--key-file <path>]
//       Prints a code for the e-mail. With --key-file: also writes designer.key (email= and
//       code=) for the person, to put in the plugin folder.
//
//   mx_activation --check <public key hex> <e-mail> <code>
//       Checks a code (the same check as the plugin).
// =====================================================================================

#include "core/activation/activation.hpp"

#include <fmt/format.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace
{

namespace ma = mx::activation;

int usage_cai()
{
  std::fputs("mx_activation - Designer access codes (Snagar.Dev)\n"
             "  mx_activation --new-keys <seed file>\n"
             "  mx_activation --issue <seed file> <e-mail> [--key-file <path>]\n"
             "  mx_activation --check <public key hex> <e-mail> <code>\n",
             stderr);
  return 2;
}

bool read_seed_cai(const std::string& file, ma::secret_seed& seed)
{
  std::ifstream in(file);
  std::string   hex;
  in >> hex;
  return ma::from_hex_cai(hex, seed);
}

int new_keys_cai(const std::string& file)
{
  std::error_code error;
  if (std::filesystem::exists(file, error))
  {
    std::fprintf(stderr, "%s exists: not overwritten (a new pair makes every code so far useless)\n", file.c_str());
    return 1;
  }
  std::random_device              device;
  std::uniform_int_distribution<> byte_of(0, 255);
  ma::secret_seed                 seed{};
  for (auto& byte : seed)
    byte = static_cast<std::uint8_t>(byte_of(device));
  std::ofstream out(file);
  out << ma::to_hex_cai(seed) << "\n";
  if (!out)
  {
    std::fprintf(stderr, "could not write %s\n", file.c_str());
    return 1;
  }
  std::printf("The private seed is in %s - keep it private and backed up.\n", file.c_str());
  std::printf("The public key (CMake MX_ACTIVATION_PUBKEY, or MX_ACTIVATION_PUBKEY_BUILTIN in CMakeLists.txt):\n%s\n",
              ma::to_hex_cai(ma::public_of_cai(seed)).c_str());
  return 0;
}

int issue_cai(const std::string& seed_file, const std::string& email, const std::string& key_file)
{
  ma::secret_seed seed{};
  if (!read_seed_cai(seed_file, seed))
  {
    std::fprintf(stderr, "%s: not a seed (64 hex digits)\n", seed_file.c_str());
    return 1;
  }
  if (ma::normalise_email_cai(email).find('@') == std::string::npos)
  {
    std::fprintf(stderr, "not an e-mail address: %s\n", email.c_str());
    return 1;
  }
  const std::string code = ma::issue_code_cai(email, ma::k_access_designer, ma::today_cai(), seed);
  // the same check as the plugin, with this seed's public key
  const auto check = ma::check_code_cai(email, code, ma::public_of_cai(seed));
  if (!check.ok)
  {
    std::fprintf(stderr, "the new code did not pass the check: %s\n", check.why.c_str());
    return 1;
  }
  std::printf("e-mail: %s\ncode:   %s\n", ma::normalise_email_cai(email).c_str(), code.c_str());
  if (!key_file.empty())
  {
    std::ofstream out(key_file);
    out << "# Mission-X: access to the Designer screens. Put this file in X-Plane/Resources/plugins/missionx_v4/\n"
        << "email=" << ma::normalise_email_cai(email) << "\n"
        << "code=" << code << "\n";
    if (!out)
    {
      std::fprintf(stderr, "could not write %s\n", key_file.c_str());
      return 1;
    }
    std::printf("written: %s\n", key_file.c_str());
  }
  return 0;
}

int check_cai(const std::string& public_hex, const std::string& email, const std::string& code)
{
  ma::public_key key{};
  if (!ma::from_hex_cai(public_hex, key))
  {
    std::fprintf(stderr, "not a public key (64 hex digits)\n");
    return 1;
  }
  const auto result = ma::check_code_cai(email, code, key);
  if (!result.ok)
  {
    std::printf("not valid: %s\n", result.why.c_str());
    return 1;
  }
  std::printf("valid: access %u, made %s, for %s\n", static_cast<unsigned>(result.access), ma::day_text_cai(result.issued_day).c_str(),
              ma::mask_email_cai(email).c_str());
  return 0;
}

} // namespace

int main(int argc, char** argv)
{
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.size() == 2 && args[0] == "--new-keys")
    return new_keys_cai(args[1]);
  if ((args.size() == 3 || (args.size() == 5 && args[3] == "--key-file")) && args[0] == "--issue")
    return issue_cai(args[1], args[2], args.size() == 5 ? args[4] : std::string{});
  if (args.size() == 4 && args[0] == "--check")
    return check_cai(args[1], args[2], args[3]);
  return usage_cai();
}
