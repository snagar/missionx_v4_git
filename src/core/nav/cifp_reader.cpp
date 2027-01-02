// =====================================================================================
// core/nav/cifp_reader.cpp
// Developer: Snagar.Dev
//
// Role:
//   The CIFP reader (see cifp_reader.hpp).
// =====================================================================================

#include "core/nav/cifp_reader.hpp"

#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "core/db/text_lines.hpp"

namespace mx::nav
{

namespace
{

constexpr int k_leg_min_fields = 29;   // up to the vertical angle

std::string_view trim_cai(std::string_view s)
{
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
    s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
    s.remove_suffix(1);
  return s;
}

// The fields between ',' (no trimming; ';' ends a group).
void split_fields_cai(std::string_view s, std::vector<std::string_view>& out)
{
  out.clear();
  std::size_t start = 0;
  for (std::size_t i = 0; i <= s.size(); ++i)
  {
    if (i == s.size() || s[i] == ',' || s[i] == ';')
    {
      out.push_back(s.substr(start, i - start));
      start = i + 1;
    }
  }
}

// digits only (after trimming): the value; std::nullopt when empty or not a number
std::optional<int> int_field_cai(std::string_view f)
{
  f = trim_cai(f);
  if (f.empty())
    return std::nullopt;
  bool neg = false;
  if (f.front() == '-' || f.front() == '+')
  {
    neg = f.front() == '-';
    f.remove_prefix(1);
  }
  if (f.empty())
    return std::nullopt;
  int v = 0;
  for (char c : f)
  {
    if (c < '0' || c > '9')
      return std::nullopt;
    v = v * 10 + (c - '0');
  }
  return neg ? -v : v;
}

// "2308" -> 230.8 (tenths)
std::optional<double> tenths_cai(std::string_view f)
{
  const auto v = int_field_cai(f);
  return v ? std::optional<double>(*v / 10.0) : std::nullopt;
}

std::optional<altitude> altitude_cai(std::string_view f)
{
  f = trim_cai(f);
  if (f.empty())
    return std::nullopt;
  if (f.size() > 2 && f[0] == 'F' && f[1] == 'L')
  {
    const auto v = int_field_cai(f.substr(2));
    if (!v)
      return std::nullopt;
    return altitude{ *v * 100, true };
  }
  const auto v = int_field_cai(f);
  if (!v)
    return std::nullopt;
  return altitude{ *v, false };
}

alt_rule alt_rule_cai(char c)
{
  switch (c)
  {
    case ' ':
    case '@': return alt_rule::at;
    case '+': return alt_rule::at_or_above;
    case '-': return alt_rule::at_or_below;
    case 'B': return alt_rule::between;
    case 'C': return alt_rule::at_or_above;   // "at or above alt2" form: alt2 is copied into alt1 below
    case 'G': case 'H': case 'I': case 'J': case 'V': case 'X': case 'Y': return alt_rule::glide_slope;
    default: return alt_rule::at;
  }
}

char char_field_cai(std::string_view f)
{
  f = trim_cai(f);
  return f.empty() ? ' ' : f.front();
}

fix_ref fix_ref_cai(std::string_view ident, std::string_view region, std::string_view section, std::string_view subsection)
{
  fix_ref r;
  r.ident      = std::string(trim_cai(ident));
  r.region     = std::string(trim_cai(region));
  r.section    = section.empty() ? ' ' : section.front();
  r.subsection = subsection.empty() ? ' ' : subsection.front();
  return r;
}

proc_leg leg_cai(const std::vector<std::string_view>& f)
{
  proc_leg l;
  l.sequence    = int_field_cai(f[0]).value_or(0);
  l.route_type  = char_field_cai(f[1]);
  l.fix         = fix_ref_cai(f[4], f[5], f[6], f[7]);
  l.description = std::string(f[8]);
  l.turn        = char_field_cai(f[9]);
  l.path_term   = std::string(trim_cai(f[11]));
  l.navaid      = fix_ref_cai(f[13], f[14], f[15], f[16]);
  if (const auto v = int_field_cai(f[17]))
    l.arc_radius_nm = *v / 1000.0;   // "002500" = 2.500 nm
  l.theta_deg = tenths_cai(f[18]);
  l.rho_nm    = tenths_cai(f[19]);
  {
    auto c = trim_cai(f[20]);
    if (!c.empty() && c.back() == 'T')
    {
      l.course_true = true;
      c.remove_suffix(1);
      if (const auto v = int_field_cai(c))
        l.course_deg = static_cast<double>(*v);   // "233T": whole degrees, true
    }
    else
      l.course_deg = tenths_cai(c);
  }
  {
    auto d = trim_cai(f[21]);
    if (!d.empty() && d.front() == 'T')
      l.hold_minutes = tenths_cai(d.substr(1));
    else
      l.distance_nm = tenths_cai(d);
  }
  l.alt_code = f[22].empty() ? ' ' : f[22].front();
  l.alt1     = altitude_cai(f[23]);
  l.alt2     = altitude_cai(f[24]);
  if (l.alt1 || l.alt2)
  {
    l.alt = alt_rule_cai(l.alt_code);
    if (l.alt_code == 'C' && l.alt2)
      l.alt1 = l.alt2;
  }
  if (const auto t = int_field_cai(f[25]))
    l.transition_alt_ft = *t;
  l.speed_rule = f[26].empty() ? ' ' : f[26].front();
  l.speed_kt   = int_field_cai(f[27]);
  if (const auto a = int_field_cai(f[28]))
    l.vertical_angle_deg = *a / 100.0;
  if (f.size() > 33)
    l.center = fix_ref_cai(f[30], f[31], f[32], f[33]);
  return l;
}

class cifp_parser
{
public:
  explicit cifp_parser(cifp_airport& out) : m_out(out) {}

