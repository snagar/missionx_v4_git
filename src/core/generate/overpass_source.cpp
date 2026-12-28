// =====================================================================================
// core/generate/overpass_source.cpp
// Developer: Snagar.Dev
// build 83: see overpass_source.hpp.
// =====================================================================================

#include "core/generate/overpass_source.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>
#include <thread>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <nlohmann/json.hpp>

#include "core/engine/geo.hpp"
#include "core/generate/query_texts.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

double ms_since_cai(std::chrono::steady_clock::time_point started)
{
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

std::vector<std::string> server_lines_cai(const std::string& text)
{
  std::vector<std::string> servers;
  std::istringstream       lines(text);
  std::string              line;
  while (std::getline(lines, line))
  {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
      line.pop_back();
    const std::size_t first = line.find_first_not_of(" \t");
    if (first != std::string::npos && line[first] != '#')
      servers.push_back(line.substr(first));
  }
  return servers;
}

std::string tag_text_cai(const nlohmann::json& tags, const char* key)
{
  if (!tags.is_object())
    return {};
  const auto found = tags.find(key);
  return found != tags.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

// a fresh enough cache file's text; "" when there is none
std::string read_cache_cai(const std::filesystem::path& file)
{
  std::error_code error;
  if (!std::filesystem::is_regular_file(file, error))
    return {};
  const auto written = std::filesystem::last_write_time(file, error);
  if (error)
    return {};
  const auto age = std::filesystem::file_time_type::clock::now() - written;
  if (std::chrono::duration<double, std::ratio<3600>>(age).count() > k_overpass_cache_hours)
    return {};
  std::ifstream      input(file, std::ios::binary);
  std::ostringstream text;
  text << input.rdbuf();
  return text.str();
}

void write_cache_cai(const std::filesystem::path& file, const std::string& body)
{
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  std::ofstream output(file, std::ios::binary | std::ios::trunc);
  output << body;
  if (!output)
    LOG_WARN("generate: overpass: the cache file {} could not be written", util::to_utf8_cai(file));
}

} // namespace

std::string url_encode_cai(std::string_view text)
{
  static constexpr char k_hex[] = "0123456789ABCDEF";
  std::string            encoded;
  encoded.reserve(text.size() * 3);
  for (const char raw : text)
  {
    const auto byte = static_cast<unsigned char>(raw);
    if ((byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' || byte == '.' || byte == '~')
      encoded += static_cast<char>(byte);
    else
    {
      encoded += '%';
      encoded += k_hex[byte >> 4];
      encoded += k_hex[byte & 0x0F];
    }
  }
  return encoded;
}

std::uint64_t text_hash_cai(std::string_view text)
{
  constexpr std::uint64_t k_fnv_offset = 14695981039346656037ull;
  constexpr std::uint64_t k_fnv_prime  = 1099511628211ull;
  std::uint64_t           hash         = k_fnv_offset;
  for (const char raw : text)
  {
    hash ^= static_cast<unsigned char>(raw);
    hash *= k_fnv_prime;
  }
  return hash;
}

std::vector<place> parse_overpass_places_cai(std::string_view body, const place_query& query, std::string& error)
{
  error.clear();
  std::vector<place>   places;
  const nlohmann::json answer = nlohmann::json::parse(body.begin(), body.end(), nullptr, false);
  if (answer.is_discarded() || !answer.is_object())
  {
    error = "the answer is not JSON (the server may be busy)";
    return places;
  }
  const auto elements = answer.find("elements");
  if (elements == answer.end() || !elements->is_array())
  {
    error = answer.contains("remark") && answer["remark"].is_string() ? answer["remark"].get<std::string>() : std::string("no \"elements\" in the answer");
    return places;
  }

  const engine::geo_point from{ query.from_lat, query.from_lon };
  // 101 fix1: hospitals: the helipads in the answer (aeroway=helipad), given to the nearest hospital
  std::vector<engine::geo_point> helipads;
  auto lmbda_centre = [](const nlohmann::json& element) -> std::optional<engine::geo_point> {
    if (element.contains("lat") && element.contains("lon"))
      return engine::geo_point{ element.value("lat", 0.0), element.value("lon", 0.0) };
    if (element.contains("center") && element["center"].is_object())
      return engine::geo_point{ element["center"].value("lat", 0.0), element["center"].value("lon", 0.0) };
    return std::nullopt;
  };
  if (query.kind == place_kind::hospital)
    for (const auto& element : *elements)
      if (element.is_object() && element.contains("tags") && element["tags"].is_object() && element["tags"].value("aeroway", std::string{}) == "helipad")
        if (const auto pad = lmbda_centre(element))
          helipads.push_back(*pad);
  for (const auto& element : *elements)
  {
    if (!element.is_object())
      continue;
    const std::string type = element.value("type", std::string{});
    const auto        id   = element.value("id", static_cast<std::int64_t>(0));
    const auto        tags = element.find("tags");
    const nlohmann::json no_tags = nlohmann::json::object();
    const auto&          tag_set = tags != element.end() ? *tags : no_tags;

    place found;
    found.kind   = query.kind;
    found.id     = fmt::format("osm:{}/{}", type, id);
    found.source = "Overpass (OpenStreetMap)";

    if (query.kind == place_kind::hospital)
    {
      if (tag_text_cai(tag_set, "aeroway") == "helipad")
        continue;   // 101 fix1: a helipad, not a hospital (read above)
      if (element.contains("lat") && element.contains("lon"))
      {
        found.lat = element.value("lat", 0.0);
        found.lon = element.value("lon", 0.0);
      }
      else if (element.contains("center") && element["center"].is_object())
      {
        found.lat = element["center"].value("lat", 0.0);
        found.lon = element["center"].value("lon", 0.0);
      }
      else
        continue;
      found.name = tag_text_cai(tag_set, "name");
      if (found.name.empty())
        found.name = tag_text_cai(tag_set, "name:en");
      if (found.name.empty())
        found.name = "Hospital";
      const std::string emergency = tag_text_cai(tag_set, "emergency");
      const std::string street    = tag_text_cai(tag_set, "addr:street");
      found.detail                = "hospital";
      if (!street.empty())
        found.detail += ", " + street + (tag_text_cai(tag_set, "addr:housenumber").empty() ? "" : " " + tag_text_cai(tag_set, "addr:housenumber"));
      if (emergency == "yes")
        found.detail += " (emergency room)";
      // 101 fix1: its helipad: the nearest one within k_hospital_pad_search_m
      double nearest_m = k_hospital_pad_search_m;
      for (const auto& pad : helipads)
        if (const double away_m = engine::distance_m_cai({ found.lat, found.lon }, pad); away_m <= nearest_m)
        {
          nearest_m    = away_m;
          found.pad_at = std::make_pair(pad.lat, pad.lon);
        }
      if (found.pad_at)
        found.detail += " (helipad)";
      places.push_back(std::move(found));
      continue;
    }

    // osm_spot: a road with its points ("out geom"): one point inside the ring, seeded per road
    const auto geometry = element.find("geometry");
    if (type != "way" || geometry == element.end() || !geometry->is_array())
      continue;
    std::vector<engine::geo_point> nodes;
    for (const auto& point : *geometry)
      if (point.is_object())
        nodes.push_back({ point.value("lat", 0.0), point.value("lon", 0.0) });
    std::vector<std::size_t> inside;   // indexes of the nodes inside the ring
    for (std::size_t index = 0; index < nodes.size(); ++index)
    {
      const double distance_nm = engine::distance_m_cai(from, nodes[index]) / engine::k_m_per_nm;
      if (distance_nm >= query.min_nm && distance_nm <= query.max_nm)
        inside.push_back(index);
    }
    if (inside.empty())
      continue;
    std::mt19937_64                             road_rng(static_cast<std::uint64_t>(query.seed) ^ static_cast<std::uint64_t>(id));
    std::uniform_int_distribution<std::size_t> pick_point(0, inside.size() - 1);
    const std::size_t                           chosen = inside[pick_point(road_rng)];
    found.lat                                          = nodes[chosen].lat;
    found.lon                                          = nodes[chosen].lon;
    // build 84: the road's direction there (toward the next node; the last node: from the one before)
    if (nodes.size() > 1)
      found.way_bearing_deg = chosen + 1 < nodes.size() ? engine::bearing_deg_cai(nodes[chosen], nodes[chosen + 1])
                                                        : engine::bearing_deg_cai(nodes[chosen - 1], nodes[chosen]);
    const std::string highway                          = tag_text_cai(tag_set, "highway");
    const std::string surface                          = tag_text_cai(tag_set, "surface");
    found.name                                         = tag_text_cai(tag_set, "name");
    if (found.name.empty())
      found.name = tag_text_cai(tag_set, "ref");
    const std::string piste = tag_text_cai(tag_set, "piste:type");   // 102 fix7
    found.detail = !highway.empty() ? highway : !piste.empty() ? "ski piste " + piste : std::string("road");
    if (!surface.empty())
      found.detail += " (" + surface + ")";
    if (found.name.empty())
      found.name = found.detail;
    places.push_back(std::move(found));
  }
  return places;
}

void overpass_source_cai::set_options_cai(overpass_options options)
{
  const std::lock_guard<std::mutex> lock(m_options_mutex);
  m_options = std::move(options);
}

overpass_options overpass_source_cai::options_cai() const
{
  overpass_options options;
  {
    const std::lock_guard<std::mutex> lock(m_options_mutex);
    options = m_options;
  }
  if (options.servers.empty() && !options.from_settings)
  {
    // nothing set by the host (the tests): the query texts' servers, at most k_overpass_max_servers
    options.servers = server_lines_cai(query_text_cai(k_text_overpass_servers));
    if (options.servers.size() > static_cast<std::size_t>(k_overpass_max_servers))
      options.servers.resize(static_cast<std::size_t>(k_overpass_max_servers));
  }
  options.tries = std::max(1, options.tries);
  return options;
}

overpass_source_cai::overpass_source_cai(std::filesystem::path cache_folder, http_fetch_fn fetch)
  : m_cache_folder(std::move(cache_folder)), m_fetch(std::move(fetch))
{
  if (!m_fetch)
    m_fetch = [](const util::http_request& request) { return util::http_request_cai(request); };
}

bool overpass_source_cai::serves_cai(place_kind kind) const
{
  return kind == place_kind::hospital || kind == place_kind::osm_spot;
}

// build 91: a short reason for the review and the status bar ("no connection", "time-out"); the
// full text from curl goes to the log
std::string short_reason_cai(const std::string& error)
{
  std::string lower = error;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
  if (lower.find("timed out") != std::string::npos || lower.find("timeout") != std::string::npos || lower.find("time-out") != std::string::npos)
    return "time-out";
  if (lower.find("connect") != std::string::npos)
    return "no connection";
  if (lower.find("resolve") != std::string::npos)
    return "name not found";
  if (lower.find("ssl") != std::string::npos || lower.find("certificate") != std::string::npos)
    return "secure connection failed";
  if (lower.find("cancel") != std::string::npos)
    return "cancelled";
  return error.size() > k_short_reason_max ? error.substr(0, k_short_reason_max) + "..." : (error.empty() ? std::string("no answer") : error);
}

source_result overpass_source_cai::find_cai(const place_query& query, const cancel_check& cancel)
{
  const std::lock_guard<std::mutex> lock(m_mutex);
  const auto                        started = std::chrono::steady_clock::now();
  source_result                     result;
  if (!serves_cai(query.kind))
  {
    result.error = fmt::format("{} has no {}", name_cai(), place_kind_key_cai(query.kind));
    return result;
  }

  const char*       text_name = query.kind == place_kind::hospital ? k_text_overpass_hospital
                                : query.way_kind == "piste"         ? k_text_overpass_pistes   // 102 fix7
                                                                    : k_text_overpass_roads;
  const geo_box     box       = box_on_grid_cai(box_around_cai(query.from_lat, query.from_lon, query.max_nm * k_overpass_box_margin), k_overpass_grid_deg);
  const std::string bbox      = fmt::format("{:.4f},{:.4f},{:.4f},{:.4f}", box.south, box.west, box.north, box.east);
  // build 84: the OSM classes of the search (a scenario's), else the defaults for roads / trails
  const auto        classes   = safe_class_names_cai(query.way_classes);
  const std::string class_text =
    !classes.empty()            ? fmt::format("{}", fmt::join(classes, "|"))
    : query.way_kind == "trail" ? std::string(k_default_trail_classes)
    : query.way_kind == "piste" ? std::string(k_default_piste_classes)
                                : std::string(k_default_road_classes);
  const std::string filled =
    fill_text_cai(query_text_cai(text_name), { { "bbox", bbox }, { "limit", std::to_string(k_overpass_limit) }, { "classes", class_text } });
  const std::filesystem::path cache_file =
    m_cache_folder.empty() ? std::filesystem::path{} : m_cache_folder / fmt::format("{:016x}.json", text_hash_cai(filled));
  result.asked = fmt::format("{} bbox {}", text_name, bbox);

  // step 1: the cache
  std::string body;
  if (!cache_file.empty())
  {
    body = read_cache_cai(cache_file);
    if (!body.empty())
    {
      std::string cache_error;
      parse_overpass_places_cai(body, query, cache_error);
      if (cache_error.empty())
        LOG_INFO("generate: overpass: \"{}\" from the cache {} ({} bytes)", text_name, util::to_utf8_cai(cache_file.filename()), body.size());
      else
      {
        LOG_WARN("generate: overpass: the cache file {} is not usable ({}): asking a server", util::to_utf8_cai(cache_file.filename()), cache_error);
        body.clear();
      }
    }
  }

  // step 2: the servers, one after the other (build 88: the pilot's list and tries, a wait after
  // "429 too many requests", a time limit for the whole search)
  std::string parse_error;
  if (body.empty())
  {
    const overpass_options options = options_cai();
    if (options.servers.empty())
    {
      result.error      = "no Overpass server is ticked (Settings > Generate)";
      result.elapsed_ms = ms_since_cai(started);
      return result;
    }
    // build 91: one short entry per server ("overpass-api.de: 502", "localhost:8080: no connection"),
    // the last reason of its tries; the full error is in the log only
    std::vector<std::pair<std::string, std::string>> failures;
    auto lmbda_fail = [&failures](const std::string& host, const std::string& why) {
      for (auto& [known, reason] : failures)
        if (known == host)
        {
          reason = why;
          return;
        }
      failures.emplace_back(host, why);
    };
    auto lmbda_over_time = [&]() { return ms_since_cai(started) > options.search_limit_sec * 1000.0; };
    for (std::size_t server_index = 0; server_index < options.servers.size() && body.empty() && !lmbda_over_time(); ++server_index)
    {
      const std::string& server = options.servers[server_index];
      for (int try_number = 1; try_number <= options.tries && body.empty() && !lmbda_over_time(); ++try_number)
      {
        if (cancel && cancel())
        {
          result.cancelled  = true;
          result.elapsed_ms = ms_since_cai(started);
          return result;
        }
        util::http_request request;
        request.url       = server;
        request.post_body = "data=" + url_encode_cai(filled);
        request.headers   = { k_overpass_post_header };
        request.timeout_s = k_overpass_timeout_s;
        request.max_body  = k_overpass_max_body;
        request.cancel    = cancel;
        log_sent_text_cai("generate: overpass", text_name,
                          fmt::format("{} (server {} of {}, try {} of {})", server, server_index + 1, options.servers.size(), try_number, options.tries), filled);
        const auto              sent_at = std::chrono::steady_clock::now();
        const util::http_result answer  = m_fetch(request);
        const double            took_ms = ms_since_cai(sent_at);
        if (cancel && cancel())
        {
          result.cancelled  = true;
          result.elapsed_ms = ms_since_cai(started);
          return result;
        }
        const std::string host = util::http_host_cai(server);
        if (!answer.ok)
        {
          const std::string why = answer.status != 0 ? std::to_string(answer.status) : (answer.error.empty() ? std::string("no answer") : answer.error);
          lmbda_fail(host, answer.status != 0 ? std::to_string(answer.status) : short_reason_cai(answer.error));
          LOG_WARN("generate: overpass: {} failed after {:.0f} ms (try {} of {}): {}", host, took_ms, try_number, options.tries, answer.error);
          // "too many requests": wait before the next try (Cancel still works)
          if (answer.status == 429 && options.retry_wait_sec > 0.0 && try_number < options.tries)
            for (double waited = 0.0; waited < options.retry_wait_sec && !(cancel && cancel()); waited += 0.1)
              std::this_thread::sleep_for(std::chrono::milliseconds(100));
          continue;
        }
        std::string check_error;
        parse_overpass_places_cai(answer.body, query, check_error);
        if (!check_error.empty())
        {
          lmbda_fail(host, "not JSON");
          LOG_WARN("generate: overpass: {} answered {} bytes in {:.0f} ms that could not be read: {}", host, answer.body.size(), took_ms, check_error);
          parse_error = check_error;
          continue;
        }
        LOG_INFO("generate: overpass: {} answered {} bytes in {:.0f} ms", host, answer.body.size(), took_ms);
        body = answer.body;
        if (!cache_file.empty())
          write_cache_cai(cache_file, body);
      }
    }
    if (body.empty())
    {
      if (lmbda_over_time())
        failures.emplace_back("time limit", fmt::format("{:.0f} s", options.search_limit_sec));
      std::vector<std::string> lines;
      for (const auto& [host, reason] : failures)
        lines.push_back(fmt::format("{}: {}", host, reason));
      result.error = !parse_error.empty() && failures.size() == 1 ? parse_error : fmt::format("did not answer ({})", fmt::join(lines, ", "));
      result.elapsed_ms = ms_since_cai(started);
      return result;
    }
  }

  // step 3: the places
  result.places = parse_overpass_places_cai(body, query, parse_error);
  if (!parse_error.empty())
    result.error = parse_error;
  LOG_INFO("generate: overpass: \"{}\": {} places", text_name, result.places.size());
  result.elapsed_ms = ms_since_cai(started);
  return result;
}

} // namespace mx::generate
