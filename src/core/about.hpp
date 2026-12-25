#pragma once
// =====================================================================================
// core/about.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 80: the libraries Mission-X is made with, for the About page. The versions are read
//   from the libraries themselves where they say it (curl, SQLite, fmt, JSON, loguru).
//   The UI adds its own (Dear ImGui, ImgWindow, ImGee, the fonts).
// =====================================================================================

#include <string>
#include <vector>

namespace mx::about
{

struct library_info
{
  std::string name;
  std::string version;
  std::string licence;
  std::string used_for;
};

// The core's libraries (internet, database, files, text, log).
std::vector<library_info> core_libraries_cai();

// "curl 8.21.0, Schannel" (the internet line on the About page).
std::string internet_text_cai();

} // namespace mx::about
