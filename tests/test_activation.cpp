// =====================================================================================
// tests/test_activation.cpp
// Developer: Snagar.Dev
//
// Role: access to the Designer screens (build 100): Designer access codes, designer.key,
//       the masked e-mail. A test key pair is made here from a fixed seed (never the real one).
// =====================================================================================

#include "core/activation/activation.hpp"
#include "core/settings/settings.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

namespace ma = mx::activation;
namespace fs = std::filesystem;

namespace
{

ma::secret_seed test_seed_cai(std::uint8_t fill)
{
  ma::secret_seed seed{};
  for (std::size_t index = 0; index < seed.size(); ++index)
    seed[index] = static_cast<std::uint8_t>(fill + index);
  return seed;
}

} // namespace

TEST_CASE("activation: a code for an e-mail passes, others do not (build 100)")
{
  const auto seed = test_seed_cai(7);
  const auto key  = ma::public_of_cai(seed);
  const auto code = ma::issue_code_cai("Pilot@Example.com", ma::k_access_designer, 9857, seed);
  CHECK(code.rfind("MX-", 0) == 0);

  const auto good = ma::check_code_cai(" pilot@example.COM ", code, key);   // trimmed, any case
  CHECK(good.ok);
  CHECK(good.access == ma::k_access_designer);
  CHECK(good.issued_day == 9857);
  CHECK(ma::day_text_cai(good.issued_day) == "2026-12-27");

  CHECK(ma::check_code_cai("other@example.com", code, key).why.find("does not match") != std::string::npos);   // another e-mail
  CHECK_FALSE(ma::check_code_cai("pilot@example.com", code, ma::public_of_cai(test_seed_cai(9))).ok);           // another key pair

  std::string changed = code;   // one letter changed
  changed[10]         = changed[10] == 'A' ? 'B' : 'A';
  CHECK_FALSE(ma::check_code_cai("pilot@example.com", changed, key).ok);
  CHECK_FALSE(ma::check_code_cai("pilot@example.com", code.substr(0, code.size() - 5), key).ok);   // cut short

  // spaces, lower case and missing dashes are fine
  std::string loose;
  for (const char letter : code)
    if (letter != '-')
      loose += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  CHECK(ma::check_code_cai("pilot@example.com", "MX " + loose.substr(2), key).ok);

  // another product's code (Shared Cockpit: SC-...) is refused at once
  CHECK(ma::check_code_cai("pilot@example.com", "SC-" + code.substr(3), key).why.find("MX-") != std::string::npos);
  CHECK(ma::check_code_cai("no-at-sign", code, key).why.find("e-mail") != std::string::npos);
}

TEST_CASE("activation: designer.key lines and the masked e-mail (build 100)")
{
  std::string email;
  std::string code;
  CHECK(ma::parse_key_file_cai("# Mission-X\n email = Pilot@Example.com \r\ncode=MX-AAAAA-BBBBB\n", email, code));
  CHECK(email == "Pilot@Example.com");
  CHECK(code == "MX-AAAAA-BBBBB");
  CHECK_FALSE(ma::parse_key_file_cai("email=pilot@example.com\n", email, code));   // no code=
  CHECK_FALSE(ma::parse_key_file_cai("", email, code));

  CHECK(ma::mask_email_cai(" Pilot@Example.com") == "p***@example.com");
  CHECK(ma::mask_email_cai("nobody") == "***");

  std::array<std::uint8_t, 32> bytes{};
  CHECK_FALSE(ma::from_hex_cai("12", bytes));
  const auto seed = test_seed_cai(1);
  CHECK(ma::from_hex_cai(ma::to_hex_cai(seed), bytes));
  CHECK(bytes == seed);
}

TEST_CASE("activation: without a public key no code is accepted; the file is reported (build 100)")
{
  mx::settings::settings_data settings;   // no file: nothing is saved
  const fs::path folder = fs::temp_directory_path() / "mx_activation_test";
  fs::create_directories(folder);
  fs::remove(folder / "designer.key");
  ma::load_cai(settings, folder);
  ma::check_result result;
  CHECK_FALSE(ma::activate_from_file_cai(settings, result));   // no designer.key
  {
    std::ofstream out(folder / "designer.key");
    out << "email=pilot@example.com\n";
  }
  CHECK(ma::activate_from_file_cai(settings, result));   // there is one, but without code=
  CHECK_FALSE(result.ok);
  CHECK(result.why.find("code=") != std::string::npos);
  {
    std::ofstream out(folder / "designer.key");
    out << "email=pilot@example.com\ncode=" << ma::issue_code_cai("pilot@example.com", ma::k_access_designer, 9857, test_seed_cai(3)) << "\n";
  }
  CHECK(ma::activate_from_file_cai(settings, result));
  ma::public_key key{};
  if (!ma::built_in_key_cai(key))   // the test build has no public key: nothing passes
  {
    CHECK_FALSE(result.ok);
    CHECK_FALSE(ma::activated_cai());
    CHECK(settings.designer_code.empty());
  }
  fs::remove_all(folder);
}
