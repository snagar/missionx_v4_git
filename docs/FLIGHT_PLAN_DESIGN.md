# Flight plan page - design note (R2)

Status: approved 2026-12-30. Phase 1 done in build 103.
Scope: the end user's Flight plan page (rail item "Flight plan"). The basic flight: the pilot plans
it, the mission carries people or cargo from From to To. The Designer is not part of this note.

---

## 1. Decisions so far (from the mockups)

- **Fixed top rows**, the same with the map on or off: the tool bar (New, SimBrief, Load, Save, Map)
  and From / To / Alternate. Each box has the airport and a runway pick ("wind" marks the runway the
  METAR wind favours).
- **Plane**: text only, "Plane in X-Plane: <name>". The plan does not use the plane for anything.
- **Route**: one wrapped text box, the only source of the route. Map clicks add words to it; edits
  redraw the map. Words that cannot be placed are underlined, with a short note under the box.
  Tools: A- / A+ (route text only, remembered), One per line, Copy. Up to about 5 lines, then it
  scrolls.
- **Make it for me**: Direct / VFR / IFR. VFR and IFR show up to three options (cards, and faint
  lines on the map); picking one fills the route text. Only the picked text is saved. "Try again"
  searches again; when nothing new is found it says so and keeps the route.
- **Stages**: Takeoff (open), Cruise, Descent, each folds. Takeoff: runway, suggested SID,
  departure time, METAR, notes. Cruise: cruise altitude, distance, waypoint count, notes. Descent:
  runway, suggested STAR and approach, METAR, notes. A runway changed in a stage is the same value
  as in the airport box.
- **Map**: off by default; "Map" toggles it (the panel narrows, the map is on the right). The focus
  button gives the map the whole page below the fixed rows. Clicking an airport: From / To /
  Alternate / Add as waypoint. A navaid or fix: Add as waypoint. Right-click: Add a point here.
- **In flight**: the page stays open. New, SimBrief, Load, Save and Make it for me are inactive.
  Runways (not the From runway once airborne), route text, cruise altitude and notes can change. A
  line says "In flight: changes here update your plan, not the running mission". The next waypoint
  is highlighted in the text; with the map on, the plane is drawn.
- **Status line** beside "Build a mission": what is missing or wrong (no disabled button).
- The page scrolls; the tool bar stays.

---

## 2. Data

### 2.1 Which data set

