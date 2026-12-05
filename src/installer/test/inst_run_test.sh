#!/bin/sh
# Cloud test of the installer's engine (not part of a release).
#   test/inst_run_test.sh DISC_NBA99 GAME_FOLDER PATCH_EXE [DEMO2000_EXE DEMO2001_EXE]
# DISC_NBA99: the user's disc tables (DISC_NBA99/ORIGDB, DISC_NBA99/DBDATA); GAME_FOLDER: the user's
# game folder for the files the fixes read (POTATO.VIV, speech banks, 0DEFFACE.FSH); PATCH_EXE: EA's
# nbalive99patch_english.exe. All staged in, never committed.
# Builds a stand-in disc (the real tables and archives above, small stand-ins for every other file
# the installer needs), makes it into a plain .iso, a raw Mode 1 .bin with a .cue and a raw Mode 2
# .img, and checks: an install from each source gives the same files; the roster sets come out
# as the Python reference makes them; a repair keeps working tables, saves and settings and
# restores missing files; a second repair switches the set and rewrites our files; wrong inputs
# stop before anything is written. With the two demos (NBADEMOG.EXE, nbalive2001demo_english.exe),
# also Jordan's demo files (0.5.1): built from the demos, kept by a repair without them, and the
# surname-only arena intro without the 2001 demo.
set -e
cd "$(dirname "$0")"
DISC="$1"; G="$2"; P="$3"; D2K="$4"; D2001="$5"
[ -f "$DISC/ORIGDB/PLAYERS.DBF" ] && [ -f "$G/ART/INGAME/MISC/POTATO.VIV" ] && [ -f "$P" ] || { echo "usage: test/inst_run_test.sh DISC_NBA99 GAME_FOLDER PATCH_EXE"; exit 2; }
command -v genisoimage > /dev/null || { echo "needs genisoimage"; exit 2; }
T=$(mktemp -d)
SRC=$(cd ../.. && pwd)
(cd "$SRC/nba99db" && python3 build_jordan99.py > /dev/null && python3 build_cutplayers99.py > /dev/null)
DAT="$SRC/nba99db/out"
g++ -std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -O1 -I../../common -o "$T/inst_test" inst_test.cpp -lm
# stand-in disc
D="$T/disc/NBA99"
mkdir -p "$D/ORIGDB" "$D/DBDATA" "$D/3RASH" "$D/ART/INGAME/PLAYERS" "$D/ART/INGAME/MISC" "$D/ART/INGAME/ANIMS" \
         "$D/SPEECH/PLAYSPCH" "$D/SPEECH/GAMESPCH" "$D/CSV" "$T/disc/SETUP"
