#!/bin/sh
# Builds the Main and Debug releases with mingw-w64 (i686, 32-bit).
#   ./build.sh            both builds
#   ./build.sh main       Main only
#   ./build.sh debug      Debug only
# Output per build (Main, Debug): dist/NBALive99Setup-<version>-<build>.exe, the installer, which carries
# every file it installs; and dist/NBALive99Fix-<version>-<build>.zip, the same files for a hand install
# (launcher, DLLs, SDL3.dll, nba99fix.ini.default; the installer is not in it), from dist/<build>/.
# Releases never contain nba99fix.ini: the launcher makes it from
# nba99fix.ini.default on the first start, so copying a new release over an
# install keeps the user's settings.
# The Debug build also carries 3rash\voodoologa.dll (thrash_log: logs every call
# the game makes to EA's 3D driver; off unless [nba99] ThrashLog=1) and
# eacsnd_log.dll (eacsnd_log: logs every call the game makes to EA's sound DLL;
# off unless [nba99] EacsndLog=1).
# Tools that are not part of a release (glide2x_log, eacsnd_test) are built to dist/Tools/;
# 'tools' also runs the 3D sound maths test (eacsnd/test/mixtest.cpp).
set -e
cd "$(dirname "$0")"
SRC=$(pwd)
CC=i686-w64-mingw32-g++   # C++ in the restricted subset (README "C++ rules")
CCC=i686-w64-mingw32-gcc  # C, for glide2x_log (a tool, not part of a release)
RC=i686-w64-mingw32-windres
VERSION=$(cat VERSION)
MAJ=$(echo $VERSION | cut -d. -f1); MIN=$(echo $VERSION | cut -d. -f2); PAT=$(echo $VERSION | cut -d. -f3)
STAMP=$(date -u +%Y%m%d.%H%M)
python3 tools/gen_glide_stubs.py glide2x
python3 tools/gen_thrash_thunks.py thrash_log
(cd nba99db && python3 build_jordan99.py > /dev/null && python3 build_cutplayers99.py > /dev/null)   # our roster data, built into the installer

