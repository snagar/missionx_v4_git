// =====================================================================================
// tests/test_preview.cpp
// Developer: Snagar.Dev
//
// Role:
//   Unit tests for step 14b-1: the OBJ8 reader, the CPU renderer and its pick, and the
//   preview worker (a file in the temp folder; a missing file).
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "core/objects/obj8_reader.hpp"
#include "core/objects/preview_service.hpp"
#include "core/objects/soft_render.hpp"
#include "core/util/number_parse.hpp"

namespace fs = std::filesystem;
using namespace mx::objects;

namespace
{

// A 2 m cube standing on the ground (y 0..2), 12 triangles; "lods": a second LOD with a
// stray triangle that must be left out.
std::string cube_obj8_cai(bool lods = false)
{
  std::string s = "A\n800\nOBJ\n\nTEXTURE box.png\nPOINT_COUNTS 8 0 0 36\n";
  const float v[8][3] = { { -1, 0, -1 }, { 1, 0, -1 }, { 1, 2, -1 }, { -1, 2, -1 }, { -1, 0, 1 }, { 1, 0, 1 }, { 1, 2, 1 }, { -1, 2, 1 } };
  for (const auto& p : v)
    s += "VT " + std::to_string(p[0]) + " " + std::to_string(p[1]) + " " + std::to_string(p[2]) + " 0 1 0 0 0\n";
  const int f[36] = { 0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6, 0, 4, 5, 0, 5, 1, 3, 2, 6, 3, 6, 7, 0, 3, 7, 0, 7, 4, 1, 5, 6, 1, 6, 2 };
  for (int i = 0; i < 36; i += 10)
  {
    s += i + 10 <= 36 ? "IDX10" : "IDX";
    for (int k = i; k < std::min(36, i + 10); ++k)
      s += " " + std::to_string(f[k]);
    s += "\n";
  }
  if (lods)
    s += "ATTR_LOD 0 1000\nTRIS 0 36\nATTR_LOD 1000 5000\nTRIS 0 3\n";
  else
    s += "ANIM_begin\nTRIS 0 36\nANIM_end\n";
  return s;
}

} // namespace

TEST_CASE("obj8: a cube: triangles, size, texture")
{
  const auto r = parse_obj8_cai(cube_obj8_cai());
  REQUIRE(r.ok);
  CHECK(r.mesh.triangle_count_cai() == 12);
  CHECK(r.mesh.texture == "box.png");
  CHECK(r.mesh.has_animation);
  CHECK(r.mesh.max[1] - r.mesh.min[1] == doctest::Approx(2.0f));
  CHECK(r.mesh.max[0] - r.mesh.min[0] == doctest::Approx(2.0f));
}

TEST_CASE("obj8: only the first LOD is kept")
{
  const auto r = parse_obj8_cai(cube_obj8_cai(true));
  REQUIRE(r.ok);
  CHECK(r.mesh.lod_count == 2);
  CHECK(r.mesh.triangle_count_cai() == 12);
}

TEST_CASE("obj8: bad files are refused with a reason")
{
  CHECK_FALSE(parse_obj8_cai("hello\n").ok);
  CHECK_FALSE(parse_obj8_cai("A\n800\nOBJ\n").ok);   // no triangles
  // an index past the vertices is dropped, not trusted
  const auto r = parse_obj8_cai("A\n800\nOBJ\nVT 0 0 0 0 1 0 0 0\nVT 1 0 0 0 1 0 0 0\nVT 0 1 0 0 1 0 0 0\nIDX10 0 1 2 0 1 9 0 0 0 0\nTRIS 0 6\n");
  REQUIRE(r.ok);
  CHECK(r.mesh.triangle_count_cai() == 1);
}

TEST_CASE("render: the object covers the middle; the corners are background")
{
  const auto r = parse_obj8_cai(cube_obj8_cai());
  REQUIRE(r.ok);
  const auto img = render_mesh_cai(r.mesh, preview_view{}, 64, 48);
  REQUIRE(img.rgba.size() == 64u * 48u * 4u);
  auto lmbda_px = [&](int x, int y) { return &img.rgba[(static_cast<std::size_t>(y) * 64 + x) * 4]; };
  const auto* mid    = lmbda_px(32, 24);
  const auto* corner = lmbda_px(1, 1);
  CHECK(mid[0] > corner[0] + 40);   // the light grey object on the dark background
}

