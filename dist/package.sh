#!/bin/zsh
# package.sh - Rata release packaging on the Mac (T18, T26). Run after a clean VC6 build of this tree in the VM:
#   ~/Documents/86box/samba/w98 build <tree>          (e.g. rata_rel: rata.exe + simcli; /W3, no warnings)
# Then: dist/package.sh   (from anywhere)
# Makes, all under dist/out/ (gitignored):
#   Rata/                     the staged release folder (explicit file list: logs, shots, bench files or settings a
#                             test run left in the tree can never ship; rata.ini is the COMMITTED copy)
#   rata-<ver>-setup.exe      Setup98 installer (dist/rata-setup.ini, kit ../setup98, read-only)
#   rata-<ver>.zip            portable zip, folder Rata\ inside (unzip to C:\ gives C:\Rata)
# The version comes from win98/rata.h RATA_VERSION and must match dist/rata-setup.ini Version and OutFile.
set -e
ROOT="${0:A:h:h}"
DIST="$ROOT/dist"
OUT="$DIST/out"
KIT="${SETUP98:-$ROOT/../setup98}"
VER=$(sed -n 's/^#define RATA_VERSION *"\([^"]*\)".*/\1/p' "$ROOT/win98/rata.h")
[ -n "$VER" ] || { echo "package: RATA_VERSION not found in win98/rata.h" >&2; exit 1; }
MAN="$DIST/rata-setup.ini"
tr -d '\r' < "$MAN" | grep -qx "Version=$VER" || { echo "package: $MAN Version is not $VER" >&2; exit 1; }
grep -q "^OutFile=out/rata-$VER-setup.exe" "$MAN" || { echo "package: $MAN OutFile is not out/rata-$VER-setup.exe" >&2; exit 1; }
SETUP="$OUT/rata-$VER-setup.exe"
ZIP="$OUT/rata-$VER.zip"
REL="$OUT/Rata"

[ -f "$ROOT/rata.exe" ] || { echo "package: rata.exe missing: build it in the VM first (w98 build <tree>)" >&2; exit 1; }
[ -x "$KIT/tools/pack98" ] || { echo "package: Setup98 kit not found at $KIT (set SETUP98=<kit folder>)" >&2; exit 1; }

# --- stage the release folder -----------------------------------------------------------------------------------
rm -rf "$REL"
mkdir -p "$REL/data/services" "$REL/data/stock" "$REL/data/art/x2" "$REL/data/tex" "$REL/data/mesh" "$REL/data/snd"
cp -p "$ROOT/rata.exe" "$ROOT/play.bat" "$REL/"
# shipped defaults (800x600 fullscreen, quality low, default keys): the committed rata.ini, not a played-with copy
if git -C "$ROOT" cat-file -e HEAD:rata.ini 2>/dev/null; then
  git -C "$ROOT" show HEAD:rata.ini > "$REL/rata.ini"
  cmp -s "$REL/rata.ini" "$ROOT/rata.ini" || echo "package: note: ./rata.ini differs from the committed copy; shipping the committed one"
else
  cp -p "$ROOT/rata.ini" "$REL/rata.ini"
fi
cp -p "$ROOT"/data/services/*.rrp "$ROOT"/data/services/*.svc "$REL/data/services/"   # not the bake logs (*.log.txt)
cp -p "$ROOT"/data/stock/*.txt "$REL/data/stock/"
cp -p "$ROOT"/data/art/*.bmp "$REL/data/art/"
cp -p "$ROOT"/data/art/x2/*.bmp "$REL/data/art/x2/"
cp -p "$ROOT"/data/tex/*.bmp "$REL/data/tex/"
cp -p "$ROOT"/data/mesh/*.msh "$REL/data/mesh/"
cp -p "$ROOT"/data/snd/*.wav "$REL/data/snd/"
# text files for Win98: Windows-1252, CRLF
totxt() { iconv -f UTF-8 -t CP1252 "$1" | perl -pe 's/\r?\n/\r\n/' > "$2"; }
cp -p "$DIST/README.TXT" "$DIST/PLAY.TXT" "$REL/"
totxt "$ROOT/LICENSE" "$REL/LICENSE.TXT"
totxt "$ROOT/DATA_LICENSE" "$REL/DATA_LICENSE.TXT"
totxt "$ROOT/CHANGELOG.md" "$REL/CHANGELOG.TXT"
python3 -I - "$REL" <<'EOF'
import sys, os
rel = sys.argv[1]
for n in ('README.TXT', 'PLAY.TXT', 'LICENSE.TXT', 'DATA_LICENSE.TXT', 'CHANGELOG.TXT', 'play.bat', 'rata.ini'):
    b = open(os.path.join(rel, n), 'rb').read()
    lf = b.count(b'\n'); crlf = b.count(b'\r\n')
    if lf != crlf:
        sys.exit('package: %s must have CRLF line endings (LF %d, CRLF %d)' % (n, lf, crlf))
ini = open(os.path.join(rel, 'rata.ini'), 'rb').read().decode('latin-1')
for want in ('width=800\r\n', 'height=600\r\n', 'fullscreen=1\r\n', 'quality=low\r\n', 'jkv_mode=helpful\r\n',
             'aids=1\r\n', 'aid_cue=0\r\n', 'panel=0\r\n', 'tilt=2\r\n'):
    if want not in ini:
        sys.exit('package: rata.ini is not the shipped default (missing %r)' % want.strip())
for bad in ('last_service', 'last_filter'):
    if bad + '=' in ini:
        sys.exit('package: rata.ini carries a played-with setting (%s)' % bad)
EOF
NFILES=$(cd "$REL" && find . -type f | wc -l | tr -d ' ')
echo "staged: ${REL#$ROOT/} ($NFILES files, $(du -sh "$REL" | cut -f1))"

# --- installer ----------------------------------------------------------------------------------------------------
rm -f "$SETUP"
"$KIT/tools/pack98" "$MAN" -q
"$KIT/tools/pack98" -t "$SETUP" > /dev/null
echo "setup: ${SETUP#$ROOT/} (pack98 -t ok)"

# --- portable zip -------------------------------------------------------------------------------------------------
rm -f "$ZIP"
(cd "$OUT" && find Rata -type f | LC_ALL=C sort | zip -qX "$ZIP" -@)
echo "zip:   ${ZIP#$ROOT/} ($(unzip -l "$ZIP" | tail -1 | awk '{print $2}') files)"

echo "sizes and MD5:"
for f in "$REL/rata.exe" "$SETUP" "$ZIP"; do
  printf '       %10d  %s  %s\n' "$(stat -f %z "$f")" "$(md5 -q "$f")" "${f#$ROOT/}"
done
