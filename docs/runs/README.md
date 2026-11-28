# Autopilot runs (T4, 2026-11-25; T16 2026-11-28)

Made with `cd simcli && sh scripts/t4_runs.sh` (Mac clang build): for every `data/services/*.svc`, `simcli -svc <id>.svc
-autopilot -report -summary <id>_summary.csv -csv <id>_track.csv -every 600`, the same with `-jkv helpful`
(`<id>_helpful_*`) and (T16) `-apflat` (`<id>_flat_report.txt`: the autopilot ignores the timetable and runs at the
limits, to show what arriving minutes early scores now). Dry rail, defaults of every tunable table.

## T25 (2026-11-29): stop window 80 m short, misplaced-stop refusal
No run changed: every service's autopilot hash (both JKV modes) and report card are identical to the files here (the
autopilot stops within 0.04 m of the mark, so the wider arrival window and the `RT_DREF_PLACE` refusal never act).
VC6 (VM A) prints the same hashes for ic93 `b5906a41`, k9065 `b46c5a7a`, s9 `34cb3413`.

## T22 (2026-11-28): Sm3 Pendolino on HKI-Lahti (T21's first bakes)
New services from T21 (Kerava-Lahti oikorata): S 9 / S 115 HKI-LH (S 9 = 2 units), S 64 / S 72 LH-HKI, IC 5 / IC 8.
Every earlier run and hash is unchanged. Sm3 autopilot (dual handles; docs/SERVICE.md 5):
| service | grade | score | arrivals vs timetable | energy | coasted | hash realistic / helpful | flat out |
|---|---|---|---|---|---|---|---|
| s9 HKI-LH Sm3 x2 | A / A | 883 / 883 | PSL -7.9, TKL +11.8, LH -12.9 s | 109 % | 22 % | `34cb3413` / `c4b8c4bf` | 722 B, 217.5 km/h |
| s115 HKI-LH Sm3 | A / A | 883 / 883 | PSL -6.4, TKL +11.1, LH -12.6 s | 109 % | 22 % | `5f9504e5` / `4e96189a` | 674 B |
| s64 LH-HKI Sm3 | A / A | 875 / 875 | TKL -6.6, PSL +9.8, HKI -8.2 s | 119 % | 26 % | `f1e9f1d0` / `b6f44555` | 631 C |
| s72 LH-HKI Sm3 | A / A | 885 / 885 | TKL -6.6, PSL -12.6, HKI -14.1 s | 115 % | 26 % | `3c29b2dc` / `9f22edbe` | 601 C |
| ic5 / ic8 (Sr2) | A / A | 844 / 877 | | | | `fb77fc0b` / `44681862` | |
These depend on T21's current bakes (re-run the script after a re-bake).

## T19 (2026-11-28): K services without phantom long-distance ghosts, 8 km route window, door commands
The K services were re-baked without the R / Z / IC ghosts on the city track (docs/SIGNALS_JKV.md 8): k9065 / k9128 /
k9289 hashes `b46c5a7a` / `3f91c351` / `b46c5a7a`, helpful `36a5828f` / `7c9633ee` / `36a5828f` (were `17786a19` /
`71145e8c` / `14a76df5`, `85e26b14` / `6bc43370` / `eb018de2`); scores unchanged (3610 / 3330 / 3610, helpful 3640 /
3370 / 3640, flat 3590 / 3310 / 3590): the autopilot on time never met those ghosts. All IC runs (both modes) and
their hashes are identical to T16 below (the wider route window and the door commands change nothing there).
Driving-aid brake points (read-only, not in the runs): Sm5 stop brakings agree with the autopilot within +11 m on
average (were 369 m early).