  void line_cai(std::string_view line)
  {
    ++m_out.lines;
    const auto colon = line.find(':');
    if (colon == std::string_view::npos)
      return;
    const std::string_view kind = line.substr(0, colon);
    const std::string_view rest = line.substr(colon + 1);
    if (kind == "APPCH" || kind == "SID" || kind == "STAR")
      leg_line_cai(kind == "APPCH" ? proc_kind::approach : (kind == "SID" ? proc_kind::sid : proc_kind::star), rest);
    else if (kind == "RWY")
      runway_line_cai(rest);
    else if (kind == "PRDAT")
      prdat_line_cai(rest);
  }

private:
  void leg_line_cai(proc_kind kind, std::string_view rest)
  {
    split_fields_cai(rest, m_fields);
    if (m_fields.size() < static_cast<std::size_t>(k_leg_min_fields))
    {
      ++m_out.bad_lines;
      return;
    }
    const std::string ident(trim_cai(m_fields[2]));
    const std::string trans(trim_cai(m_fields[3]));
    const proc_leg    leg = leg_cai(m_fields);
    if (ident.empty())
    {
      ++m_out.bad_lines;
      return;
    }
    // the procedure: the last one when it is the same (lines come grouped)
    if (m_proc < 0 || m_out.procedures[static_cast<std::size_t>(m_proc)].kind != kind
        || m_out.procedures[static_cast<std::size_t>(m_proc)].ident != ident)
    {
      m_proc = -1;
      for (std::size_t i = 0; i < m_out.procedures.size(); ++i)
        if (m_out.procedures[i].kind == kind && m_out.procedures[i].ident == ident)
          m_proc = static_cast<int>(i);
      if (m_proc < 0)
      {
        procedure p;
        p.kind  = kind;
        p.ident = ident;
        m_out.procedures.push_back(std::move(p));
        m_proc = static_cast<int>(m_out.procedures.size() - 1);
      }
    }
    auto& p = m_out.procedures[static_cast<std::size_t>(m_proc)];
    // the transition: name + route type (a SID's runway part and its en-route part may
    // share no name, but they differ in route type)
    proc_transition* t = nullptr;
    for (auto& x : p.transitions)
      if (x.name == trans && x.route_type == leg.route_type)
        t = &x;
    if (t == nullptr)
    {
      proc_transition nt;
      nt.name       = trans;
      nt.route_type = leg.route_type;
      p.transitions.push_back(std::move(nt));
      t = &p.transitions.back();
    }
    t->legs.push_back(leg);
  }

  void prdat_line_cai(std::string_view rest)
  {
    if (m_proc < 0)
      return;
    split_fields_cai(rest, m_fields);
    auto& p = m_out.procedures[static_cast<std::size_t>(m_proc)];
    // pairs: flag ("A" = authorized), level name
    for (std::size_t i = 0; i + 1 < m_fields.size(); i += 2)
    {
      const auto flag  = trim_cai(m_fields[i]);
      const auto level = trim_cai(m_fields[i + 1]);
      if (flag == "A" && !level.empty())
      {
        const std::string s(level);
        bool              have = false;
        for (const auto& x : p.rnav_levels)
          have = have || x == s;
        if (!have)
          p.rnav_levels.push_back(s);
      }
    }
  }

