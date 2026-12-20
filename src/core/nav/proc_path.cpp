// =====================================================================================
// core/nav/proc_path.cpp
// Developer: Snagar.Dev
//
// Role:
//   Procedure legs as lines on the map (see proc_path.hpp).
// =====================================================================================

#include "core/nav/proc_path.hpp"

#include <algorithm>
#include <cmath>

namespace mx::nav
{

namespace
{

using mx::engine::k_m_per_nm;

constexpr double k_pi        = 3.14159265358979323846;
constexpr double k_g         = 9.80665;
constexpr double k_mps_per_kt = 1852.0 / 3600.0;
constexpr double k_search_step_nm = 0.1;
constexpr double k_pt_offset_deg  = 45.0;   // a procedure turn: 45 degrees off the outbound course
constexpr double k_pt_offset_nm   = 1.5;    // ... for this long, then 180 back

double norm360_cai(double d)
{
  d = std::fmod(d, 360.0);
  return d < 0.0 ? d + 360.0 : d;
}

// -180..180
double diff_deg_cai(double to, double from)
{
  double d = norm360_cai(to - from);
  return d > 180.0 ? d - 360.0 : d;
}

geo_point dest_cai(const geo_point& p, double brg, double nm)
{
  return mx::engine::destination_cai(p, brg, nm * k_m_per_nm);
}

double brg_cai(const geo_point& a, const geo_point& b) { return mx::engine::bearing_deg_cai(a, b); }
double dist_nm_cai(const geo_point& a, const geo_point& b) { return mx::engine::distance_m_cai(a, b) / k_m_per_nm; }

// +1 = right (clockwise), -1 = left; ' ' = the shorter way from "from" to "to"
int turn_sign_cai(char turn, double from_deg, double to_deg)
{
  if (turn == 'R')
    return 1;
  if (turn == 'L')
    return -1;
  return diff_deg_cai(to_deg, from_deg) >= 0.0 ? 1 : -1;
}

// a straight (great circle) line from a to b: a point every k_path_long_leg_step_nm; "out"
// gets the points after a (a is already there)
void line_to_cai(std::vector<geo_point>& out, const geo_point& a, const geo_point& b)
{
  const double total = dist_nm_cai(a, b);
  geo_point    cur   = a;
  for (double done = k_path_long_leg_step_nm; done < total; done += k_path_long_leg_step_nm)
  {
    cur = dest_cai(cur, brg_cai(cur, b), k_path_long_leg_step_nm);
    out.push_back(cur);
  }
  out.push_back(b);
}

// the points of an arc around "center" from radial "from_deg" to "to_deg" (sign +1 = clockwise);
// the first point is not added
void arc_to_cai(std::vector<geo_point>& out, const geo_point& center, double radius_nm, double from_deg, double to_deg, int sign)
{
  double sweep = sign > 0 ? norm360_cai(to_deg - from_deg) : norm360_cai(from_deg - to_deg);
  if (sweep < 0.01)
    return;
  const int steps = std::max(1, static_cast<int>(std::ceil(sweep / k_path_arc_step_deg)));
  for (int i = 1; i <= steps; ++i)
    out.push_back(dest_cai(center, from_deg + sign * sweep * i / steps, radius_nm));
}

// a turn from track "trk" to track "target" (sign), radius r; returns the end point
geo_point turn_to_track_cai(std::vector<geo_point>& out, const geo_point& cur, double trk, double target, int sign, double r)
{
  const geo_point center = dest_cai(cur, trk + 90.0 * sign, r);
  const double    from   = norm360_cai(trk - 90.0 * sign);   // the radial (centre -> plane)
  const double    turn   = sign > 0 ? norm360_cai(target - trk) : norm360_cai(trk - target);
  arc_to_cai(out, center, r, from, from + sign * turn, sign);
  return out.empty() ? cur : out.back();
}

// a turn (sign) until the fix is straight ahead, then straight to it
void turn_then_direct_cai(std::vector<geo_point>& out, const geo_point& cur, double trk, int sign, double r, const geo_point& fix)
{
  const geo_point center = dest_cai(cur, trk + 90.0 * sign, r);
  const double    from   = norm360_cai(trk - 90.0 * sign);
  geo_point       pos    = cur;
  double          hdg    = trk;
  // a fix inside the turn circle cannot be reached by turning: go direct
  if (dist_nm_cai(center, fix) > r * 1.05)
  {
    for (double turned = 0.0; turned < 360.0; turned += k_path_arc_step_deg)
    {
      if (std::abs(diff_deg_cai(brg_cai(pos, fix), hdg)) <= k_path_arc_step_deg)
        break;
      hdg = trk + sign * (turned + k_path_arc_step_deg);
      pos = dest_cai(center, from + sign * (turned + k_path_arc_step_deg), r);
      out.push_back(pos);
    }
  }
  line_to_cai(out, pos, fix);
}

// along "course" from "start", the first point where "test" says done (up to the search limit)
template <typename Done>
std::optional<geo_point> along_until_cai(const geo_point& start, double course, Done done)
{
  for (double d = 0.0; d <= k_path_search_max_nm; d += k_search_step_nm)
  {
    const geo_point p = dest_cai(start, course, d);
    if (done(p))
      return p;
  }
  return std::nullopt;
}

// "RW09" -> "RW27", "RW04L" -> "RW22R"
std::string opposite_runway_cai(const std::string& rw)
{
  if (rw.size() < 4 || rw.compare(0, 2, "RW") != 0)
    return {};
  const int n = (rw[2] - '0') * 10 + (rw[3] - '0');
  if (n < 1 || n > 36)
    return {};
  int o = n + 18;
  if (o > 36)
    o -= 36;
  std::string out = "RW";
  out += static_cast<char>('0' + o / 10);
  out += static_cast<char>('0' + o % 10);
  if (rw.size() > 4)
    out += rw[4] == 'L' ? 'R' : (rw[4] == 'R' ? 'L' : rw[4]);
  return out;
}

bool is_one_of_cai(char c, const char* set)
{
  for (const char* s = set; *s != '\0'; ++s)
    if (*s == c)
      return true;
  return false;
}

class path_builder
{
public:
  path_builder(const airport_procedures& ap, const procedure& p, const proc_transition& t, double mag_var, proc_path& out)
    : m_ap(ap), m_proc(p), m_t(t), m_var(mag_var), m_out(out)
  {
    m_r = turn_radius_nm_cai(p.kind == proc_kind::approach ? k_path_approach_speed_kt : k_path_terminal_speed_kt);
  }

