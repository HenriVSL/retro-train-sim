@echo off
rem play.bat - start Rata 1.1 (Finnish train driver simulator) fullscreen. Resolution: main menu Settings > Video.
rem Switches pass through:
rem   play -window          windowed
rem   play -svc ic93        skip the menus (ic93 k9065 s9 ic5 ...: see README.TXT)
rem See README.TXT and PLAY.TXT.
if exist rata.exe goto run
echo rata.exe not found: run play.bat from the Rata folder.
goto end
:run
rata.exe %1 %2 %3 %4 %5 %6 %7 %8 %9
:end
