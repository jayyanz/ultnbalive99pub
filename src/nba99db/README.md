# nba99db: roster data for NBA Live 99 (0.5.0)

Developer tools and builders for our roster data. Nothing here ships EA data: the builders
write only our own values (public facts and our choices, with sources), and the installer
applies them to the user's own tables on the user's machine.

| File | What |
|---|---|
| `layouts.py` | The game's table layouts (PLAYERS 171 fields / 752 bytes, CAREER 37 / 405, TEAMS 103 / 499) and the layout CRC our data files carry. Format knowledge only. |
| `dbf99.py` | Reads and writes the game's dBase III tables (and reads SCHOOLS, which is Visual FoxPro); a table read and written back unchanged is byte-identical. |
| `rosterdat.py` | Our roster data files (NBA99ADD v1): writer, reader and the Python reference applier (APPEND, MODIFY, REPLACE; each safe to repeat). |
| `dbtool.py` | `dump`, `diff`, `apply`, `info`, `layout`, `exchange` (run it with no arguments for help). |
| `freeagents.py` | The free agent exchange (0.5.1): each set gets the other set's players it lacks as free agents. A rule, no data; the installer's C++ is `common/freeagents.inc`. |
| `build_jordan99.py` | `out/nba99_jordan.dat`, `out/nba99_jordan_allstar.dat` (0.7.3) and `out/jordan99_review.csv` from `research/jordan99.json`. |
| `build_cutplayers99.py` | `out/nba99_cutplayers.dat` and `out/cutplayers99_review.csv`: the 12 cut players as free agents in the patch set. |
| `research/cutplayers99.json` | The 12 players' bio, draft, college, 1998-99 jersey and NBA seasons to 1997-98, with sources. |
| `research/cutplayers99_values.json` | Their ratings, codes, skin tone, OVERALLRTG and D block: resulting values only, fitted locally (the fitting code is not in the repo). |
| `research/jordan99.json` | Jordan's bio, draft, keys and season figures (regular season and playoffs, 1984-85 to 1997-98), with sources and the decisions behind each choice. |
| `test/run_test.sh` | Cloud test: builds both data files, applies each with the Python reference and the C++ applier (`common/rosterdb.inc`, built natively), checks both give byte-identical tables and that a second run changes nothing; then the free agent exchange, C++ (`test/fa_test.cpp`) against Python. Needs the user's own PLAYERS.DBF and CAREER.DBF staged in (never committed). |

`out/` is generated (`*.dat` and `*.csv` are never committed); the release build makes the data files.

## Jordan (shipped set; and the patch set's East All-Stars since 0.7.3)
- PLAYERS MODIFY on 303 (Chicago) and 505 (East All-Stars): 58 fields (bio, draft, ID7 / PLAYERPKG / L_PORT =
  `MIJORDA`, 1997-98 regular season and playoffs, starts). EA's ratings, team, flags and the D block stay.
- CAREER REPLACE on 303: 13 rows, 1984-85 to 1997-98 (no 1993-94), playoff starts = playoff games.
- Checks in the builder: points = 2 x FGM + 3PM + FTM every season, made never above attempted, totals
  930 G / 29,277 PTS (regular, to 1997-98) and 179 G / 5,987 PTS (playoffs).
- `nba99_jordan_allstar.dat` (0.7.3): the same PLAYERS MODIFY for 505 alone, for the patch set (applied by the
  installer after the free agent exchange, when 505 is EA's Roster Player there).

## Cut players (patch set only)
- PLAYERS APPEND, PLAYERID 638 to 649 in surname order, team 29 (Free Agents), filled the way EA's patch filled
  the 63 players it added (blank salary, value, envelope, injury and accessory fields; ISROM T; the patch's own
  art and speech key).
- CAREER APPEND: 11 rows for the four with NBA seasons before 1998-99 (Avent, Macon, Sasser, Cunningham).
- Ratings: the 98 method re-fitted to 99 (last NBA season pooled to 500 minutes; under 500 minutes blended towards
  a prior from EA's low-minute players by size, age and draft pick). OVERALLRTG by the game's own rule (rounded
  average of 17 ratings). D block (the season simulator's line): last real NBA season, or for the eight with none
  the weighted average line of the 6 nearest EA-added rookies. Only the values are here.
