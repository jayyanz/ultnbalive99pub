#!/bin/sh
# Cloud test of the roster data and the C++ applier (not part of a release).
#   test/run_test.sh SHIPPED_TABLES PATCH_TABLES
# Each folder holds the user's own PLAYERS.DBF and CAREER.DBF (the disc's ORIGDB and the v1.1 patch's origdb,
# file names in upper case; staged in, never committed).
# Builds both data files, applies each with the Python reference and with the C++ applier (native g++), checks
# the results are byte-identical and that a second run changes nothing; then the free agent exchange
# between the two sets, C++ against Python.
set -e
cd "$(dirname "$0")/.."
[ -f "$1/PLAYERS.DBF" ] && [ -f "$2/PLAYERS.DBF" ] || { echo "usage: test/run_test.sh SHIPPED_TABLES PATCH_TABLES"; exit 2; }
T=$(mktemp -d)
python3 build_jordan99.py
python3 build_cutplayers99.py
g++ -std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -Wno-format-truncation -O1 -I../common -o "$T/rosterdb_test" test/rosterdb_test.cpp
g++ -std=gnu++17 -fno-exceptions -fno-rtti -Wall -Wextra -Wno-format-truncation -O1 -fsanitize=address,undefined -I../common -o "$T/fa_test" test/fa_test.cpp
check() {   # $1 data file, $2 tables
    rm -rf "$T/py" "$T/cpp"; mkdir -p "$T/py" "$T/cpp"
    cp "$2/PLAYERS.DBF" "$2/CAREER.DBF" "$T/py/"
    python3 dbtool.py apply "$1" "$T/py" > /dev/null
    "$T/rosterdb_test" "$1" "$2" "$T/cpp"
    cmp "$T/py/PLAYERS.DBF" "$T/cpp/PLAYERS.DBF"
    cmp "$T/py/CAREER.DBF" "$T/cpp/CAREER.DBF"
    cp "$T/cpp/PLAYERS.DBF" "$T/cpp/CAREER.DBF" "$T/py/"
    "$T/rosterdb_test" "$1" "$T/py" "$T/cpp" | grep -q -v "already" && { echo "second run changed something"; exit 1; }
    cmp "$T/py/PLAYERS.DBF" "$T/cpp/PLAYERS.DBF"
    cmp "$T/py/CAREER.DBF" "$T/cpp/CAREER.DBF"
    python3 dbtool.py layout "$T/cpp/PLAYERS.DBF"
    python3 dbtool.py layout "$T/cpp/CAREER.DBF"
    echo "$1: C++ and Python identical, second run changes nothing"
}
check out/nba99_jordan.dat "$1"
mkdir -p "$T/sets/shipped" "$T/sets/patch"; cp "$T/cpp/PLAYERS.DBF" "$T/cpp/CAREER.DBF" "$T/sets/shipped/"
check out/nba99_cutplayers.dat "$2"
cp "$T/cpp/PLAYERS.DBF" "$T/cpp/CAREER.DBF" "$T/sets/patch/"
# free agent exchange (0.5.1): the sets with Jordan and the 12, each given the other's players it lacks
mkdir -p "$T/fpy" "$T/fcpp/shipped" "$T/fcpp/patch"
python3 dbtool.py exchange "$T/sets/shipped" "$T/sets/patch" "$T/fpy"
"$T/fa_test" "$T/sets/shipped" "$T/sets/patch" "$T/fcpp"
for s in shipped patch; do for f in PLAYERS CAREER; do cmp "$T/fpy/$s/$f.DBF" "$T/fcpp/$s/$f.DBF"; python3 dbtool.py layout "$T/fcpp/$s/$f.DBF"; done; done
echo "free agent exchange: C++ and Python identical, a second run changes nothing (address sanitiser clean)"
rm -rf "$T"
