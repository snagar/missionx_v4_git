# User screens (v1)

## Mission-X window

```
+-- Mission-X ---------------------------------------------------[_]-+
| [⚙ Settings]   v4.0.0 build 9 (...)                                |
|--------------------------------------------------------------------|
| Rescue at the river                       <- briefing page         |
| Written by   Snagar.Dev                                            |
| Plane        helicopter                                            |
| Start        KCHA  Chattanooga  (35.0353, -85.2038)                |
| 2 legs                                                             |
| == Briefing =====================================================  |
| A hiker fell near the river. Fly to the site, find the casualties  |
| and bring them to the hospital.                                    |
|                                                                    |
| [✈ Move the plane to the start]   [▶ Start the mission]            |
+--------------------------------------------------------------------+
```

## Mission window (while flying)

```
+-- Mission -----------------------------------------------------[_]-+
| Rescue at the river                                                |
| (running)  🕒 04:12   (test fly)                                    |
| +----------------------------------------------------------------+ |
| | (Dispatch) Casualty found. Bring them to the hospital.         | |
| | [⏭ Next]  1 more                                               | |
| +----------------------------------------------------------------+ |
| == Accident site ================================================= |
| ⏳ 03:48 left                                                       |
| ✔ reach_site                                                       |
| ⏳ reach_casualty_a                                                 |
| ○ reach_casualty_b   (waits for other tasks)                       |
| [■ Stop]  [⚑] markers on  3D: 26 shown                             |
| > What happened (12)                                               |
+--------------------------------------------------------------------+
```
