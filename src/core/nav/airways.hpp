#pragma once
// =====================================================================================
// core/nav/airways.hpp
// Developer: Snagar.Dev
//
// Role: build 115: X-Plane's airway network (earth_awy.dat, format 1100), in memory.
//   A line: "ABBOT K5 11 AZERO K5 11 N 2 180 450 J20-J22"
//     the first end (ident, region, type: 11 fix, 2 NDB, 3 VHF navaid), the second end, the
//     direction (N both ways, F first to second only, B second to first only), the level
//     (1 low, 2 high), the lowest and highest flight level, the airways (joined by "-").
//   The ends' places come from the fixes and navaids already read (a resolver given by the
//   caller: nav_index_cai). Nothing of it is written anywhere; only counts are logged.
//   walk_cai() follows one airway from a fix to another (build 115: the route text's airways);
//   build 116 searches the whole network (IFR).
//
// Classes:
//   airway_network_cai - the nodes (fixes / navaids on airways) and the segments.
// =====================================================================================

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mx::nav
{

// an airway end's type in earth_awy.dat
inline constexpr int k_awy_type_fix = 11;
inline constexpr int k_awy_type_ndb = 2;
inline constexpr int k_awy_type_vhf = 3;

struct airway_node
{
  std::string ident;
  std::string region;
  int         type{ k_awy_type_fix };
  double      lat{ 0.0 };
  double      lon{ 0.0 };
};

struct airway_edge
{
  std::uint32_t to{ 0 };          // a node
  std::uint32_t airway{ 0 };      // the airway's name (airway_name_cai)
  std::uint8_t  level{ 1 };       // 1 low, 2 high
  std::int16_t  base_fl{ 0 };     // the lowest flight level
  std::int16_t  top_fl{ 999 };    // the highest
  bool          allowed{ true };  // false: the one-way segment's other way (kept to tell why a walk fails)
};

// 116 fix5: a segment as drawn on the map (once, not per direction)
struct airway_segment
{
  std::uint32_t a{ 0 };          // nodes
  std::uint32_t b{ 0 };
  std::uint32_t airway{ 0 };
  std::uint8_t  level{ 1 };      // 1 low, 2 high
  char          direction{ 'N' };   // N both ways, F a->b only, B b->a only
  std::int16_t  base_fl{ 0 };       // 116 fix6: the hover's text
  std::int16_t  top_fl{ 999 };
};

inline constexpr int k_airway_level_low  = 1;   // the level bits for segments_in_box_cai
inline constexpr int k_airway_level_high = 2;

struct airway_stats
{
  std::size_t lines{ 0 };
  std::size_t segments{ 0 };
  std::size_t nodes{ 0 };
  std::size_t airways{ 0 };
  std::size_t ends_not_found{ 0 };   // an end whose fix / navaid is not in the data
  bool        stopped{ false };
};

enum class airway_walk_status
{
  ok,
  no_data,          // no airways read
  unknown_airway,   // no airway of that name
  entry_not_on,     // the fix before it is not on the airway
  exit_not_on,      // the fix after it is not on the airway (from that entry)
  wrong_way,        // only against a one-way segment
};

struct airway_walk
{
  airway_walk_status       status{ airway_walk_status::no_data };
  std::vector<airway_node> fixes;   // after the entry, up to and including the exit
};

class airway_network_cai
{
public:
  // the place of an end (ident, region, type): nullopt when the data does not have it
  using resolver_fn = std::function<std::optional<std::pair<double, double>>(const std::string& ident, const std::string& region, int type)>;

  bool load_file_cai(const std::filesystem::path& file, const resolver_fn& resolve, const std::atomic<bool>* stop = nullptr);
  void load_text_cai(std::string_view text, const resolver_fn& resolve);   // tests

  [[nodiscard]] bool                empty_cai() const { return m_edges.empty(); }
  [[nodiscard]] const airway_stats& stats_cai() const { return m_stats; }
  [[nodiscard]] const std::vector<airway_node>&              nodes_cai() const { return m_nodes; }
  [[nodiscard]] const std::vector<std::vector<airway_edge>>& edges_cai() const { return m_edges; }
  [[nodiscard]] const std::string&                           airway_name_cai(std::uint32_t id) const { return m_airway_names[id]; }
  [[nodiscard]] std::optional<std::uint32_t>                 airway_id_cai(const std::string& name) const;

  // 116 fix5: the map: the segments with an end or a part in the box (1 degree squares), of the
  // levels in "levels" (k_airway_level_low | k_airway_level_high); each once
  [[nodiscard]] std::vector<std::uint32_t> segments_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int levels) const;
  [[nodiscard]] const airway_segment&      segment_cai(std::uint32_t id) const { return m_segments[id]; }
  [[nodiscard]] std::size_t                segment_count_cai() const { return m_segments.size(); }

  // follows "airway" from the fix "entry_ident" (the one nearest entry_lat / entry_lon that is on
  // the airway) to the first fix named "exit_ident" along it
  [[nodiscard]] airway_walk walk_cai(const std::string& airway, const std::string& entry_ident, double entry_lat, double entry_lon,
                                     const std::string& exit_ident) const;

private:
  void          add_line_cai(std::string_view line, const resolver_fn& resolve);
  std::optional<std::uint32_t> node_cai(const std::string& ident, const std::string& region, int type, const resolver_fn& resolve);
  std::uint32_t airway_cai(const std::string& name);

  std::vector<airway_node>                                    m_nodes;
  std::vector<std::vector<airway_edge>>                       m_edges;          // by node
  std::unordered_map<std::string, std::uint32_t>              m_node_by_key;    // "ident|region|type"
  std::unordered_map<std::string, std::vector<std::uint32_t>> m_nodes_by_ident;
  std::vector<std::string>                                    m_airway_names;
  std::unordered_map<std::string, std::uint32_t>              m_airway_by_name;
  std::unordered_map<std::string, bool>                       m_missing;        // ends not found (counted once)
  std::vector<airway_segment>                                 m_segments;       // 116 fix5: for the map
  std::unordered_map<int, std::vector<std::uint32_t>>         m_cells;          // 116 fix5: 1 degree squares -> segments
  void index_segment_cai(std::uint32_t id);
  airway_stats                                                m_stats;
};

} // namespace mx::nav