  // RWY:RW05 ,-0338,      ,02462, ,IFRC,1,   ;N47362709,W117405406,0000;
  void runway_line_cai(std::string_view rest)
  {
    split_fields_cai(rest, m_fields);
    if (m_fields.size() < 10)
    {
      ++m_out.bad_lines;
      return;
    }
    cifp_runway r;
    r.ident             = std::string(trim_cai(m_fields[0]));
    r.threshold_elev_ft = int_field_cai(m_fields[3]).value_or(0);
    r.localizer         = std::string(trim_cai(m_fields[5]));
    r.ils_category      = int_field_cai(m_fields[6]).value_or(0);
    const auto lat      = arinc_lat_lon_cai(trim_cai(m_fields[8]));
    const auto lon      = arinc_lat_lon_cai(trim_cai(m_fields[9]));
    if (r.ident.empty() || !lat || !lon)
    {
      ++m_out.bad_lines;
      return;
    }
    r.lat          = *lat;
    r.lon          = *lon;
    r.displaced_ft = m_fields.size() > 10 ? int_field_cai(m_fields[10]).value_or(0) : 0;
    m_out.runways.push_back(std::move(r));
  }

  cifp_airport&                 m_out;
  std::vector<std::string_view> m_fields;
  int                           m_proc{ -1 };
};

} // namespace

const proc_transition* procedure::find_cai(const std::string& name) const
{
  for (const auto& t : transitions)
    if (t.name == name)
      return &t;
  return nullptr;
}

const proc_transition* procedure::final_cai() const
{
  if (kind != proc_kind::approach)
    return nullptr;
  for (const auto& t : transitions)
    if (t.route_type != 'A')
      return &t;
  return nullptr;
}

std::vector<std::string> procedure::runways_cai() const
{
  std::vector<std::string> out;
  if (kind == proc_kind::approach)
  {
    const auto rw = runway_of_approach_cai(ident);
    if (!rw.empty())
      out.push_back(rw);
    return out;
  }
  for (const auto& t : transitions)
  {
    if (t.name.size() >= 4 && t.name.compare(0, 2, "RW") == 0)
    {
      // "RW04B" = both RW04L and RW04R
      if (t.name.size() == 5 && t.name[4] == 'B')
      {
        out.push_back(t.name.substr(0, 4) + "L");
        out.push_back(t.name.substr(0, 4) + "R");
      }
      else
        out.push_back(t.name);
    }
    else if (t.name == "ALL")
      out.push_back("ALL");
  }
  return out;
}

const procedure* cifp_airport::find_cai(proc_kind kind, const std::string& ident) const
{
  for (const auto& p : procedures)
    if (p.kind == kind && p.ident == ident)
      return &p;
  return nullptr;
}

const cifp_runway* cifp_airport::runway_cai(const std::string& ident) const
{
  for (const auto& r : runways)
    if (r.ident == ident)
      return &r;
  return nullptr;
}

cifp_airport read_cifp_text_cai(const std::string& icao, std::string_view text)
{
  cifp_airport out;
  out.icao = icao;
  cifp_parser parser(out);
  mx::db::for_each_line_cai(text, [&](std::string_view line) {
    parser.line_cai(line);
    return true;
  });
  return out;
}

std::optional<cifp_airport> read_cifp_file_cai(const std::filesystem::path& file, const std::string& icao)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
    return std::nullopt;
  std::ostringstream ss;
  ss << in.rdbuf();
  return read_cifp_text_cai(icao, ss.str());
}

std::string approach_type_text_cai(const std::string& ident)
{
  if (ident.empty())
    return {};
  switch (ident.front())
  {
    case 'B': return "LOC/BC";
    case 'D': return "VOR/DME";
    case 'F': return "FMS";
    case 'G': return "IGS";
    case 'H': return "RNP";
    case 'I': return "ILS";
    case 'J': return "GLS";
    case 'L': return "LOC";
    case 'N': return "NDB";
    case 'P': return "GPS";
    case 'Q': return "NDB/DME";
    case 'R': return "RNAV";
    case 'S': return "VOR/DME";
    case 'T': return "TACAN";
    case 'U': return "SDF";
    case 'V': return "VOR";
    case 'X': return "LDA";
    default: return std::string(1, ident.front());
  }
}

std::string runway_of_approach_cai(const std::string& ident)
{
  if (ident.size() < 3 || !std::isdigit(static_cast<unsigned char>(ident[1])) || !std::isdigit(static_cast<unsigned char>(ident[2])))
    return {};
  std::string rw = "RW" + ident.substr(1, 2);
  if (ident.size() > 3 && (ident[3] == 'L' || ident[3] == 'R' || ident[3] == 'C'))
    rw.push_back(ident[3]);
  return rw;
}

