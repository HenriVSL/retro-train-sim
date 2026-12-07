RATA 1.1 - Finnish train driver simulator for Windows 98
=========================================================

Drive real trains on real Finnish main lines, on a real day's timetable:
InterCity trains with a VR Sr2 electric locomotive to Riihimaki and Lahti,
Helsinki - Kerava commuter trains with an Sm5 electric unit, and the Sm3
Pendolino tilting train at 220 km/h over the Kerava - Lahti oikorata (new in
1.1, see CHANGELOG.TXT). Track, gradients, curves,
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
Setup (rata-1.1-setup.exe) installs into C:\Program Files\Rata with a Start
menu folder and an optional desktop shortcut. Running it over Rata 1.0 (or
any newer setup over an older one) upgrades in place and keeps your rata.ini
(settings and keys; settings new in 1.1 start at their defaults). Uninstall
from the Start menu or Control Panel > Add/Remove Programs; it asks before
deleting your settings and logs. Silent install: rata-1.1-setup.exe /S
(/D=C:\Games\Rata as the last switch picks another folder).

The portable zip (rata-1.1.zip) needs no install: unzip it anywhere and run
rata.exe or play.bat in the Rata folder. To remove it, delete the folder. To
keep your 1.0 settings, copy your old rata.ini into the new folder.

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
S 64     Lahti 11:50 - Helsinki 12:44        Sm3 Pendolino
S 9      Helsinki 16:14 - Lahti 17:06        Sm3 Pendolino x 2 (320 m)
S 72     Lahti 19:50 - Helsinki 20:44        Sm3 Pendolino
S 115    Helsinki 21:14 - Lahti 22:06        Sm3 Pendolino
IC 5     Helsinki 13:14 - Lahti 14:06        Sr2 + 6 coaches
IC 8     Lahti 15:50 - Helsinki 16:44        Sr2 + 5 coaches, push-pull

Push-pull: you drive the Edo cab car at the front, with the Sr2 controls.
Riihimaki 71.6 km, Kerava 28.8 km, Lahti 104.5 km (stops Pasila, Tikkurila;
the Pendolino runs at up to 220 km/h on the oikorata, the InterCity at 160).


COMMAND LINE (rata.exe or play.bat)
-----------------------------------
-window       windowed instead of fullscreen
-svc ic93     skip the menus and drive IC 93 (also ic80 ic142 ic151 ic86
              ic183 k9065 k9128 k9289 s64 s9 s72 s115 ic5 ic8_)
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

Rata is not affiliated with or endorsed by Fintraffic, VR, HSL, Stadler or
Alstom.


CREDITS AND LICENCE
-------------------
Designed and directed by Henri Lavikainen; developed with Claude (Anthropic)
coding agents, 2026. Built with Visual C++ 6.0 on Windows 98. Installer:
Setup98. All art and sound were generated for Rata.

Code, art and sound: MIT License, Copyright (c) 2026 Henri Lavikainen
(LICENSE.TXT). Railway data: Fintraffic, CC BY 4.0, modified
(DATA_LICENSE.TXT). Changes: CHANGELOG.TXT.