  void run_cai(std::optional<geo_point> start, std::optional<double> trk)
  {
    m_cur = start;
    m_trk = trk;
    if (!m_cur)
      runway_start_cai();
    bool missed = false;
    for (std::size_t i = 0; i < m_t.legs.size(); ++i)
    {
      m_seg            = path_segment{};
      m_seg.leg_index  = i;
      m_seg.transition = &m_t;
      m_seg.missed     = missed;
      leg_cai(m_t.legs[i]);
      if (!m_seg.points.empty())
        m_out.segments.push_back(std::move(m_seg));
      if (m_proc.kind == proc_kind::approach && m_t.legs[i].is_map())
        missed = true;
    }
    m_out.end           = m_cur;
    m_out.end_track_deg = m_trk;
  }

private:
  // a SID's runway transition starts at the far end of the runway, flying along it
  void runway_start_cai()
  {
    if (m_proc.kind != proc_kind::sid || m_t.name.size() < 4 || m_t.name.compare(0, 2, "RW") != 0)
      return;
    std::string rw = m_t.name;
    if (rw.size() == 5 && rw[4] == 'B')
      rw[4] = 'L';
    const auto* thr = m_ap.cifp.runway_cai(rw);
    if (thr == nullptr)
      return;
    const geo_point a{ thr->lat, thr->lon };
    if (const auto* opp = m_ap.cifp.runway_cai(opposite_runway_cai(rw)))
    {
      const geo_point b{ opp->lat, opp->lon };
      m_cur = b;
      m_trk = brg_cai(a, b);
    }
    else
      m_cur = a;
  }

  std::optional<geo_point> fix_cai(const fix_ref& ref, const proc_leg& l)
  {
    if (ref.empty())
      return std::nullopt;
    const auto* f = m_ap.fix_cai(ref);
    if (f == nullptr || !f->found)
    {
      problem_cai(l, ref.ident + " not found");
      return std::nullopt;
    }
    return geo_point{ f->lat, f->lon };
  }

  void problem_cai(const proc_leg& l, const std::string& what)
  {
    m_out.problems.push_back(m_proc.ident + (m_t.name.empty() ? "" : "." + m_t.name) + " " + std::to_string(l.sequence) + " " + l.path_term + ": " + what);
  }

  double true_course_cai(const proc_leg& l) const { return norm360_cai(l.course_deg.value_or(0.0) + (l.course_true ? 0.0 : m_var)); }

  void begin_cai()
  {
    if (m_cur)
      m_seg.points.push_back(*m_cur);
  }