namespace
{
std::string alt_cai(const altitude& a)
{
  return a.flight_level ? "FL" + std::to_string(a.feet / 100) : std::to_string(a.feet);
}
} // namespace

std::string altitude_text_cai(const proc_leg& leg)
{
  if (!leg.alt1)
    return {};
  switch (leg.alt)
  {
    case alt_rule::at_or_above: return alt_cai(*leg.alt1) + "+";
    case alt_rule::at_or_below: return alt_cai(*leg.alt1) + "-";
    case alt_rule::between: return leg.alt2 ? alt_cai(*leg.alt1) + "/" + alt_cai(*leg.alt2) : alt_cai(*leg.alt1) + "-";   // upper / lower
    default: return alt_cai(*leg.alt1);
  }
}

std::string speed_text_cai(const proc_leg& leg)
{
  if (!leg.speed_kt)
    return {};
  const std::string kt = std::to_string(*leg.speed_kt);
  if (leg.speed_rule == '+')
    return kt + "+";
  if (leg.speed_rule == '-')
    return kt + "-";
  return kt;
}

std::string leg_text_cai(const proc_leg& l)
{
  auto crs = [&]() {
    if (!l.course_deg)
      return std::string("?");
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%03.0f%s", *l.course_deg, l.course_true ? "T" : "");
    return std::string(buf);
  };
  auto nm = [](double v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return std::string(buf);
  };
  const std::string fix   = l.fix.ident;
  const std::string nav   = l.navaid.ident;
  const std::string alt   = altitude_text_cai(l);
  const std::string to_alt = alt.empty() ? std::string("an altitude") : alt + " ft";
  const std::string dme   = l.distance_nm ? nm(*l.distance_nm) + " nm DME " + nav : std::string("a DME distance");
  auto deg3 = [](double v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%03.0f", v);
    return std::string(buf);
  };
  const std::string radial = l.theta_deg ? nav + " radial " + deg3(*l.theta_deg) : nav + " radial";
  std::string       turn  = l.turn == 'R' ? "Turn right, " : (l.turn == 'L' ? "Turn left, " : "");
  const std::string& p    = l.path_term;
  std::string        s;
  if (p == "IF")
    return "Start at " + fix;
  if (p == "TF")
    s = "Track to " + fix;
  else if (p == "CF")
    s = "Course " + crs() + " to " + fix;
  else if (p == "DF")
    s = "Direct to " + fix;
  else if (p == "FA")
    s = "From " + fix + " course " + crs() + " to " + to_alt;
  else if (p == "FC")
    s = "From " + fix + " course " + crs() + (l.distance_nm ? " for " + nm(*l.distance_nm) + " nm" : std::string{});
  else if (p == "FD")
    s = "From " + fix + " course " + crs() + " to " + dme;
  else if (p == "FM")
    s = "From " + fix + " course " + crs() + ", then vectors";
  else if (p == "CA")
    s = "Climb on course " + crs() + " to " + to_alt;
  else if (p == "CD")
    s = "Course " + crs() + " to " + dme;
  else if (p == "CI")
    s = "Course " + crs() + " to intercept the next leg";
  else if (p == "CR")
    s = "Course " + crs() + " to " + radial;
  else if (p == "RF")
    s = "Arc around " + l.center.ident + " to " + fix;
  else if (p == "AF")
    s = "DME arc " + (l.rho_nm ? nm(*l.rho_nm) + " nm " : std::string{}) + nav + " to " + fix;
  else if (p == "VA")
    s = "Climb on heading " + crs() + " to " + to_alt;
  else if (p == "VD")
    s = "Heading " + crs() + " to " + dme;
  else if (p == "VI")
    s = "Heading " + crs() + " to intercept the next leg";
  else if (p == "VM")
    s = "Heading " + crs() + ", then vectors";
  else if (p == "VR")
    s = "Heading " + crs() + " to " + radial;
  else if (p == "PI")
    s = "Procedure turn at " + fix + ": outbound " + crs() + (l.turn == 'L' ? ", left turn" : ", right turn");
  else if (p == "HA" || p == "HF" || p == "HM")
  {
    s = "Hold at " + fix + ": inbound " + crs() + (l.turn == 'L' ? ", left turns" : ", right turns");
    if (l.hold_minutes)
      s += ", " + nm(*l.hold_minutes) + " min";
    else if (l.distance_nm)
      s += ", " + nm(*l.distance_nm) + " nm legs";
    s += p == "HA" ? " (until " + to_alt + ")" : (p == "HF" ? " (one turn)" : "");
    turn.clear();
  }
  else
    s = p + " " + fix;
  if (p == "PI")
    turn.clear();
  if (turn.empty())
    return s;
  // "Turn right, climb ..." (but "Turn right, DME arc ...")
  const bool word = s.size() > 1 && std::islower(static_cast<unsigned char>(s[1]));
  return turn + (word ? static_cast<char>(std::tolower(static_cast<unsigned char>(s[0]))) : s[0]) + s.substr(1);
}