TEST_CASE("render: pick finds the cube's surface under the middle pixel")
{
  const auto r = parse_obj8_cai(cube_obj8_cai());
  REQUIRE(r.ok);
  const auto hit = pick_mesh_cai(r.mesh, preview_view{}, 64, 64, 32, 32);
  REQUIRE(hit.has_value());
  for (int k = 0; k < 3; ++k)
  {
    CHECK((*hit)[k] >= r.mesh.min[k] - 0.01f);
    CHECK((*hit)[k] <= r.mesh.max[k] + 0.01f);
  }
  CHECK_FALSE(pick_mesh_cai(r.mesh, preview_view{}, 64, 64, 0, 0).has_value());   // the corner: nothing
}

TEST_CASE("preview service: a file is drawn on the worker; a missing one says so")
{
  const auto dir = fs::temp_directory_path() / "mx_test_preview";
  fs::remove_all(dir);
  fs::create_directories(dir / "obj");
  std::ofstream(dir / "obj" / "box.obj") << cube_obj8_cai();

  preview_service_cai service;
  const int           client = service.client_cai();
  auto lmbda_wait = [&]() -> std::optional<preview_result> {
    for (int i = 0; i < 300; ++i)
    {
      if (auto r = service.take_result_cai(client))
        return r;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return std::nullopt;
  };

  preview_request req;
  req.file        = "box.obj";   // found as <mission folder>/obj/box.obj
  req.mission_dir = dir;
  req.width       = 40;
  req.height      = 30;
  const auto gen  = service.request_cai(client, req);
  auto       r    = lmbda_wait();
  REQUIRE(r.has_value());
  CHECK(r->generation == gen);
  CHECK(r->ok);
  CHECK(r->triangles == 12);
  CHECK(r->image.rgba.size() == 40u * 30u * 4u);

  // a double-click in the middle zooms in on the cube
  req.pick_px = std::make_pair(20, 15);
  service.request_cai(client, req);
  r = lmbda_wait();
  REQUIRE(r.has_value());
  CHECK(r->view.zoom == doctest::Approx(k_preview_pick_zoom));
  CHECK(r->view.target.has_value());

  req.file    = "missing.obj";
  req.pick_px.reset();
  service.request_cai(client, req);
  r = lmbda_wait();
  REQUIRE(r.has_value());
  CHECK_FALSE(r->ok);
  CHECK_FALSE(r->error.empty());
  fs::remove_all(dir);
}

TEST_CASE("number parse: floats and ints without the locale")
{
  const std::string text = "  -1.5e2 3.25\t7 x";
  const char*       p    = text.data();
  const char*       end  = p + text.size();
  float             f    = 0.0f;
  REQUIRE(mx::util::parse_float_cai(p, end, f));
  CHECK(f == doctest::Approx(-150.0f));
  REQUIRE(mx::util::parse_float_cai(p, end, f));
  CHECK(f == doctest::Approx(3.25f));
  std::uint32_t u = 0;
  REQUIRE(mx::util::parse_uint_cai(p, end, u));
  CHECK(u == 7u);
  CHECK_FALSE(mx::util::parse_uint_cai(p, end, u));   // "x"
  CHECK(mx::util::next_word_cai(p, end) == "x");
}

TEST_CASE("obj8: a UTF-8 BOM and a copyright after 800 are fine")
{
  const auto r = parse_obj8_cai("\xEF\xBB\xBF" "A\n800 Copyright someone\nOBJ\nVT 0 0 0 0 1 0 0 0\nVT 1 0 0 0 1 0 0 0\nVT 0 1 0 0 1 0 0 0\nIDX 0\nIDX 1\nIDX 2\nTRIS 0 3\n");
  REQUIRE(r.ok);
  CHECK(r.mesh.triangle_count_cai() == 1);
}
