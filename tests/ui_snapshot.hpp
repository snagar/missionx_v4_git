#pragma once
// =====================================================================================
// tests/ui_snapshot.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 102 fix20: a picture of the last ImGui frame without a GPU: the draw lists' triangles
//   are filled in software (with the font texture) and written as a PPM file. For looking at a UI
//   test's screen: only when MX_UI_SNAPSHOT_DIR is set (snapshot_dir_cai()).
//
// Functions:
//   snapshot_dir_cai()   - the folder from MX_UI_SNAPSHOT_DIR ("" = no pictures).
//   write_snapshot_cai() - the current draw data into a PPM file.
// =====================================================================================

#include <filesystem>
#include <string>

namespace mx::test
{

std::string snapshot_dir_cai();
bool        write_snapshot_cai(const std::filesystem::path& file);

} // namespace mx::test