std::string missed_approach_text_cai(const procedure& p)
{
  const proc_transition* fin = p.final_cai();
  if (fin == nullptr)
    return {};
  std::string out;
  bool        after = false;
  for (const auto& l : fin->legs)
  {
    if (!after)
    {
      after = l.is_map();
      continue;
    }
    std::string part = leg_text_cai(l);
    // a leg to a fix with an altitude: add it (the climbing legs say it already)
    const std::string& pt  = l.path_term;
    const std::string  alt = altitude_text_cai(l);
    if (!alt.empty() && pt != "CA" && pt != "VA" && pt != "FA" && pt != "HA")
      part += " (" + alt + " ft)";
    if (!out.empty())
    {
      out += ", then ";
      if (part.size() > 1 && std::islower(static_cast<unsigned char>(part[1])))
        part[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(part[0])));
    }
    out += part;
  }
  if (!out.empty())
    out += ".";
  return out;
}

std::string fix_role_text_cai(const proc_leg& leg)
{
  if (leg.description.size() < 4)
    return {};
  switch (leg.description[3])
  {
    case 'A':
    case 'C':
    case 'D': return "IAF";
    case 'B':
    case 'I': return "IF";
    case 'F': return "FAF";
    case 'M': return "MAP";
    default: return {};
  }
}

bool is_fly_over_cai(const proc_leg& leg)
{
  return leg.description.size() >= 2 && (leg.description[1] == 'Y' || leg.description[1] == 'B');
}

std::vector<fix_ref> approach_first_fixes_cai(const procedure& p)
{
  std::vector<fix_ref> out;
  for (const auto& t : p.transitions)
    if (t.route_type == 'A' && !t.legs.empty() && !t.legs.front().fix.ident.empty())
      out.push_back(t.legs.front().fix);
  if (out.empty())
    if (const auto* final_part = p.final_cai(); final_part != nullptr && !final_part->legs.empty() && !final_part->legs.front().fix.ident.empty())
      out.push_back(final_part->legs.front().fix);
  return out;
}

int approach_rank_cai(const std::string& ident)
{
  if (ident.empty())
    return 99;
  switch (ident.front())
  {
    case 'I': case 'J': return 0;               // ILS, GLS
    case 'R': case 'H': case 'P': return 1;     // RNAV, RNP, GPS
    case 'L': case 'X': case 'U': case 'B': return 2;   // LOC, LDA, SDF, LOC/BC
    case 'V': case 'D': case 'S': case 'T': return 3;   // VOR, VOR/DME, TACAN
    case 'N': case 'Q': return 4;               // NDB
    default: return 5;
  }
}

std::optional<int> transition_altitude_cai(const procedure& p)
{
  for (const auto& t : p.transitions)
    for (const auto& l : t.legs)
      if (l.transition_alt_ft && *l.transition_alt_ft > 0)
        return l.transition_alt_ft;
  return std::nullopt;
}

std::optional<double> arinc_lat_lon_cai(std::string_view t)
{
  // N47362709 (DD MM SS ss) or W117405406 (DDD MM SS ss)
  if (t.size() != 9 && t.size() != 10)
    return std::nullopt;
  const char h = t.front();
  if (h != 'N' && h != 'S' && h != 'E' && h != 'W')
    return std::nullopt;
  const std::size_t deg_digits = (h == 'N' || h == 'S') ? 2 : 3;
  if (t.size() != 1 + deg_digits + 6)
    return std::nullopt;
  for (std::size_t i = 1; i < t.size(); ++i)
    if (t[i] < '0' || t[i] > '9')
      return std::nullopt;
  auto num = [&](std::size_t pos, std::size_t n) {
    int v = 0;
    for (std::size_t i = 0; i < n; ++i)
      v = v * 10 + (t[pos + i] - '0');
    return v;
  };
  const double deg = num(1, deg_digits);
  const double min = num(1 + deg_digits, 2);
  const double sec = num(3 + deg_digits, 2) + num(5 + deg_digits, 2) / 100.0;
  const double v   = deg + min / 60.0 + sec / 3600.0;
  return (h == 'S' || h == 'W') ? -v : v;
}

} // namespace mx::nav