`nav_source` already picks the data: **Custom Data** when it is there and newer (by the AIRAC cycle
in the files' headers), else **X-Plane's own** (`Resources/default data`). A setting forces X-Plane's
own. New rule: **the whole set comes from one source** - airways, fixes, navaids and CIFP - so a SID
always ends at a fix the airways know. The page shows the source: "X-Plane data, AIRAC 2406".

### 2.2 The files we read (all on the user's computer)

| File | What we use | Kept |
|---|---|---|
| `earth_fix.dat`, `earth_nav.dat` | fixes and navaids | already in memory (`nav_index`) |
| `earth_awy.dat` | airway segments: two ends (ident, region, type), one-way flag, low/high, floor and ceiling (FL), airway name | in memory, built on first use |
| `CIFP/<ICAO>.dat` | SIDs, STARs, approaches of the two airports | read per airport (already done for plates) |
| `earth_aptmeta.dat` | transition altitude / level | read per airport (small lookup) |
| `airspaces/airspace.txt` | classes A-D, CTR, restricted / prohibited / danger: floor, ceiling, polygon | read on demand, only the areas near the route |

**Not in our database.** The airway network is read from the file on a worker thread the first time a
route is asked for, and kept in memory while X-Plane runs (about 110 000 segments: a few MB as
compact numbers). Airspace areas are read per request and only those whose box touches the route's
box are kept. Nothing of this goes into `missionx_v4` SQLite.

**Licensing.** X-Plane's own nav data is made by Navigraph (Jeppesen source), like Custom Data. It is
treated the same: read on the user's computer only, never in a zip, a test, an example or a log
(only counts and the AIRAC cycle are logged). Tests use small invented files.

---

## 3. The route text

Words, separated by spaces (case does not matter):

| Word | Meaning |
|---|---|
| `KPDX` | an airport |
| `EASON`, `OAK` | a fix or a navaid |
| `Q1`, `V25` | an airway, between the word before and the word after it |
| `DCT` | direct (optional between two points) |
| `MINNE5`, `BDEGA4` | a SID (first word) or STAR (last word) of the From / To airport |
| `45.532N/122.613W` | a map point (the plugin writes this form) |
| `4532N12236W`, `45N122W` | a map point, ICAO forms (read, never written) |
| `N0470F370` | speed and level (read: sets the cruise altitude; not shown again) |

- **Same name, many places**: the candidate nearest the point before it wins (the first word: nearest
  From).
- **An airway** is walked from the fix before it to the fix after it, along that airway only
  (respecting one-way segments). If they are not on the same airway: "Q1: does not join EASON and
  ETCHY".
- **SID / STAR**: checked against the airport's CIFP; the SID's transition is the first enroute fix
  when it matches one (`MINNE5 EASON` = SID MINNE5, transition EASON).
- The result is a list of points (ident, type, position, via) used by the map, the stages, the
  export and later the mission builder.
- SimBrief's route string is the same language, so a fetched route goes through the same parser.

---

## 4. Make it for me

All searches run on a worker thread with a **time limit of 5 s** for the whole request (all
options). The page shows the hourglass and stays usable; Cancel stops it. When the time runs out, we
show what was found.

### 4.1 Direct
From and To, nothing between.

### 4.2 VFR (three styles = the three option cards)

The corridor: points within `clamp(15% of the distance, 10 nm, 25 nm)` of the great circle. One
waypoint about every 30-50 nm; legs never longer than 60 nm when a point exists.

1. **Navaids**: VOR, VOR-DME, NDB and airports in the corridor (not IFR fixes: they are not visible
   from the cockpit).
2. **Airports**: airports only, no heliports or seaplane bases; prefers hard runways when there is a
   choice. Something to land at on the way.
3. **Less controlled airspace**: the candidates of 1 and 2 in a wider corridor become a small graph
   (edges up to 60 nm); a leg's cost is its length plus a penalty for each nm inside class B, C, D or
   CTR below the cruise altitude; prohibited and restricted areas are not crossed unless there is no
   other way (then the option says so). The check samples each leg every 1 nm (point in polygon,
   with the area's floor and ceiling).

Fewer than three cards when a style finds nothing (for example, no navaids in the corridor).
VFR cruise altitude (build 106): the pilot's. An empty one is filled with the suggestion: the
hemispheric rule on the magnetic course From - To (east 0-179: odd thousands + 500; west 180-359:
even thousands + 500), at least 3 000 ft above the highest airport of the route; helicopters
1 500 ft above it (the rule is for 3 000 ft AGL and higher). The ground between the points is not
checked. Of the options, the first fills the route at once; the other card switches.

### 4.3 IFR

- **Build 115** reads the airways (`earth_awy.dat`, with the fixes and navaids, on the same worker
  thread) and the route text follows them: `ORRCA Q120 GALLI` walks Q120 fix by fix (one-way
  segments respected); "Q120: does not join ORRCA and GALLI", "one way only", "no airway of that
  name". "Read as": "Q120 (airway, 3 fixes between)". The map, the route list and the .fms file
  get the fixes in between (the .fms names the airway for each).
- **The button (Snagar, 2027-01-02)**: "IFR" opens a small menu: **Low IFR** (low airways: V, T,
  and the low levels) and **High IFR** (high airways: J, Q, and the high levels). The level in
  earth_awy.dat (1 low, 2 high) picks the segments; the cruise level must still be between a
  segment's floor and ceiling.
- **The cruise level when the plan has none** (the level typed always wins): jets FL350 over
  300 nm, FL250 shorter (High IFR); props and turboprops 9 000 ft (Low IFR: the menu offers Low
  first); helicopters: IFR greyed out, with a note. Low IFR for a jet: FL180 at most; High IFR:
  FL180 at least.
- **The network**: nodes are the fixes / navaids on airways; edges are segments. An edge is usable
  when the cruise level is between its floor and ceiling (this also picks low or high airways) and in
  its direction when it is one-way.
- **Getting on**: when the From airport has SIDs (for the chosen runway when there is one), each SID
  whose last fix is on the network is a start (cost: the SID's length). Without SIDs: network points
  within 30 nm (then 60 nm) of From, by a direct leg.
- **Getting off**: the same with STARs (their first fix) at To; without STARs, points within 30 nm
  (then 60 nm).
- **The search**: A* (cost = distance in nm, plus 10 nm for each change of airway, so routes do not
  zig-zag between airways; estimate = great-circle distance to To).
- **Options**: after a route is found, its segments cost 1.5x and the search runs again. A new route
  is shown only when at least 20 % of its segments are different and it is no more than 30 % longer
  than the first. Up to three; **no forced variety**: if the second search gives the same route, we
  stop. "Try again" continues with the penalties that are already there.
- **Too long**: a route longer than 2x the great circle is dropped.
- **Nothing found**: "No airway route between KPDX and KSFO at FL370" and the VFR and Direct buttons.
- **The text** written: `SID TRANS AIRWAY FIX ... DCT FIX STAR`, the same form as SimBrief
  (`MINNE5 EASON Q1 ETCHY DCT MLBEC BDEGA4`).

### 4.4 Suggestions (not part of the route)

- **Runway**: the best headwind from the airport's METAR (X-Plane's live weather, else
  aviationweather.gov when that source is on); without wind, the longest runway. Marked "wind".
- **SID**: for the departure runway, the one whose transition matches the first enroute fix.
- **STAR**: for the arrival runway, the one whose entry fix is nearest the route's last enroute fix.
- **Approach**: for the arrival runway: ILS, then RNAV, then VOR / NDB. Shown in Descent as a hint;
  never in the route text and never exported (ATC gives the approach).

---

## 5. Saving

### 5.1 Our file

`<missions folder>/flight_plans/<name>.json`. The last plan is also kept as `current.json`, so it
survives a restart. Save asks for a name (default `KPDX-KSFO`).

**Saved plans list** (Load): one row per plan - name, From -> To, kind (Direct / VFR / IFR), source
(yours / SimBrief), saved date - newest first, with a search box. A row: Load, and a bin (two
clicks, as for missions). `current.json` is not listed.

```json
{
  "format": 1,
  "made_with": "v4.0.0 alpha build 103",
  "source": "user",
  "airac": "2406",
  "from":      { "icao": "KPDX", "runway": "10L" },
  "to":        { "icao": "KSFO", "runway": "28R" },
  "alternate": { "icao": "KSMF", "runway": "" },
  "kind": "ifr",
  "route": "MINNE5 EASON Q1 ETCHY DCT MLBEC BDEGA4",
  "cruise_ft": 37000,
  "departure_z": "18:55",
  "stages": { "takeoff": { "notes": "" }, "cruise": { "notes": "" }, "descent": { "notes": "" } },
  "simbrief": { }
}
```

The route is kept as text (the source of truth), not as resolved points: it is read again with
whatever data the user has.

### 5.2 Export for X-Plane (.fms, format 1100)

Written to `<X-Plane>/Output/FMS plans/<FROM><TO>.fms` (asks before replacing a file):
`I`, `1100 Version`, `CYCLE <airac>`, `ADEP` / `DEPRWY RWxx` / `SID` / `SIDTRANS`,
`ADES` / `DESRWY` / `STAR` / `STARTRANS`, `NUMENR`, then one line per point:
`type ident via altitude lat lon` (type 1 airport, 2 NDB, 3 VOR, 11 fix, 28 map point; via ADEP /
ADES / DRCT / the airway). No `APP` (the approach is ATC's). Enroute altitude = the cruise altitude.

Later: Import from X-Plane (.fms), LittleNavMap, Garmin - when users ask.

---

## 6. SimBrief (phase 5)

The same page, filled: From / To / Alternate with planned runways, the route string (through the
parser), cruise altitude, departure time, the SID / STAR (as suggestions already chosen), and a
read-only "SimBrief" fold in Cruise with the minimal set: flight number, aircraft type and
registration, cost index, block / trip / reserve fuel, payload, TOW, TOC wind / OAT / ISA deviation,
METARs. The SimBrief Pilot ID is a setting under External sources (on / off); it is never logged
and never kept in a plan. Build 107: `https://www.simbrief.com/api/xml.fetcher.php?userid=<Pilot ID>&json=1`
(v3 used the same address without `&json=1`, as XML). The first click with a plan that is not
saved asks "replace your plan?".

---

## 7. Tests

- Parser: every word kind, ambiguity (nearest wins), bad airway joins, coordinate forms.
- A small invented network: shortest route, airway-change penalty, one-way, level limits, SID / STAR
  entry, nothing found, options that differ / stop when they do not.
- Time limit: a synthetic network of 110 000 segments answers within 5 s (Release).
- VFR: corridor picks, airport style, a square airspace avoided, a restricted area crossed only when
  there is no other way.
- `.fms` export: a fixed expected text.
- JSON save / load round trip; `current.json` restore.

---

## 8. Phases and effort

| Phase | What | Effort |
|---|---|---|
| 1 | The page (rows, runways, stages, route text and parser, map toggle and picking, Direct, in-flight mode), save / load with the saved plans list, `current.json`, `.fms` export | 7-8 h |
| 2 | VFR: Navaids and Airports styles | 2-3 h |
| 3 | VFR: Less controlled airspace (airspace reader, check) | 2-3 h |
| 4 | Airway reader, IFR search, options, SID / STAR / approach / runway suggestions | 6-8 h |
| 5 | SimBrief | 2-3 h |
| 6 | Build a mission from the plan | separate plan |

About 19-25 h for phases 1-5. Each phase is its own build and can be used on its own.

---

## 9. Open points

1. ~~The default VFR cruise altitude~~ - answered: the hemispheric rule (build 106).
2. Airspace penalty: classes B, C, D and CTR the same, or B the most?
3. `current.json`: keep only the last plan, or the last few?
4. The `.fms` file name: `<FROM><TO>.fms`, or the name the plan was saved under?

## SID / STAR names (build 108 fix3)

ICAO Annex 11, Appendix 3: a SID / STAR coded designator is the basic indicator (the name-code of
the significant point where the SID ends or the STAR begins), the validity indicator (1-9) and,
when needed, the route indicator (one letter, not I or O): MINNE5 ends at MINNE; BDEGA4 begins at
BDEGA. Routes may write "SID.TRANSITION" and "TRANSITION.STAR". When the navigation data has the
procedure, it is used (its transitions, the .fms SID / STAR lines). When it does not (SimBrief's
AIRAC is newer, or the data is not read yet), the name is read by its shape: the basic indicator
becomes a waypoint, and no SID / STAR line is written.