cp "$DISC"/ORIGDB/*.DBF "$D/ORIGDB/"; cp "$DISC"/DBDATA/*.DBF "$D/DBDATA/"
cp "$G/ART/INGAME/MISC/POTATO.VIV" "$D/ART/INGAME/MISC/"
cp "$G/ART/INGAME/PLAYERS/0DEFFACE.FSH" "$D/ART/INGAME/PLAYERS/"
for b in PLAYSPCH GAMESPCH; do cp "$G/SPEECH/$b/PLYRHDRS.VIV" "$G/SPEECH/$b/PLYRDATA.VIV" "$D/SPEECH/$b/"; done
for f in NBAWIN.EXE CTRLS.DLL EACSND.DLL FONTRES.DLL INPDEVS.INI MOUSE.FSH SHLWAPI.DLL WININET.DLL 3RASH/VOODOOA.DLL \
         ART/INGAME/PLAYERS/PLRDATA.VIV ART/INGAME/ANIMS/HIGH3R.BIN ART/INGAME/ANIMS/MAIN3R.BIN CSV/LSETUP.CSV; do echo "stand-in $f" > "$D/$f"; done
echo "not copied" > "$T/disc/SETUP/SETUP.EXE"
genisoimage -quiet -relaxed-filenames -iso-level 2 -V NBA99 -o "$T/disc.iso" "$T/disc" 2> /dev/null
python3 - "$T" <<'PY'
import sys
t = sys.argv[1]; d = open(t + '/disc.iso', 'rb').read(); n = len(d) // 2048
sync = b'\x00' + b'\xff' * 10 + b'\x00'
with open(t + '/disc.bin', 'wb') as o:
    for i in range(n): o.write(sync + bytes([0, 2, 0, 1]) + d[i*2048:(i+1)*2048] + bytes(288))
with open(t + '/disc.img', 'wb') as o:
    for i in range(n): o.write(sync + bytes([0, 2, 0, 2]) + bytes(8) + d[i*2048:(i+1)*2048] + bytes(280))
open(t + '/disc.cue', 'w').write('FILE "disc.bin" BINARY\r\n  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\n')
PY
# stand-in for our release files (built into the installer on Windows)
R="$T/rel"; mkdir -p "$R"
for f in NBALive99.exe nba99core.dll glide2x.dll eacsnd.dll SDL3.dll SDL3-LICENSE.txt CRT-SHADERS-LICENSE.txt; do echo "ours $f" > "$R/$f"; done
python3 "$SRC/tools/make_ini.py" "$SRC/common/nba99fix.ini.in" Main > "$R/nba99fix.ini.default"
run() { "$T/inst_test" "$1" "$P" "$2" "$3" "$DAT" "$4" > "$T/log" 2>&1; }
files() { (cd "$1" && find . -type f ! -path "./logs/*" ! -name nba99fix.ini | sort | xargs sha256sum); }
# installs from every source form
run "$T/disc" "$T/i_dir" "$R" shipped || { cat "$T/log"; exit 1; }
files "$T/i_dir" > "$T/ref.txt"
for s in disc.iso disc.cue disc.img disc/NBA99; do
    run "$T/$s" "$T/i_x" "$R" patch || { cat "$T/log"; exit 1; }
    grep -q "Set=patch" "$T/i_x/nba99fix.ini"
    files "$T/i_x" | cmp -s - "$T/ref.txt" || { echo "install from $s differs"; exit 1; }
    rm -rf "$T/i_x"
done
I="$T/i_dir"
[ ! -e "$I/SHLWAPI.DLL" ] && [ ! -e "$I/SETUP" ] && grep -q "stand-in EACSND.DLL" "$I/eacsnd_ea.dll" && grep -q "ours eacsnd.dll" "$I/eacsnd.dll"
grep -q "^Set=shipped" "$I/nba99fix.ini"
for d in saves art/ingame/players/user speech/gamespch/user rosters/shipped/saves rosters/patch/saves; do [ -n "$(cd "$I" && find . -type d -ipath "./$d")" ]; done
# roster sets against the Python reference (dbtool.py apply)
mkdir -p "$T/py/so" "$T/py/po"
cp "$DISC"/ORIGDB/*.DBF "$T/py/so/"; cp "$DISC"/ORIGDB/*.DBF "$T/py/po/"
python3 -I - "$P" "$T/py" <<'PY'
import sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
for i in z.infolist():
    if i.filename.lower().startswith('origdb/'):
        n = i.filename[7:].upper(); data = z.read(i)
        open(sys.argv[2] + '/po/' + n, 'wb').write(data)
        if n == 'SEASONA.DBF': open(sys.argv[2] + '/so/' + n, 'wb').write(data)
PY
(cd "$SRC/nba99db" && python3 dbtool.py apply "$DAT/nba99_jordan.dat" "$T/py/so" > /dev/null && python3 dbtool.py apply "$DAT/nba99_cutplayers.dat" "$T/py/po" > /dev/null)
# then the free agent exchange (each set gets the other's players it lacks)
(cd "$SRC/nba99db" && python3 dbtool.py exchange "$T/py/so" "$T/py/po" "$T/py/x" > /dev/null)
for f in PLAYERS CAREER; do cp "$T/py/x/shipped/$f.DBF" "$T/py/so/"; cp "$T/py/x/patch/$f.DBF" "$T/py/po/"; done
# 0.7.3: then Jordan on the patch set's East All-Stars (record 505)
(cd "$SRC/nba99db" && python3 dbtool.py apply "$DAT/nba99_jordan_allstar.dat" "$T/py/po" > /dev/null)
for f in "$T"/py/so/*.DBF; do cmp "$f" "$I/rosters/shipped/origdb/$(basename "$f")"; done
for f in "$T"/py/po/*.DBF; do cmp "$f" "$I/rosters/patch/origdb/$(basename "$f")"; done
grep -q "Shipped origdb, free agents from the patch set: added" "$I/logs/install.log" && grep -q "Patch origdb, free agents from the shipped set: added" "$I/logs/install.log"
grep -q "Patch origdb, East All-Stars, PLAYERS.DBF: modified 1 records" "$I/logs/install.log"
for f in PLAYERS CAREER TEAMS; do cmp "$I/rosters/patch/origdb/$f.DBF" "$I/rosters/patch/dbdata/$f.DBF"; cmp "$I/rosters/shipped/origdb/$f.DBF" "$I/rosters/shipped/dbdata/$f.DBF"; done
echo "installs: same files from a folder, .iso, .bin/.cue and Mode 2 .img; roster sets match the Python reference"
# repair: working tables, saves and settings kept; origdb and missing files rebuilt
echo X >> "$I/rosters/patch/dbdata/PLAYERS.DBF"; echo X >> "$I/DBDATA/PLAYERS.DBF"; echo X >> "$I/rosters/shipped/origdb/PLAYERS.DBF"
mkdir -p "$I/rosters/patch/saves/000"; echo save > "$I/rosters/patch/saves/000/save.dat"
printf 'Mine=1\r\n' >> "$I/nba99fix.ini"
rm "$I/ART/INGAME/MISC/POTATO.VIV" "$I/ART/INGAME/PLAYERS/update/2MIJORDA.bin"
run "$T/disc.iso" "$I" "$R" patch || { cat "$T/log"; exit 1; }
grep -q "^Repair finished" "$T/log"
tail -c 2 "$I/rosters/patch/dbdata/PLAYERS.DBF" | grep -q X && tail -c 2 "$I/DBDATA/PLAYERS.DBF" | grep -q X
cmp "$I/rosters/shipped/origdb/PLAYERS.DBF" "$T/py/so/PLAYERS.DBF"
[ -f "$I/ART/INGAME/MISC/POTATO.VIV" ] && [ -f "$I/ART/INGAME/PLAYERS/update/2MIJORDA.bin" ] && [ -f "$I/rosters/patch/saves/000/save.dat" ]
grep -q "^Mine=1" "$I/nba99fix.ini" && grep -q "^Set=patch" "$I/nba99fix.ini"
echo "repair: working tables, saves and settings kept; starting tables and missing files rebuilt"
# 0.7.3: Jordan is on the patch set's East All-Stars (505) and still a patch set free agent
python3 -I - "$SRC/nba99db" "$I/rosters/patch/origdb/PLAYERS.DBF" "$I/rosters/shipped/origdb/PLAYERS.DBF" <<'PY'
import sys; sys.path.insert(0, sys.argv[1]); import dbf99
def recs(path):
    t = dbf99.read(path); g = lambda r, f: t.get(r, f)
    return [{f: g(r, f) for f in ('PLAYERID', 'NAME', 'FNAME', 'NUMBER', 'TEAM', 'ID7', 'PLAYERPKG', 'COLOR')} for r in t.records if r[0:1] != b'*']
p, s = recs(sys.argv[2]), recs(sys.argv[3])
a = [r for r in p if str(r['PLAYERID']) == '505']
fa = [r for r in p if r['ID7'] == 'MIJORDA' and str(r['TEAM']) == '29']
s505 = [r for r in s if str(r['PLAYERID']) == '505']
assert len(a) == 1 and a[0]['NAME'] == 'Jordan' and a[0]['FNAME'] == 'Michael' and str(a[0]['NUMBER']) == '23' and str(a[0]['TEAM']) == '30', a
assert len(fa) == 1, fa
assert {k: v for k, v in a[0].items()} == {k: v for k, v in s505[0].items()}, (a, s505)
print('patch set: Jordan on the East All-Stars (505, as shipped 505) and a free agent (PLAYERID %s)' % fa[0]['PLAYERID'])
PY
# a second repair, of the shipped set this time: our files written again, the set switched
run "$T/disc.iso" "$I" "$R" shipped || { cat "$T/log"; exit 1; }
grep -q "Wrote our 8 release files" "$T/log" && grep -q "^Set=shipped" "$I/nba99fix.ini" && grep -q "ours glide2x.dll" "$I/glide2x.dll"
echo "second repair: fine"
# a stopped install (some disc files copied, no NBAWIN.EXE yet) is finished by running again
S="$T/i_stop"; mkdir -p "$S/logs"; (cd "$T/disc/NBA99" && find . -type f ! -iname NBAWIN.EXE | sort | head -40 | while read -r f; do mkdir -p "$S/$(dirname "$f")"; cp "$f" "$S/$f"; done)
printf -- '---- Install ----\r\nStopped. Run the installer again on the same folder to finish (it repairs).\r\n' > "$S/logs/install.log"
[ ! -e "$S/NBAWIN.EXE" ]
run "$T/disc" "$S" "$R" shipped || { cat "$T/log"; exit 1; }
grep -q "^Repair finished" "$T/log" && files "$S" | cmp -s - "$T/ref.txt" || { echo "stopped install not finished as a fresh one"; exit 1; }
# a folder with someone else's logs\install.log is still refused
mkdir -p "$T/other/logs"; echo hello > "$T/other/logs/install.log"
! run "$T/disc" "$T/other" "$R" shipped && [ "$(ls "$T/other")" = logs ]
echo "stopped install: running again finishes it (same files as a fresh install); a foreign install.log is refused"
# wrong inputs: nothing written
mkdir -p "$T/busy"; echo x > "$T/busy/thing.txt"
! run "$T/disc.iso" "$T/busy" "$R" shipped && [ "$(ls "$T/busy")" = thing.txt ]
! "$T/inst_test" "$T/disc.iso" "$T/disc.cue" "$T/n1" "$R" "$DAT" shipped > /dev/null && [ ! -e "$T/n1" ]
mv "$D/ORIGDB/SEASONS.DBF" "$T/"; ! run "$T/disc" "$T/n2" "$R" shipped && [ ! -e "$T/n2" ]; mv "$T/SEASONS.DBF" "$D/ORIGDB/"
rm "$R/glide2x.dll"; ! run "$T/disc" "$T/n3" "$R" shipped && [ ! -e "$T/n3" ]
echo "wrong inputs (busy folder, wrong patch, incomplete disc, installer missing a file): stopped, nothing written"
grep -q "^JordanIntro=surname" "$I/nba99fix.ini" && grep -q "^JordanArt=base" "$I/nba99fix.ini" && [ -f "$I/SPEECH/GAMESPCH/update/MIJORDA.DAT" ]
echo "no demos: head and face K, surname-only arena intro"
if [ -n "$D2001" ]; then
    echo "ours glide2x.dll" > "$R/glide2x.dll"
    # the real art files the head conversion reads, then an install with both demos
    cp "$G/ART/INGAME/PLAYERS/PLRDATA.VIV" "$D/ART/INGAME/PLAYERS/"; cp "$G"/ART/INGAME/ANIMS/HIGH3R.BIN "$G"/ART/INGAME/ANIMS/MAIN3R.BIN "$D/ART/INGAME/ANIMS/"
    J="$T/i_j"; U="$J/ART/INGAME/PLAYERS/update"
    "$T/inst_test" "$T/disc" "$P" "$J" "$R" "$DAT" shipped "$D2K" "$D2001" > "$T/log" 2>&1 || { cat "$T/log"; exit 1; }
    grep "Jordan's" "$T/log"
    ! grep -q "2MIJORDA.bin:" "$T/log"      # with the demo, the base head is not written first
    sha() { sha256sum "$1" | cut -d' ' -f1; }
    [ "$(sha "$U/2MIJORDA.bin")" = ab27d9bc9c162377e68bb8427d01396e75d0922ab8fe68e2676387ec0d68fc33 ]   # the approved research heads
    [ "$(sha "$U/3MIJORDA.bin")" = dbcd8996e85ecd447b0e2eab0b20021380b499c40af30baf8585c4ac7e8347ca ]
    [ "$(sha "$U/1MIJORDA.fsh")" = 4367050f5632e4af* ] 2>/dev/null || [ "$(sha "$U/1MIJORDA.fsh" | cut -c1-16)" = 4367050f5632e4af ]   # the closer portrait
    [ "$(stat -c %s "$U/0MIJORDA.fsh")" = 19256 ]
    [ "$(sha "$J/SPEECH/GAMESPCH/update/MIJORDA.DAT")" = e1e2abe2133460dbbbab0ab68ec71eb00c9b5f243cbc39d30d39c88431d71af3 ]
    grep -q "^JordanArt=demo2000" "$J/nba99fix.ini" && grep -q "^JordanIntro=demo2001" "$J/nba99fix.ini"
    cp "$U/0MIJORDA.fsh" "$T/face.fsh"
    # a repair without the demos keeps them
    "$T/inst_test" "$T/disc" "$P" "$J" "$R" "$DAT" shipped > "$T/log" 2>&1 || { cat "$T/log"; exit 1; }
    grep -q "kept the head, face and portrait" "$T/log" && grep -q "kept the entry built with the 2001 demo" "$T/log"
    cmp "$U/0MIJORDA.fsh" "$T/face.fsh" && [ "$(sha "$U/2MIJORDA.bin")" = ab27d9bc9c162377e68bb8427d01396e75d0922ab8fe68e2676387ec0d68fc33 ]
    [ "$(sha "$J/SPEECH/GAMESPCH/update/MIJORDA.DAT")" = e1e2abe2133460dbbbab0ab68ec71eb00c9b5f243cbc39d30d39c88431d71af3 ]
    grep -q "^JordanArt=demo2000" "$J/nba99fix.ini" && grep -q "^JordanIntro=demo2001" "$J/nba99fix.ini"
    # a wrong file as a demo: stopped, nothing written
    ! "$T/inst_test" "$T/disc" "$P" "$T/n4" "$R" "$DAT" shipped "$P" > /dev/null && [ ! -e "$T/n4" ]
    ! "$T/inst_test" "$T/disc" "$P" "$T/n5" "$R" "$DAT" shipped - "$D2K" > /dev/null && [ ! -e "$T/n5" ]
    echo "demos: head and portrait as approved, arena entry as tested; kept by a repair without them; wrong demo files refused"
fi
rm -rf "$T"