## T16 (2026-11-28): realistic JKV display lead, timetable + energy scoring, coasting autopilot, Sm5
T15 re-baked all services (6 IC + 3 Sm5 commuter "HL" services HKI-KE with formation marks). New scoring: arrival
and timing points peak at on time (early loses too), energy used vs the timetable reference (max 40); best 950 (IC) /
3700 (Sm5, 14 stops). The autopilot keeps the timetable with a grid running-time estimate, coasting where the slack
allows.
| service | JKV | grade | score | arrivals vs timetable | energy | coasted | hash (Mac) | flat out |
|---|---|---|---|---|---|---|---|---|
| ic93 HKI-RI | realistic / helpful | S / S | 942 / 942 | PSL +3.4, TKL +3.0, RI +1.1 s | 103 % | 33 % | `b08e2b6c` / `3b2ce50f` | 747 B, RI -594 s, 140 % |
| ic151 HKI-RI | | S / S | 942 / 942 | PSL +3.8, TKL +3.0, RI +1.1 s | 103 % | | `3b24fef7` / `59975207` | 727 B |
| ic183 HKI-RI | | S / S | 942 / 942 | PSL -1.4, TKL +3.1, RI -0.1 s | 110 % | 33 % | `1c55d0ab` / `a176a7ff` | 764 B, RI -584 s, 141 % |
| ic142 RI-HKI (push-pull) | | S / S | 938 / 938 | TKL -5.5, PSL -1.7, HKI +0.4 s | 111 % | 37 % | `f5080808` / `094c7b72` | 660 C, TKL -296 s, 257 % |
| ic80 RI-HKI | | S / S | 932 / 942 | TKL -2.9, PSL -2.0, HKI +0.4 s | 119 % | | `ef0f095b` / `5a26aac4` | 659 C |
| ic86 RI-HKI | | S / S | 938 / 938 | TKL -6.2, PSL -1.7, HKI +0.2 s | 109 % | | `3e6bc64d` / `fd8b4fac` | 659 C |
| k9065 HKI-KE Sm5 x2 | | S / S | 3610 / 3640 | -9.7..+16.8 s, KE -1.4 s | 88 % | | `17786a19` / `85e26b14` | 3590 S |
| k9128 KE-HKI Sm5 x1 | | A / A | 3330 / 3370 | +10..+36 s mid-route, HKI +1.8 s | 84 % | | `71145e8c` / `6bc43370` | 3310 A |
| k9289 HKI-KE Sm5 x2 | | S / S | 3610 / 3640 | as k9065 | 88 % | | `14a76df5` / `eb018de2` | 3590 S |
No penalties in any run, every stop within 0.04 m (Sm5: 0.02 m, at the formation mark), wet rail: same grades
(k9128 A). k9128 loses its points to an Aja 35 departure from Kerava and tight sections southbound (the autopilot's
EMU braking stays at <= 0.72 m/s2 for comfort); the commuter timetables have no slack, so flat out scores the same.
VC6: not re-checked (VM A was locked by the main session during T16).

## Earlier
| file | content |
|---|---|
| `<id>_report.txt` | simcli summary + the report card (`rt_report_card`) |
| `<id>_summary.csv` | one row per timing point (`pass`) and stop (`stop`: times, delta, stop error, points, comfort), then the penalty log |
| `<id>_track.csv` | every 10 s: position, speed, forces, pressures, limit, service/JKV/signal state, autopilot target and binding constraint (`ap_bind`: 0 cruise, 1 limit, 2 stop, 3 signal, 4 Aja 35, 5 JKV permitted, 6 JKV target, 7 holding) |
T16 track columns at the end: `ap_coast` (1 = the timetable allows coasting, +2 = coasting this step), `ap_cap_kmh`
(timetable cruise cap, 0 none), `ap_est_s` (estimated arrival vs timetable at the next stop for the chosen policy),
`brake_dem` (combined controller brake demand 0..1), `bc_avg` (average cylinder pressure).

T9 (2026-11-25): each service also runs with `-jkv helpful` -> `<id>_helpful_report.txt / _summary.csv / _track.csv`.

