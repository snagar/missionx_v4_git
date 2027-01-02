# Mission-X v4 - what is still to do

Developer: Snagar.Dev. Kept up to date with each build (build 97, 2026-12-27). Done work is in
`FIXES.md`; this page lists only what is open. Order inside a group is the planned order.

## Next: End User screens (the big step)
The agreed design: the canvas "Mission-X v4 end user screens" (Claude design). Build 80 made the
base: colour themes, the Mission-X window's rail / pages / status bar, the flight deck that
hides itself, and the About page. To do, in this order:
- [x] Generate: the core design (agreed 2026-12-25, doc "Mission-X v4: Generate core design").
      Two recipes first (Medevac, Cargo) as the test bed.
- [x] Build 82: places, sources (X-Plane database), picking, the fallback order, the next-leg
      worker with status and Cancel, the query texts and the "Generate" log category.
- [x] Build 83: Overpass (v3's servers, a cache by area, 10 s per server) and the local OSM
      database (`{plugin}/db/osm`); hospitals and OSM spots for Medevac; terrain checks (slope,
      water) through the main queue. Every query logged in full.
- [x] Build 84: the leg contents (task, target, messages, 3D objects); v3's Medevac scenarios,
      scenes and object pools as `assets/generate/medevac.json` (now `assets/templates/`); a generated mission passes the
      checks. The build on the user screens.
- [x] Build 88: Overpass servers, tries and waits as settings (v3's list copied once); failures
      shown on the review with "Build again from this leg"; the deck's questions in flight;
      the countdown before the next leg; the light deck with its opacity; the airport pick-up.
- [x] Build 89: objects stay until the mission ends ("keep"); scenes keep off runways, helipads
      and ramps; the distance range on Generate; plane legs' target markers; "{random}/" paths.
- [ ] Template format v2 (from v3's unpublished "scenario" work): the pilot's options before the
      build (inventory type, weather, anything a designer defines; Generate step 2 drawn from
      them), placeholders replaced at build time, external script files. One format and one
      reader for the plugin's templates (`assets/templates/*.json`) and a user's
      `<mission pack>/template.json`. Needs v3's docs or code first.
- [ ] Before the first release: `k_stage` "beta", then "" (the CI refuses a release tag while it is set).
- [x] Flight plan page layout (build 104): stage tabs, compact airport card, bigger map, Route planning on the Map page.
- [x] Flight plan phase 2 (build 106): VFR Navaids and Airports, the suggested VFR cruise altitude.
- [x] Flight plan phase 5 (build 107): SimBrief (latest plan by Pilot ID).
- [x] Flight plan phase 6a (build 108): Build a mission (start, the ramp at To, End now inside the airport, the alternate as "diverted", the GPS).
- [ ] Experiment: Dear ImGui with FreeType (`misc/freetype`) for sharper small text: a new library (needs approval); the test app first, snapshots side by side.
- [x] Build 109: Advanced settings (date and time: six choices; weight: crew, own payload, SimBrief fuel and payload apart; kg / lb fields). Weather choices beyond X-Plane's own: phase 6b.
- [x] Build 110: the Advanced settings on Generate too (its step 3), your own fuel on both screens.
- [x] Build 111: several parts of the day; every start (the Designer's Fly too) sets the time and weights; Generate in a narrow window. Approaches: still "coming" (nothing to fit yet).
- [x] Build 112: one logic flight loop with "gears" (1 s normally, 0.5 s for special actions, -1 for a
  touchdown window) replacing the every-frame loop; an "after" queue (after N ticks / seconds / a
  condition); the mission start spread over ticks (real time off, move, then the time, then the
  read-back); a "Get ready" card after Start (an icon by plane type: helicopter / small plane /
  airliner; animations later); Generate's terrain probes in one batch.
- [ ] Later: moving objects get their own -1 frame loop (only while something moves), apart from
  the logic loop. Stats: a faster read below a set height, until a few seconds after touchdown (as v3).
- [x] Build 113: the sim and OS clocks; the settle wait after X-Plane loads (4 sim s, a setting).
- [x] Build 114: weather as v3: X-Plane's own, save X-Plane's, the nine weather sets and change modes.
- [ ] Later: the plan's METARs as a weather choice; the weather set names to confirm.
- [ ] Later (6b): the OpenSAM dataref (the user brings it); Stats: time / distance off the route, a start away from From.
- [x] Build 115: airways read; the route text follows them (IFR part 1).
- [x] Build 116: "Make it for me: IFR" as a menu (Low IFR / High IFR): the airway search, options,
      the cruise level by plane type when the plan has none.
- [x] Build 117: SID / STAR / approach suggestions; transition altitude / level; an IFR route
      without a STAR ends at the arrival runway's approach's first fix (IFR done).
- [x] Tested (Snagar, 2027-01-02): real weather with a past date gives a METAR. Still to test: manual weather the same everywhere?
- [ ] (kept for the record) Test in X-Plane (Snagar): real weather with a past date: does XPLMGetMETARForAirport give a
      METAR (Laminar keeps a year of history; the SDK may serve "real time" only)? Manual weather:
      the same wind everywhere? The log's "weather check" lines show what was read.
- [ ] Flight plan (docs/FLIGHT_PLAN_DESIGN.md): phase 3 VFR less
      controlled airspace, phase 4 airways (walked in the route, IFR search, SID / STAR / approach
      suggestions), phase 6 Build a mission. (Phase 5 SimBrief: build 107.) Phase 1 is build 103.
- [ ] The template check tool grows with template format v2 (the options, placeholders and scripts).
- [x] Build 107 (planned for 103): stop reading the old `assets/generate/` folder (102 fix19 reads a leftover
      custom_medevac.json there for one build).
- [ ] Moving 3D objects (probed all the time while they move).
- [ ] Stats on the mission rows (flown, best result) when Stats is ported.
- [ ] Taxi routes for the safe placement: TBD (the database may grow too big; maybe read from the
      airport's apt.dat while the mission is made).
- [ ] The pick-up countdown: should it pause when the helicopter takes off before it ends? (asked)
- [ ] Inventory in generated legs, once the v4 mission model has inventory.
- [ ] Medevac scenarios in X-Plane: each one flown once (the scenes look right on the road, the
      objects are found in the installed libraries).
- [x] Build 85: the Generate page (choices, leg 1, review, fly), legs built in flight, the deck's
      "Getting your next call...", saving and checkpoints of generated missions.
- [ ] Build 86: AI story and weights (the user's server, OpenAI format, v3 wording plus the
      scenery facts; the prompt and the answer in the log, never the key); recipes as JSON.
- [x] Build 86: the full flight plan (default) with "Reveal one leg at a time", the two dynamic
      choices, skipped legs in the review, the start choices and the air start, the plane moved
      on Fly, "End now" with the result Ended early.
- [x] Build 87: the deck's Notes toggle; "Zoom to the plane"; the mission's targets on the Mission-X
      map (opt-in, button, command); moving the plane from the map (opt-in, paused, in the events).
- [x] Build 90: the look (D1-D3), Teal and Sand, a warmer Banana, the Flight page, Esc.
- [x] Build 91: the fixes from the build 90 flight (objects on the ground, Esc, the end of a mission, the map in flight, a slim deck, Last messages, Overpass lines, X-Plane map labels).
- [x] Build 92: ramps by plane and operation type; the ways to finish at the last airport (the planned
      ramp, OpenSAM - placeholder -, End now = a success); "End this leg here"; how it finished.
- [x] Build 93: navigation (Esc one step back, Notes in the main header, Generate's step bar),
      route shapes (direction weights, not near an earlier stop), the object checks (land / hover
      markers used, the virtual "temp" pack, reserved pack names).
- [x] Build 94: airports by size (weights by plane), landings by plane (random by weight), airports
      follow the plane flown (opt-out), - / + distance buttons with a step, Esc rule B.
- [x] Build 95: Medevac "unknown exact location" (a "?" marker 0.4-0.6 nm away, no marker / rings at
      the scene, maps / GPS / deck point at the "?" marker, a vague hint at 2 nm from the mission's
      own facts); the Result step's map with a hand-drawn search shape (5-10 nm, a new sketch each
      time; Medevac: the first pickup only).
- [x] Build 96: one start for every screen (v3's move rule, "Start where the plane is", the pause
      between legs in the mission file, Generate follows a generated mission from any start), the
      landings as radio buttons, the landing target over the ramp or beside the runway.
- [x] Build 97: generic leg / mission messages and reading messages aloud (XPLMSpeakString; Linux:
      no sound); a message flag "text only" (no speech) for designers; in VR the Flight page after
      landing at a target (2D: the deck, as now); the Flight page's map under the buttons (the map
      page's default features first; fewer after tests); METAR from the nearest station when the
      airport has none; the weather asked only once the map stops (and not again for an area read
      lately).
- [ ] The Designer: an editor for the start's heading rule, "wait_after", "unknown_location", a message's "text only".
- [ ] The Flight page's map: fewer features than the Map page? (after Snagar.Dev's tests)
- [ ] "Unknown location" legs: the 5 nm where the deck's help stops, and the sketch's 1 nm size:
      tune after test flights (k_search_assist_off_nm, k_flight_sketch_size).
- [ ] Generate's Settings step in two columns when more options come (wide windows only).
- [ ] After build 92: OpenSAM's datarefs (the placeholder hook `opensam_parked`); where the
      airline comes from (the placeholder `ramp_wish::airline`); cargo ramps for the cargo mission
      type (ready: `ramp_use::cargo`); the planned ramp on the maps; how a designer allows "End this
      leg here" and "End now = a success" in a mission of their own (and sets the "park" ramp);
      the finish kind in the stats database (with the v3 stats screen).
- [ ] More mission types on Generate's first step: cargo (real cargo: loads, cargo ramps), oil rig,
      scenarios; each with its own choices.
- [ ] Generate screens, part 3: on the map with the route toolbar (B2, VFR auto route; IFR
      later); the review's other choices (B3: real weather, weights); maybe a random airport
      nearby as a start.
- [ ] Load a mission: picture cards (A2) or rows + details (A3) - Snagar.Dev picks; the
      checkpoint line and the plane warning (with saving).
- [ ] Briefing on a VFR-chart map (A4) with floating cards; SimBrief details card.
- [ ] Flight plan (SimBrief): list and map views sharing the route editor.
- [ ] Practice approaches: on the runway / at a ramp first; in-air starts after a test; map view.
- [ ] Stats and the end of the mission: port v3's ui_stats_screen (the v3 code is in the zip); the
      stats database also records the pilot's plane moves (build 87 writes them to the flight's events).
- [ ] Deck: distance and bearing (opt-in), "reached the cargo / task area" events (engine
      hooks), choices (when the engine has them).
- [ ] Home: "Recent" (flown missions); the Continue banner's next target (its leg: build 88).
- [x] Map in flight (build 81): the Map page of the Mission-X window, also during a flight.
- [ ] Map in flight, part 2: the running mission's targets and the flown track on it (only what
      the pilot chose to see: markers and the next leg stay hidden when hidden).
- [ ] **Theme editor**: start from a built-in theme and change the key colours (page, cards,
      text, accent, rail, status bar, deck); the rest is worked out; a contrast warning;
      "Advanced" for every colour. At most 3 custom themes, saved as
      `assets/themes/custom_<name>.json` (name: English letters, digits and underscores only).
- [ ] AI: stories and suggested weights (the user can raise fuel and payload); AI server setting.

## Before the End User screens
- [ ] X-Plane sanity session (Snagar.Dev): floating cards, the map that never scrolls, the
      wheel over cards, the status bar, internet METAR in X-Plane, the stop time in the log.
- [ ] Q1. Minimize-to-header behaviour of the windows.
- [ ] Q3. Wing span from `sim/aircraft/view/acf_size_x` (C172 should be about 11 m).
- [ ] Q4. Larger text (+2 px) visible after a proper deploy.

## Agreed, next builds
- [x] Build 77: tooltip time (Short / Normal / Longer / Long = 5 / 8 / 12 / 20 s); "Add task to <leg>"
      on the airport card (fly past, land, reach a point, park at the selected ramp).
- [x] Build 78: "focus follows the mouse" (opt-in, 1.0 s rest); "Paste position"; tooltips timed by the clock.
- [x] Build 79: the Notes card (Editor / Preview / Both); the VR dead zone on the map; PC and sim time.
- [x] Build 99: the deck's "i" description card; the leg line on one line; the message box capped.
- [x] Build 100: access to the Designer screens (Designer access code, designer.key), Donate in About and Home, the internal build, the GitHub build workflow.
- [ ] Make the activation key pair (`mx_activation --new-keys`) and set MX_ACTIVATION_PUBKEY_BUILTIN (the developer).
- [x] Build 101: About without the "Internet:" line; the hidden cheat (the "X" of "Mission-X").
- [ ] Weather tooltip: the METAR in plain words (in a smaller font).
- [ ] Designer recovery files (`_recovery/<id>_<unixtime>.json`, written at plugin stop when the document is not saved):
      the first Designer open in a session lists them (mission, date) with Open / Delete per row and "Delete all".
      Cleanup: a Save deletes that mission's recovery files; keep 3 per mission; files older than 30 days are deleted at start.
- [ ] Medevac: a placed helipad object (movable, from the mx_library) where a hospital has no pad in X-Plane (`k_placed_helipad_object`).

## VFR map (ideas, 2026-12-26; not started)

- [ ] V1. A richer world.bin (file version 2), from Natural Earth 1:10m (public domain): filled land
      and lakes, rivers, glaciers, urban areas, main roads, railways, states / provinces, town names.
      About 20-40 MB. Good to a view about 30-50 nm wide, not closer.
- [ ] V2. Airspaces from X-Plane 12's own `airspaces/airspace.txt` (OpenAir), read at run time like
      apt.dat: class B/C/D, CTRs, restricted areas, with their floors and ceilings. A newer copy in
      Custom Data (Navigraph or another vendor) is read at run time only, never shipped.
- [ ] V3. Terrain colours and hill shading baked from public-domain elevation data (GMTED2010 or
      ETOPO) into map tiles; an optional download (about 50 MB at 2 km, a few hundred MB at 1 km).
- [ ] V4. Close-in detail from the user's OSM data (`db/osm`, or Overpass around the mission):
      roads, railways, rivers, power lines, town names; "(c) OpenStreetMap contributors" on the map.
- [ ] V5. Maybe: online tiles from a server the user enters (off by default, cached on disk); never
      openstreetmap.org's own tile servers. OpenAIP: check its licence (Pro activation codes) first.
- [ ] Risk to test first: filled areas mean many more vertices (the 20 000-point frame limit):
      draw the base map into a texture when the view changes, not every frame.
- Open questions: how close "zoomed in" is; online allowed or not; the terrain pack size; airspaces
  in the first map build or later.

## Small
- [ ] Designer start page after "Close mission" (build 79 screenshot): the status row is squeezed. The
      strip shows only "New" (one letter per line), with a green and a grey box (Save / Discard)
      beside it, and the window title still says "New mission *". Likely: the build 79 clock takes its
      width from the strip on a narrow window, and Save / Discard still show for a closed (dirty)
      document. Fix: put the clock on its own line (or hide it) when the row is narrow; no Save /
      Discard without an open mission; clear the title's "*" on close.
- [ ] Ramp checks in the Problems list (a Start / leg ramp that does not suit the plane; on the
      map and the outline since build 62).
- [ ] Saved `plate_tags`: add the details that came later (ils_plate, roles, descent ...) once,
      so users with saved tags get them without pressing Standard / Full.
- [ ] Rename single-character names in older code (CODING_STANDARD §5), file by file.
- [ ] "End this leg here" (off the airport card since 97 fix9): if it comes back, on the deck only,
      and the simplest rule: the plane was airborne at least once during the mission.

## Weather (the map's weather part)
- [ ] The station tooltip: the METAR in plain words (wind, visibility, clouds, temperature,
      pressure), in a smaller font.
- [ ] "Show until": hide the weather when zoomed in close (a "show until" zoom per part).
- [ ] Maybe: put this weather into X-Plane so the sim matches the map (newer X-Plane 12 SDKs
      have weather functions: check what they allow).
- [ ] Maybe: TAF, winds aloft.
- [ ] Optional: unverified HTTPS for weather only, opt-in, if some PCs fail the certificates.

## Later
- [ ] GPS / flight plan: direct and indirect aspects (Snagar.Dev to describe).
- [ ] Pro activation (HTTP POST and quiet logging are ready: `http_request_cai`); needs the v3
      flow and the server details.
- [ ] Other CIFP vendors' formats.
- [ ] Mission templates.
- [ ] O3. Textures in the 3D preview (PNG via stb_image, DDS DXT1/3/5).
- [ ] O4. Animation in the 3D preview (ANIM_trans / ANIM_rotate at a chosen value).
- [ ] "Follow the map" toggle on the plate cards.
- [ ] A slow stop: if the stop times in the log (build 75) show a slow step, deal with it.
