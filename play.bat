@echo off
rem play.bat - start Rata (Finnish train driver sim) fullscreen (resolution: main menu Options). Switches pass through:
rem   play -window          windowed
rem   play -svc ic93        skip the menus (ic80 ic93 ic142 ic151 ic86 ic183 k9065 k9128 k9289)
rem See playtest\m3\PLAYTEST_M3.md and docs\FRONTEND.md.
if exist rata.exe goto run
M:
cd \dev\rata
:run
rata.exe %1 %2 %3 %4 %5 %6 %7 %8 %9
