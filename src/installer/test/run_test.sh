#!/bin/sh
# Cloud test of the installer's file fixes (not part of a release).
#   test/run_test.sh GAME_FOLDER
# GAME_FOLDER holds the user's own game files the fixes read (staged in, never committed):
# SPEECH\PLAYSPCH and SPEECH\GAMESPCH (PLYRHDRS.VIV, PLYRDATA.VIV), ART\INGAME\MISC\POTATO.VIV and
# ART\INGAME\PLAYERS\0DEFFACE.FSH. Builds the test natively and with mingw (and lists its imports),
# writes the fixes to a scratch folder, then checks that a second run changes nothing, that a
# different file in the way of a speech fix is left alone, and that one in the way of a Jordan
# file is replaced.
set -e
cd "$(dirname "$0")"
G="$1"
[ -f "$G/SPEECH/PLAYSPCH/PLYRDATA.VIV" ] && [ -f "$G/ART/INGAME/MISC/POTATO.VIV" ] || { echo "usage: test/run_test.sh GAME_FOLDER"; exit 2; }
T=$(mktemp -d)
g++ -std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -O1 -I../../common -o "$T/filefix_test" filefix_test.cpp
i686-w64-mingw32-g++ -std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -O1 -I../../common -static-libgcc -static-libstdc++ -o "$T/filefix_test.exe" filefix_test.cpp
i686-w64-mingw32-objdump -p "$T/filefix_test.exe" | grep "DLL Name"
O="$T/out"
mkdir -p "$O/SPEECH/PLAYSPCH/update" "$O/SPEECH/GAMESPCH/update" "$O/ART/INGAME/PLAYERS/update"
"$T/filefix_test" "$G" "$O"
"$T/filefix_test" "$G" "$O" | grep -v "already in place" && { echo "second run changed something"; exit 1; }
echo x > "$O/SPEECH/GAMESPCH/update/DAOLTHU.HDR"
echo x > "$O/ART/INGAME/PLAYERS/update/2MIJORDA.bin"
"$T/filefix_test" "$G" "$O" > "$T/log" && { echo "a file in the way of a speech fix was overwritten"; exit 1; }
grep -q "DAOLTHU.HDR: a different file" "$T/log" && [ "$(cat "$O/SPEECH/GAMESPCH/update/DAOLTHU.HDR")" = x ]
grep -q "2MIJORDA.bin: replaced" "$T/log" && [ "$(wc -c < "$O/ART/INGAME/PLAYERS/update/2MIJORDA.bin")" -eq 19716 ]
echo "file fixes: written, second run changes nothing, speech fixes keep other files, Jordan's files are replaced"
echo "$O"
