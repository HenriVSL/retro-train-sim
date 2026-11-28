# Train sim genre research (for a small Win98 Finnish passenger-train sim)

Method note: web search only (no Steam review pages could be opened directly). Evidence is
indicative (summaries, forum posts), not statistical. Items marked (inference) are my own
conclusions, not sourced.

## 1. What players love
- Realism of driving and signalling for its own sake. OpenBVE describes itself as focused on
  realism over user-friendliness; fans praise physics, cab sway, sounds, approach-control
  signalling. https://sourceforge.net/app/openbve/ , https://www.railforums.co.uk/threads/new-to-bve.286321/
- Real timetables and prototypical signalling/braking. Zusi 3 (Steam "Very Positive") sells on
  faithful track, authentic braking behaviour, prototypical signalling and timetables; aimed at
  "ambitious hobby train drivers". https://store.steampowered.com/app/1040730/
- Timetable + dispatcher modes: SimRail (Steam "Very Positive", ~5k reviews) reviewers single out the
  built-in timetable and dispatching. https://store.steampowered.com/app/1422130/SimRail/
- Scenario/timetable-style services in TSW6 are called a strong addition (Push Square).
  https://www.pushsquare.com/reviews/ps5/train-sim-world-6
- Skill: arcade-style Densha de Go! is loved for precise braking and stopping to the second/metre.
  https://pcgamer.com/games/sim/somehow-this-japanese-cult-classic-brings-intense-arcade-action-to-train-driving-simulators
- Derail Valley: Steam "Overwhelmingly Positive" (~9k); detailed locos, tactile cab. (Reason not
  verified from reviews; dev claims 50-100 h.) https://store.steampowered.com/app/588030/Derail_Valley/
- Interiors and sound/cab detail: praised in TSW reviews. https://vaporlens.app/app/3656800/train_sim_world_6

## 2. What they hate / find tedious
- Long scenarios that drag; "long runs with all greens" especially with cruise control; career
  scenarios that are just time trials.
  https://steamcommunity.com/app/24010/discussions/3/135514800409796339 ,
  https://gamingtrend.com/reviews/riding-the-rails-train-sim-world-review/ , https://forums.dovetailgames.com/goto/post?id=1015560
- Bugs / unfinished releases, performance (TSW6 "rushed unfinished" threads; SimRail frame drops).
  https://forums.dovetailgames.com/goto/post?id=1045003 , https://vaporlens.app/app/3656800/train_sim_world_6
- DLC pricing; linear scenarios, no scenario editor (TSW, Train Simulator).
  https://primagames.com/gaming/train-simulator-2019-pc-review-all-aboard-for-dlc-town
- Steep learning curve, poor UI, dated graphics (Zusi 3, OpenBVE).
  https://vaporlens.app/app/1040730/zusi_3_aerosoft_edition
- Narrow gameplay and "no purpose/story" (BVE: pre-set route only; SimRail: wish for purpose).
- Community burnout in BVE scene (railforums link above) - content depends on a few authors.
- Mitigations seen: free-roam/quick-drive alongside career (players said they use those instead of
  long scenarios); timetable services of modest length; (inference) time-skip/fast-forward on
  empty stretches, short segments between stops, clear failure reasons. No source found for MSTS
  fast-forward complaints; this is inference from the tedium evidence.

## 3. Small first release: fit vs trap
Fit (inference from above): one route, a few short services, 1 loco/EMU cab, working speed
limits + signals + stop-accuracy scoring, timetable clock, readable failure report.
Traps: dispatcher/multiplayer (SimRail, Zusi), shunting/freight/steam (Derail Valley, TSC), full
cold-start procedures, scenario editor/route editor, many locos, detailed scenery, weather/
day-night, AI traffic with interactions, DLC-style content treadmill. BVE/Zusi show that depth
attracts hobbyists but a steep curve and content upkeep limit reach.

## 4. Scoring / progression that works
- Densha de Go!: points per stop by distance (0 m "Good", +time within ~2 s "Great", 0 cm bonus),
  pass-through stations scored on time, penalties for speed-limit breaches (5-15), overrun per
  metre, combo multiplier in Final, report card on braking/accuracy/safety.
  https://docs.google.com/document/d/1up2i8Iyv-_imCq7S_UTIUItQTdcaJhLc3AFpvdv361M/mobilebasic ,
  https://ddgo-test.netlify.app/3000series/basics
- SimRail / TSW: I found no documented point scoring for SimRail (search found none); its loop is
  timetable-following; TSW has service/scenario timetables with career-style objectives.
- Recommendation (inference): per-stop score = stop distance + arrival time delta + comfort
  (jerk) + speed-limit/signal violations; end-of-run report card; stars/grades per service
  unlock next service. Keep penalties legible so failure is never opaque.

## 5. Cab vs external view; sound
- Cab view is the core (BVE/Zusi are cab-first; TSW praised for interiors). External views are
  secondary; BVE players accept modest graphics ("not amazing but not bad").
- Sound repeatedly mentioned alongside physics as what sells realism (OpenBVE forum praise;
  TSW sound/interior praise). Treat sound (motor, brake, horn, AWS-like beeps, announcements) as
  high priority relative to scenery. (partly inference on weighting)

## 6. Finnish railway content
- No Finnish OpenBVE/MSTS/Trainz package found by search (not proof of absence; check
  railsimroutes.net, Trainz download sites, Finnish forums directly).
- Fans repeatedly ask Dovetail for Finnish routes: Helsinki-Karis, Helsinki-Tampere (Pendolino
  Sm3 and double-deck InterCity with Sr1; later Sr2/Sr3), airport loop via Tikkurila.
  https://forums.dovetailgames.com/threads/helsinki-tampere.70481/ ,
  https://forums.dovetailgames.com/threads/a-finnish-route.92747 ,
  https://forums.dovetailgames.com/posts/1085066
- Fleet facts: Sr1 (1973-, 140 km/h), Sr2 (1995-), Sr3 (Vectron, 2017-), Sm3 Pendolino; 1524 mm gauge.
  https://en.wikipedia.com/wiki/List_of_Finnish_locomotives
- Takeaway: a Finnish niche is underserved; Helsinki-Tampere/Karis with Sr1+IC cars or Sm3 is the
  most requested.

## Recommended first-release scope
Must-have:
- One real route (e.g. Helsinki-Tampere main line, or a shorter section/Karis), one or two
  passenger services, one cab (Sr1 + IC or Sm3).
- Cab instruments: speedometer, brake pressure/controller, traction/brake handle, doors/ready.
- Real speed limits and signals (Finnish signal aspects, ATP/speed supervision) with clear
  warnings and readable failure/penalty messages.
- Station stops with timetable clock; scoring on stop accuracy, punctuality, smoothness, violations
  (Densha de Go style) and an end-of-run report card.
- Sound: motor/brake/wheel/horn/announcement cues.
- Time acceleration or skip across long open stretches; short services (10-20 min).
Nice-to-have:
- Free-run/practice mode, second service/route direction, second loco, simple weather/time-of-day,
  replay/ghost, best-score table, tutorial run.
Cut:
- Dispatcher/multiplayer, shunting/freight/steam, cold-start procedures, route/scenario editors,
  AI traffic interaction, detailed scenery, DLC-like content treadmill, many locos.