build() {   # $1 = Main or Debug
    V=$1
    if [ $V = Debug ]; then DBG=1; OPT="-O1 -g -fno-omit-frame-pointer"; STRIP=""; else DBG=0; OPT="-O2"; STRIP="-s"; fi
    DEFS="-DNBA99_DEBUG=$DBG -DNBA99_VERSION_MAJOR=$MAJ -DNBA99_VERSION_MINOR=$MIN -DNBA99_VERSION_PATCH=$PAT -DNBA99_BUILD_STAMP=\"$STAMP\""
    B=$SRC/build/$V; O=$SRC/dist/$V
    rm -rf $B $O; mkdir -p $B $O
    LINE="$VERSION $V ($STAMP)"
    res() {   # $1 name, $2 description, $3 file type (1 exe, 2 dll)
        sed -e "s|@DESC@|$2|" -e "s|@NAME@|$1|" -e "s|@TYPE@|$3|" -e "s|@LINE@|$LINE|" -e "s|@BUILD@|$V|" \
            -e "s|@MAJ@|$MAJ|g" -e "s|@MIN@|$MIN|g" -e "s|@PAT@|$PAT|g" -e "s|@DEBUGFLAG@|$( [ $DBG = 1 ] && echo 1 || echo 0 )|" \
            common/version.rc.in > $B/$1.rc
        $RC -O coff -o $B/$1.res $B/$1.rc
    }
    CF="$OPT -std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -I$SRC/common $DEFS $STRIP -static-libgcc"
    res NBALive99.exe "NBA Live 99 launcher" 1
    $CC $CF -mwindows -o $O/NBALive99.exe launcher/launcher.cpp $B/NBALive99.exe.res -lversion
    res nba99core.dll "NBA Live 99 core fixes" 2
    $CC $CF -shared -o $O/nba99core.dll nba99core/nba99core.cpp $B/nba99core.dll.res -lwinmm -lversion
    res glide2x.dll "NBA Live 99 Glide 2 on Direct3D 11" 2
    $CC $CF -Wno-unused-function -shared -o $O/glide2x.dll glide2x/gl_api.cpp glide2x/gl_d3d.cpp glide2x/gl_win.cpp \
        glide2x/gl_stubs.cpp glide2x/glide2x.def $B/glide2x.dll.res -ld3d11 -ldxgi -luuid -lgdi32
    res eacsnd.dll "NBA Live 99 sound on SDL3" 2
    $CC $CF -shared -o $O/eacsnd.dll eacsnd/eacsnd.cpp eacsnd/eacsnd.def $B/eacsnd.dll.res
    cp third_party/SDL3.dll third_party/SDL3-LICENSE.txt $O/   # SDL 3.2.26 (32-bit) with its zlib licence
    if [ $V = Debug ]; then
        mkdir -p $O/3rash
        res voodoologa.dll "NBA Live 99 THRASH call log (Debug tool)" 2
        $CC $CF -shared -o $O/3rash/voodoologa.dll thrash_log/thrash_log.cpp \
            thrash_log/thrash.def $B/voodoologa.dll.res -Wl,--enable-stdcall-fixup
        res eacsnd_log.dll "NBA Live 99 sound DLL call log (Debug tool)" 2
        $CC $CF -shared -o $O/eacsnd_log.dll eacsnd_log/eacsnd_log.cpp eacsnd_log/eacsnd_log.def $B/eacsnd_log.dll.res
    fi
    cp third_party/CRT-SHADERS-LICENSE.txt $O/              # MIT notice for the CRT shaders in glide2x.dll
    python3 tools/make_ini.py common/nba99fix.ini.in $V > $O/nba99fix.ini.default   # never nba99fix.ini (user settings)
    # The installer, last: everything it installs is built into it (RCDATA 101/102 our roster data,
    # 103 the list of our release files, 200 + n the file on line n), so it needs nothing next to it.
    res NBALive99Setup.exe "NBA Live 99 portable installer" 1
    (cd $O && find . -type f | sed 's|^\./||' | sort) > $B/ourfiles.lst
    printf '1 24 "%s"\n' "$SRC/installer/installer.manifest" >> $B/NBALive99Setup.exe.rc   # RT_MANIFEST: asInvoker
    printf '101 RCDATA "%s"\n102 RCDATA "%s"\n103 RCDATA "%s"\n' "$SRC/nba99db/out/nba99_jordan.dat" \
        "$SRC/nba99db/out/nba99_cutplayers.dat" "$B/ourfiles.txt" >> $B/NBALive99Setup.exe.rc
    : > $B/ourfiles.txt; N=200
    while read -r f; do
        printf '%s\r\n' "$(echo "$f" | tr '/' '\\')" >> $B/ourfiles.txt
        printf '%d RCDATA "%s"\n' $N "$O/$f" >> $B/NBALive99Setup.exe.rc; N=$((N + 1))
    done < $B/ourfiles.lst
    $RC -O coff -o $B/NBALive99Setup.exe.res $B/NBALive99Setup.exe.rc
    $CC $CF -mwindows -I$SRC/installer -o dist/NBALive99Setup-$VERSION-$V.exe installer/installer.cpp $B/NBALive99Setup.exe.res \
        -lcomdlg32 -lshell32 -lole32 -lcomctl32
    # Only these files may be in a release: no EA files, no personal art, and never
    # nba99fix.ini (a release that carried it would overwrite the user's settings).
    for f in $(cd $O && find . -type f | sed 's|^\./||'); do
        case "$f" in
            NBALive99.exe|nba99core.dll|glide2x.dll|eacsnd.dll|SDL3.dll|SDL3-LICENSE.txt|nba99fix.ini.default|CRT-SHADERS-LICENSE.txt) ;;
            3rash/voodoologa.dll) [ $V = Debug ] || { echo "build: thrash_log is Debug only"; exit 1; } ;;
            eacsnd_log.dll) [ $V = Debug ] || { echo "build: eacsnd_log is Debug only"; exit 1; } ;;
            *) echo "build: refusing to package $f (not a release file)"; exit 1 ;;
        esac
    done
    rm -f dist/NBALive99Fix-$VERSION-$V.zip
    (cd $O && zip -q -9 -r ../NBALive99Fix-$VERSION-$V.zip .)
    echo "$V $VERSION ($STAMP): NBALive99Setup-$VERSION-$V.exe; zip: $(cd $O && find . -type f | sed 's|^\./||' | tr '\n' ' ')"
}

tools() {   # not part of a release
    T=$SRC/dist/Tools; mkdir -p $T/glide2x_log
    python3 tools/gen_glide_thunks.py glide2x_log
    $CCC -O2 -Wall -shared -static-libgcc -o $T/glide2x_log/glide2x.dll glide2x_log/glide2x_log.c glide2x_log/glide2x.def \
        -Wl,--enable-stdcall-fixup
    cp glide2x_log/glide2x_log.ini $T/glide2x_log/
    mkdir -p $T/eacsnd_test   # sound test for our eacsnd.dll (run in the game folder)
    $CC -O2 -std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -I$SRC/common -static-libgcc -s \
        -o $T/eacsnd_test/sndtest.exe eacsnd/test/sndtest.cpp
    g++ -O1 -Wall -o $SRC/build/mixtest eacsnd/test/mixtest.cpp && $SRC/build/mixtest   # 3D maths, on this machine
}

case "${1:-all}" in
    main) build Main ;;
    debug) build Debug ;;
    tools) tools ;;
    all) build Main; build Debug; tools ;;
    *) echo "usage: $0 [main|debug|tools|all]"; exit 1 ;;
esac