  // an explicit turn (L / R) onto a course from the present track
  void turn_onto_cai(const proc_leg& l, double course)
  {
    if (!m_cur || !m_trk || (l.turn != 'L' && l.turn != 'R'))
      return;
    if (std::abs(diff_deg_cai(course, *m_trk)) < k_path_arc_step_deg)
      return;
    m_cur = turn_to_track_cai(m_seg.points, *m_cur, *m_trk, course, turn_sign_cai(l.turn, *m_trk, course), m_r);
    m_trk = course;
  }

  void straight_to_cai(const geo_point& to)
  {
    if (!m_cur)
    {
      m_seg.points.push_back(to);
      m_cur = to;
      return;
    }
    if (dist_nm_cai(*m_cur, to) > 0.01)
    {
      m_trk = brg_cai(*m_cur, to);
      line_to_cai(m_seg.points, *m_cur, to);
    }
    m_cur = to;
  }

  void open_leg_cai(double course, double length_nm)
  {
    const geo_point to = dest_cai(*m_cur, course, length_nm);
    line_to_cai(m_seg.points, *m_cur, to);
    m_cur      = to;
    m_trk      = course;
    m_seg.open = true;
  }

  void leg_cai(const proc_leg& l)
  {
    const std::string& pt = l.path_term;
    if (pt == "IF")
    {
      if (const auto f = fix_cai(l.fix, l))
      {
        m_cur = *f;
        m_seg.points.push_back(*f);   // a point only
      }
      return;
    }
    if (pt == "TF" || pt == "CF")
    {
      const auto f = fix_cai(l.fix, l);
      if (!f)
        return;
      if (!m_cur && pt == "CF" && l.course_deg)   // no start: come in along the course
        m_cur = dest_cai(*f, true_course_cai(l) + 180.0, l.distance_nm.value_or(k_open_leg_nm));
      begin_cai();
      if (pt == "CF" && l.course_deg)
        turn_onto_cai(l, true_course_cai(l));
      straight_to_cai(*f);
      if (pt == "CF" && l.course_deg)
        m_trk = true_course_cai(l);
      return;
    }
    if (pt == "DF")
    {
      const auto f = fix_cai(l.fix, l);
      if (!f)
        return;
      begin_cai();
      if (m_cur && m_trk && (l.turn == 'L' || l.turn == 'R'))
      {
        turn_then_direct_cai(m_seg.points, *m_cur, *m_trk, l.turn == 'R' ? 1 : -1, m_r, *f);
        m_trk = m_seg.points.size() >= 2 ? brg_cai(m_seg.points[m_seg.points.size() - 2], *f) : m_trk;
        m_cur = *f;
      }
      else
        straight_to_cai(*f);
      return;
    }
    if (pt == "RF")
    {
      const auto f = fix_cai(l.fix, l);
      const auto c = fix_cai(l.center, l);
      if (!f || !c)
        return;
      if (!m_cur)
        m_cur = *f;
      begin_cai();
      const double r    = dist_nm_cai(*c, *f);
      const double from = brg_cai(*c, *m_cur);
      const double to   = brg_cai(*c, *f);
      const int    sign = l.turn == 'L' ? -1 : 1;
      arc_to_cai(m_seg.points, *c, r, from, to, sign);
      m_cur = *f;
      m_trk = norm360_cai(to + 90.0 * sign);
      return;
    }
    if (pt == "AF")
    {
      const auto f = fix_cai(l.fix, l);
      const auto n = fix_cai(l.navaid, l);
      if (!f || !n)
        return;
      const double r    = l.rho_nm.value_or(dist_nm_cai(*n, *f));
      const double to   = brg_cai(*n, *f);
      const double from = m_cur ? brg_cai(*n, *m_cur) : norm360_cai(l.course_deg.value_or(to) + m_var);   // the arc's start radial
      if (!m_cur)
        m_cur = dest_cai(*n, from, r);
      begin_cai();
      const int sign = turn_sign_cai(l.turn, from, to);
      arc_to_cai(m_seg.points, *n, r, from, to, sign);
      m_cur = *f;
      m_trk = norm360_cai(to + 90.0 * sign);
      return;
    }
    if (pt == "HM" || pt == "HA" || pt == "HF")
    {
      hold_cai(l);
      return;
    }
    if (pt == "PI")
    {
      procedure_turn_cai(l);
      return;
    }
    // legs that start at a fix and fly a course
    if (pt == "FC" || pt == "FD" || pt == "FA" || pt == "FM")
    {
      const auto f = fix_cai(l.fix, l);
      if (!f)
        return;
      begin_cai();
      straight_to_cai(*f);
      if (m_seg.points.empty())
        m_seg.points.push_back(*f);
    }
    // legs on a heading / course from where the plane is
    if (!m_cur)
    {
      problem_cai(l, "no start point");
      return;
    }
    if (m_seg.points.empty())
      begin_cai();
    const double course = true_course_cai(l);
    turn_onto_cai(l, course);
    if (pt == "FC")
    {
      if (l.distance_nm)
      {
        const geo_point to = dest_cai(*m_cur, course, *l.distance_nm);
        line_to_cai(m_seg.points, *m_cur, to);
        m_cur = to;
        m_trk = course;
      }
      else
        open_leg_cai(course, k_open_leg_nm);
      return;
    }
    if (pt == "FD" || pt == "CD" || pt == "VD")
    {
      const auto n = l.navaid.empty() ? std::nullopt : fix_cai(l.navaid, l);
      const auto at = n && l.distance_nm ? along_until_cai(*m_cur, course, [&](const geo_point& p) { return dist_nm_cai(*n, p) >= *l.distance_nm; })
                                         : std::nullopt;
      if (at)
      {
        line_to_cai(m_seg.points, *m_cur, *at);
        m_cur = *at;
        m_trk = course;
      }
      else
        open_leg_cai(course, l.distance_nm.value_or(k_open_leg_nm));
      return;
    }
    if (pt == "VR" || pt == "CR")
    {
      const auto n = l.navaid.empty() ? std::nullopt : fix_cai(l.navaid, l);
      if (n && l.theta_deg)
      {
        const double radial = norm360_cai(*l.theta_deg + m_var);
        double       last   = diff_deg_cai(brg_cai(*n, *m_cur), radial);
        const auto   at     = along_until_cai(*m_cur, course, [&](const geo_point& p) {
          const double d       = diff_deg_cai(brg_cai(*n, p), radial);
          const bool   crossed = (d >= 0.0) != (last >= 0.0) && std::abs(d) < 90.0;
          last                 = d;
          return crossed;
        });
        if (at)
        {
          line_to_cai(m_seg.points, *m_cur, *at);
          m_cur = *at;
          m_trk = course;
          return;
        }
      }
      open_leg_cai(course, k_open_leg_nm);
      return;
    }
    if (pt == "VA" || pt == "CA" || pt == "FA" || pt == "VM" || pt == "FM" || pt == "VI" || pt == "CI")
    {
      open_leg_cai(course, k_open_leg_nm);
      return;
    }
    problem_cai(l, "this leg type is not drawn");
  }

