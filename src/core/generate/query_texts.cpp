// =====================================================================================
// core/generate/query_texts.cpp
// Developer: Snagar.Dev
// build 82: see query_texts.hpp.
// =====================================================================================

#include "core/generate/query_texts.hpp"

#include <map>
#include <mutex>

#include "core/log/log.hpp"

namespace mx::generate
{

namespace
{

struct builtin_text
{
  const char* name;
  const char* text;
};

// v3 (mxconst.h): the Overpass servers in v3's order, and its road query ({{bbox}} there)
constexpr builtin_text k_builtin_texts[] = {
  { k_text_overpass_servers,
    "https://overpass.kumi.systems/api/interpreter\n"
    "https://overpass-api.de/api/interpreter\n"
    "https://overpass.private.coffee/api/interpreter" },
  { k_text_overpass_roads,
    "[timeout:25];way[\"highway\"~\"(primary|secondary|tertiary|residential|living_street|track)\"]({bbox});out geom;" },
  { k_text_overpass_hospital,
    "[out:json][timeout:25];(node[\"amenity\"=\"hospital\"]({bbox});way[\"amenity\"=\"hospital\"]({bbox});"
    "node[\"aeroway\"=\"helipad\"]({bbox});way[\"aeroway\"=\"helipad\"]({bbox}););out center tags;" },
};

std::mutex&                         overrides_mutex_cai()
{
  static std::mutex guard;
  return guard;
}

std::map<std::string, std::string, std::less<>>& overrides_cai()
{
  static std::map<std::string, std::string, std::less<>> texts;
  return texts;
}

} // namespace

std::string query_text_cai(std::string_view name)
{
  {
    const std::lock_guard<std::mutex> lock(overrides_mutex_cai());
    const auto&                       texts = overrides_cai();
    if (const auto found = texts.find(name); found != texts.end())
      return found->second;
  }
  for (const auto& builtin : k_builtin_texts)
    if (name == builtin.name)
      return builtin.text;
  LOG_WARN("generate: no text named \"{}\"", name);
  return {};
}

std::vector<std::string> query_text_names_cai()
{
  std::vector<std::string> names;
  for (const auto& builtin : k_builtin_texts)
    names.emplace_back(builtin.name);
  return names;
}

void set_query_text_override_cai(std::string_view name, std::string text)
{
  const std::lock_guard<std::mutex> lock(overrides_mutex_cai());
  overrides_cai()[std::string(name)] = std::move(text);
  LOG_INFO("generate: text \"{}\" replaced ({} characters)", name, overrides_cai()[std::string(name)].size());
}

void clear_query_text_overrides_cai()
{
  const std::lock_guard<std::mutex> lock(overrides_mutex_cai());
  overrides_cai().clear();
}

std::string fill_text_cai(std::string_view text, const text_values& values)
{
  std::string filled;
  filled.reserve(text.size());
  std::size_t position = 0;
  while (position < text.size())
  {
    const std::size_t open = text.find('{', position);
    if (open == std::string_view::npos)
    {
      filled.append(text.substr(position));
      break;
    }
    filled.append(text.substr(position, open - position));
    const std::size_t close = text.find('}', open + 1);
    if (close == std::string_view::npos)
    {
      filled.append(text.substr(open));
      break;
    }
    const std::string_view key     = text.substr(open + 1, close - open - 1);
    bool                   replaced = false;
    for (const auto& [value_key, value] : values)
      if (value_key == key)
      {
        filled.append(value);
        replaced = true;
        break;
      }
    if (!replaced)
      filled.append(text.substr(open, close - open + 1));   // not ours (Overpass and JSON use braces too)
    position = close + 1;
  }
  return filled;
}

void log_sent_text_cai(std::string_view area, std::string_view name, std::string_view sent_to, std::string_view text)
{
  LOG_INFO("{}: sending \"{}\" to {} ({} characters):\n{}", area, name, sent_to, text.size(), text);
}

} // namespace mx::generate
