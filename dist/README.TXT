RATA 1.0 - Finnish train driver simulator for Windows 98
=========================================================

Drive real trains on the real Helsinki - Riihimaki main line, on a real day's
timetable: InterCity trains with a VR Sr2 electric locomotive, and Helsinki -
Kerava commuter trains with an Sm5 electric unit. Track, gradients, curves,
speed limits, signals, balises, stations and platforms come from Fintraffic's
open railway data; the other trains you meet really ran on 24 November 2026.

Stop at every station with the front of the train at the stop mark, open the
doors on the right side, leave on time, obey the signals and the JKV train
protection, and get a report card at the end.

Quick start: see PLAY.TXT. In the game, F1 in the main menu opens the Help.
Home page and source code: https://github.com/HenriVSL/retro-train-sim


SYSTEM REQUIREMENTS
-------------------
- Windows 98 or 98 SE, DirectX 6.1 or later
- A Direct3D 3D card with 16 MB or more (3dfx Voodoo3 class or better),
  16-bit 800 x 600 display
- Pentium II or faster, 128 MB RAM, about 75 MB of disk space
- A sound card (optional)

Quality "low" (the default) runs at 50-60 fps on a Pentium II 233 with a
Voodoo3. On a faster PC choose quality "high" in Settings > Video (more 3D
models, longer view distance, sharper desk art from 1200 pixels wide), and a
higher resolution (up to 1600 x 1200).


INSTALL AND UNINSTALL
---------------------
Setup (rata-1.0-setup.exe) installs into C:\Program Files\Rata with a Start
menu folder and an optional desktop shortcut. Running a newer setup upgrades
in place and keeps your rata.ini (settings and keys). Uninstall from the Start
menu or Control Panel > Add/Remove Programs; it asks before deleting your
settings and logs. Silent install: rata-1.0-setup.exe /S
(/D=C:\Games\Rata as the last switch picks another folder).

The portable zip (rata-1.0.zip) needs no install: unzip it anywhere and run
rata.exe or play.bat in the Rata folder. To remove it, delete the folder.

Rata writes only into its own folder: rata.ini (settings), rata.log and
screenshots (F12) in shots\.


THE SERVICES (real trains of Tuesday 24.11.2026)
------------------------------------------------
IC 80    Riihimaki 08:06 - Helsinki 08:59    Sr2 + 6 coaches, push-pull
IC 93    Helsinki 09:00 - Riihimaki 09:50    Sr2 + 5 coaches
IC 142   Riihimaki 12:06 - Helsinki 12:59    Sr2 + 6 coaches, push-pull
IC 151   Helsinki 15:00 - Riihimaki 15:50    Sr2 + 5 coaches
IC 86    Riihimaki 17:06 - Helsinki 17:59    Sr2 + 5 coaches, push-pull
IC 183   Helsinki 20:00 - Riihimaki 20:50    Sr2 + 7 coaches
K 9065   Helsinki 07:11 - Kerava 07:45       Sm5 x 2, 14 stops
K 9128   Kerava 10:32 - Helsinki 11:06       Sm5 x 1, 14 stops
K 9289   Helsinki 18:01 - Kerava 18:35       Sm5 x 2, 14 stops

Push-pull: you drive the Edo cab car at the front, with the Sr2 controls.


COMMAND LINE (rata.exe or play.bat)
-----------------------------------
-window       windowed instead of fullscreen
-svc ic93     skip the menus and drive IC 93 (also ic80 ic142 ic151 ic86
              ic183 k9065 k9128 k9289)
-nosound      no sound


DATA SOURCE
-----------
Source: Fintraffic / digitraffic.fi, license CC 4.0 BY

Tracks, heights, signals, balises, speed limits, stations and platforms from
the Digitraffic Infra-API; timetables, train compositions and the other trains
of 24.11.2026 from the Digitraffic rail API. The data was modified: smoothed,
combined with generated objects and baked into the game's route files.
Licence: Creative Commons Attribution 4.0 International,
https://creativecommons.org/licenses/by/4.0/ (see DATA_LICENSE.TXT).
Signal aspect capabilities of some signals were looked up from
OpenStreetMap, © OpenStreetMap contributors (ODbL).

Rata is not affiliated with or endorsed by Fintraffic, VR, HSL or Stadler.


CREDITS AND LICENCE
-------------------
Designed and directed by Henri Lavikainen; developed with Claude (Anthropic)
coding agents, 2026. Built with Visual C++ 6.0 on Windows 98. Installer:
Setup98. All art and sound were generated for Rata.

Code, art and sound: MIT License, Copyright (c) 2026 Henri Lavikainen
(LICENSE.TXT). Railway data: Fintraffic, CC BY 4.0, modified
(DATA_LICENSE.TXT). Changes: CHANGELOG.TXT.