  // a racetrack: the inbound leg ends at the fix; turns to the "turn" side
  void hold_cai(const proc_leg& l)
  {
    const auto f = fix_cai(l.fix, l);
    if (!f)
      return;
    begin_cai();
    straight_to_cai(*f);
    if (m_seg.points.empty())
      m_seg.points.push_back(*f);
    const double inbound = true_course_cai(l);
    const int    sign    = l.turn == 'L' ? -1 : 1;
    const double speed   = m_proc.kind == proc_kind::approach ? k_path_approach_speed_kt : k_path_terminal_speed_kt;
    const double length  = l.distance_nm ? *l.distance_nm : l.hold_minutes.value_or(k_hold_default_minutes) * speed / 60.0;
    // over the fix: turn 180 to outbound, outbound leg, turn 180, inbound to the fix
    const geo_point c1  = dest_cai(*f, inbound + 90.0 * sign, m_r);
    arc_to_cai(m_seg.points, c1, m_r, inbound - 90.0 * sign, inbound + 90.0 * sign, sign);
    const geo_point out_start = m_seg.points.back();
    const geo_point out_end   = dest_cai(out_start, inbound + 180.0, length);
    line_to_cai(m_seg.points, out_start, out_end);
    const geo_point c2 = dest_cai(out_end, inbound + 180.0 + 90.0 * sign, m_r);
    arc_to_cai(m_seg.points, c2, m_r, inbound + 90.0 * sign, inbound - 90.0 * sign, sign);
    line_to_cai(m_seg.points, m_seg.points.back(), *f);
    m_seg.hold = true;
    m_cur      = *f;
    m_trk      = inbound;
  }

