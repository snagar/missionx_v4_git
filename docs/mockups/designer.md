# Designer mockups (v1)

Three free windows. Each can be moved, resized and minimized to its header; positions are remembered.

## Outline (designer_outline)

```
+-- Designer: rescue.json * ------------------------------------[_]-+
| [New][Open][Save][Save as]  [Undo][Redo]                           |
| [Search ids and titles.......................................]     |
| +--------------------------------------------------------------+   |
| | ✔ Mission info                                                |   |
| | ✔ Start                                                       |   |
| | ✔ Briefer   ✔ Variables   ✔ Scoring   ✔ GPS options           |   |
| | Flight plan: legs (2)                                    [+]  |   |
| | v ⚠ accident_site  Accident site            [+][↑][↓][🗑]     |   |
| |     ✔ task  reach_site       [land_hover]                     |   |
| |     ✔ ring 24  marker                                          |   |
| | > ✔ hospital  Hospital        [hidden]                        |   |
| | Triggers (0) [+]   Messages (5) [+]   3D objects (4) [+]       |   |
| | Instances (whole mission) (1) [+]   End screens               |   |
| +--------------------------------------------------------------+   |
| Problems  [1 errors] [2 warnings] (?)                              |
| | ✖ /flight_plan/legs/1  leg can never be reached         [copy] | |
| | ⚠ /objects/marker  never used                           [copy] | |
| [ Not saved yet ..................... ] [Save] [Discard]           |
+--------------------------------------------------------------------+
```

## Inspector (designer_inspector)

```
+-- Inspector ---------------------------------------------------[_]-+
| Task  reach_site                                                   |
| ⚠ hold_sec is long for a hover                          [copy]     |
|--------------------------------------------------------------------|
| id            [reach_site      ]                                   |
| mandatory     [default (yes)  v]                                   |
| depends on    [ ] reach_casualty_a  [ ] reach_casualty_b           |
| type          [location: be inside an area           v]            |
| who           [the plane     v]                                    |
| on ground     [Any (does not matter) v]                            |
| hold          [ 10 ] sec                                           |
| == Area =========================================================  |
| shape         [circle v]                                           |
| at            [a point v]                                          |
| lat, lon      [35.1015 ] [-85.1029 ]  [✈] [👁]                     |
| elevation     [        ] ft                                        |
|               [ ] offset (?)                                       |
| radius        [ 500 ] m  = 1640 ft   [ ] in nm                     |
|               [ ] height above ground                              |
|               [ ] height above sea level                           |
+--------------------------------------------------------------------+
```

Leg form: id, title, description, hidden, Target (ICAO, name, ramp, lat/lon/elevation with
capture), time limit, "Own success rule" tree (all of / any of / not / task), and three
collapsible action lists (leg starts / succeeds / fails).

Action row: `[play message v] [casualty_found v] [↑] [🗑]`, then `[+ Add action]`.

## Tools (designer_toolbar)

```
+-- Designer tools ----------------------------------------------[_]-+
| [Reload][Save][Undo][Redo]  Units (o) metric ( ) imperial  [x] Larger text  [Map] |
|--------------------------------------------------------------------|
| ✈ Plane   35.033300, -85.206200   0 m AGL   hdg 18   on the ground [copy] |
| 👁 Camera  35.033400, -85.206100   2 m AGL   hdg 18                [copy] |
+--------------------------------------------------------------------+
```
