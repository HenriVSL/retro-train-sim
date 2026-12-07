@echo off
rem play.bat - start Rata 1.0 (Finnish train driver simulator) fullscreen. Resolution: main menu Settings > Video.
rem Switches pass through:
rem   play -window          windowed
rem   play -svc ic93        skip the menus (ic80 ic93 ic142 ic151 ic86 ic183 k9065 k9128 k9289)
rem See README.TXT and PLAY.TXT.
if exist rata.exe goto run
echo rata.exe not found: run play.bat from the Rata folder.
goto end
:run
rata.exe %1 %2 %3 %4 %5 %6 %7 %8 %9
:end