  // out along the course, 45 degrees off (the turn side), 180 back, back to the course line
  void procedure_turn_cai(const proc_leg& l)
  {
    const auto f = fix_cai(l.fix, l);
    if (!f)
      return;
    begin_cai();
    straight_to_cai(*f);
    if (m_seg.points.empty())
      m_seg.points.push_back(*f);
    const double    outbound = true_course_cai(l);
    const double    d        = l.distance_nm.value_or(k_pt_default_outbound_nm);
    const int       sign     = l.turn == 'L' ? -1 : 1;
    const geo_point a        = dest_cai(*f, outbound, d * 0.5);
    line_to_cai(m_seg.points, *f, a);
    const double    off = outbound + k_pt_offset_deg * sign;
    const geo_point b   = dest_cai(a, off, k_pt_offset_nm);
    line_to_cai(m_seg.points, a, b);
    // the 180 turn goes away from the course line (the other side)
    const geo_point e = turn_to_track_cai(m_seg.points, b, off, off + 180.0, -sign, m_r);
    // back to the course line, then along it toward the fix
    const geo_point back = dest_cai(*f, outbound, d * 0.25);
    line_to_cai(m_seg.points, e, back);
    m_cur      = back;
    m_trk      = norm360_cai(outbound + 180.0);
    m_seg.open = false;
  }

  const airport_procedures& m_ap;
  const procedure&          m_proc;
  const proc_transition&    m_t;
  double                    m_var{ 0.0 };
  proc_path&                m_out;
  double                    m_r{ 1.0 };
  std::optional<geo_point>  m_cur;
  std::optional<double>     m_trk;
  path_segment              m_seg;
};

} // namespace

double turn_radius_nm_cai(double speed_kt, double bank_deg)
{
  const double v = speed_kt * k_mps_per_kt;
  return v * v / (k_g * std::tan(bank_deg * k_pi / 180.0)) / k_m_per_nm;
}

proc_path build_transition_path_cai(const airport_procedures& ap, const procedure& p, const proc_transition& t, double mag_var_deg,
                                    std::optional<geo_point> start, std::optional<double> start_track_deg)
{
  proc_path    out;
  path_builder b(ap, p, t, mag_var_deg, out);
  b.run_cai(start, start_track_deg);
  return out;
}

std::vector<const proc_transition*> procedure_route_cai(const procedure& p, const std::string& runway, const std::string& enroute)
{
  std::vector<const proc_transition*> out;
  if (p.kind == proc_kind::approach)
  {
    if (!enroute.empty())
      for (const auto& t : p.transitions)
        if (t.route_type == 'A' && t.name == enroute)
          out.push_back(&t);
    if (const auto* f = p.final_cai())
      out.push_back(f);
    return out;
  }
  // ARINC route types: SID runway 1 4 F T, common 2 5 M, en-route 3 6 S V;
  //                    STAR en-route 1 4 7 F, common 2 5 8 M, runway 3 6 9 S
  const bool  sid        = p.kind == proc_kind::sid;
  const char* rw_types   = sid ? "14FT" : "369S";
  const char* com_types  = sid ? "25M" : "258M";
  const char* enr_types  = sid ? "36SV" : "147F";
  auto        lmbda_rw_match = [&](const proc_transition& t) {
    if (runway.empty())
      return true;
    if (t.name == runway || t.name == "ALL")
      return true;
    // "RW04B" = both
    return t.name.size() == 5 && t.name[4] == 'B' && runway.size() == 5 && t.name.compare(0, 4, runway, 0, 4) == 0;
  };
  const proc_transition* rw  = nullptr;
  const proc_transition* com = nullptr;
  const proc_transition* enr = nullptr;
  for (const auto& t : p.transitions)
  {
    if (rw == nullptr && is_one_of_cai(t.route_type, rw_types) && lmbda_rw_match(t))
      rw = &t;
    else if (com == nullptr && is_one_of_cai(t.route_type, com_types))
      com = &t;
    else if (enr == nullptr && !enroute.empty() && is_one_of_cai(t.route_type, enr_types) && t.name == enroute)
      enr = &t;
  }
  for (const auto* t : sid ? std::vector<const proc_transition*>{ rw, com, enr } : std::vector<const proc_transition*>{ enr, com, rw })
    if (t != nullptr)
      out.push_back(t);
  return out;
}

proc_path build_route_path_cai(const airport_procedures& ap, const procedure& p, const std::string& runway, const std::string& enroute,
                               double mag_var_deg)
{
  proc_path                out;
  std::optional<geo_point> cur;
  std::optional<double>    trk;
  for (const auto* t : procedure_route_cai(p, runway, enroute))
  {
    auto part = build_transition_path_cai(ap, p, *t, mag_var_deg, cur, trk);
    for (auto& s : part.segments)
      out.segments.push_back(std::move(s));
    for (auto& x : part.problems)
      out.problems.push_back(std::move(x));
    if (part.end)
      cur = part.end;
    if (part.end_track_deg)
      trk = part.end_track_deg;
  }
  out.end           = cur;
  out.end_track_deg = trk;
  return out;
}

} // namespace mx::nav