| service | JKV mode | grade | score | penalties | stops: arrival vs timetable | replay hash (Mac = VC6) |
|---|---|---|---|---|---|---|
| ic93_20261124 (IC 93 HKI-RI) | realistic | S | 885 / 910 | 0 | PSL +3.4, TKL -6.7, RI +9.4 s | `c4b4fe62` |
| | helpful | S | 885 / 910 | 0 | PSL +3.4, TKL -6.7, RI +9.4 s | `af539f35` |
| ic183_20261124 (IC 183 HKI-RI) | realistic | S | 870 / 910 | 0 | PSL -11.4, TKL -22.1, RI +10.5 s | `e7189610` |
| | helpful | S | 870 / 910 | 0 | PSL -11.4, TKL -27.2, RI +10.5 s | `c837dc2b` |
| ic142_20261124 (IC 142 RI-HKI, push-pull) | realistic | S | 890 / 910 | 0 | TKL -13.3, PSL -7.2, HKI -3.3 s | `69ffe694` |
| | helpful | S | 890 / 910 | 0 | TKL -13.3, PSL -7.2, HKI -3.4 s | `05b9d786` |
Departures on the second of the timetable in every run.

**T13 (2026-11-25):** JKV preview in HELPFUL (targets known >= 5 km ahead and shown at once; permitted curve unchanged)
and the early-departure grace: every run drives exactly as before (same reports apart from 1-3 more events: earlier
JKV new-target events in helpful); realistic hashes unchanged, helpful hashes `010f7d84` / `102863f3` / `ccc0025c` ->
`af539f35` / `c837dc2b` / `05b9d786`. `simcli -svc <id>.svc -autopilot -aid` prints the new driving aid (sim_aid).

**T9 re-bake (2026-11-25):** smoothed geometry and curvature (CURV), vertical curves in the gradient profile (GRAD),
virtual JKV repeater groups 20 m after the stop marks (docs/BAKE_NOTES.md). The repeaters remove the creep after the
platform stops: time from starting to 300 m past the mark IC 93 PSL 70 -> 33 s, TKL 75 -> 34 s, IC 183 PSL 63 -> 39 s,
TKL 73 -> 35 s, IC 142 TKL 47 -> 35 s. The trains now reach Tikkurila earlier (IC 93 -6.7 s, IC 183 -22 s; were +4.4 /
+2.8 s), which costs 10 time points there (60 -> 50; the autopilot aims 25 s early at stops), and pass Puistola /
Tapanila further ahead of their (unreachable, SERVICE.md 6) times: scores 895 / 885 / 890 -> 885 / 870 / 890, all S.
HELPFUL vs REALISTIC: same scores and stop results except IC 183 (its Pasila departure is 5 s quicker in helpful:
the repeater sits 60 m before the exit signal, inside the 200 m supervision zone).
Before T9: hashes `b7d3cfbf` / `6e52d118` / `1cd499d2`.

**T5 re-run (2026-11-25):** loco automatic brake cut out while the e-brake works (no wheel-slide lamp on dry rail),
exit signals clear 3 s before the departure time for a train ready in time (departures were 6-7 s late, now under
1 s), Ed/Edfs 26.4 m. Before T5: 880 / 885 / 890, hashes `2d7451cd` / `a1630cfd` / `35295080`.

**VC6 check (2026-11-25, T9, VM A, lock free, headless `w98 run`):** `simcli.exe` and `rt_tests.exe` rebuilt by VC6
(/W3, no warnings) print the same six service hashes (both JKV modes), the same replay hashes (`07b443a6`,
`4fa8e18b`, `75619d32`, `8db33ed4`) and a `rt_tests` output identical to the Mac's (251 passed).

**VC6 check (2026-11-25, T5, VM A, lock free, headless `w98 run`):** `simcli.exe` and `rt_tests.exe` rebuilt by VC6
(/W3, no warnings) print the same three service hashes, the same replay hashes (`07b443a6`, `4fa8e18b`, `ccbc3287`,
`aac329e5`) and a `rt_tests` output identical to the Mac's (220 passed). (T4's first check: same report cards and
`-summary` CSVs byte-identical apart from CRLF.) A run takes ~16 s in the VM, 0.12 s on the Mac.
Discussion of the results: `docs/SERVICE.md` section 6.
