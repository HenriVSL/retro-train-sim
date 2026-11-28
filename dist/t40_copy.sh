#!/bin/sh
# t40_copy.sh - copy the current Rata play-test build to the ThinkPad T40 at C:\TRAIN (user's wish, 2026-11-25).
# Copies only what the game needs: rata.exe, rata.ini, play.bat, data\ and the play-test guide. Overwrites.
# The T40 pulls the files from its M: share (mkeep connects M: while the Mac answers). Exit 3 = T40 away.
T40=~/Documents/86box/samba/t40
"$T40" ping >/dev/null 2>&1 || { echo "T40 away (exit 3)"; exit 3; }
"$T40" sh 'if not exist C:\TRAIN\nul mkdir C:\TRAIN' \
          'xcopy M:\dev\rata\rata.exe C:\TRAIN\ /Y' \
          'xcopy M:\dev\rata\play.bat C:\TRAIN\ /Y' \
          'xcopy M:\dev\rata\playtest\m4\PLAYTEST_1.1.md C:\TRAIN\ /Y' \
          'if not exist C:\TRAIN\rata.ini xcopy M:\dev\rata\rata.ini C:\TRAIN\ /Y' \
          'xcopy M:\dev\rata\data C:\TRAIN\data\ /E /I /Y' \
          'dir C:\TRAIN'
