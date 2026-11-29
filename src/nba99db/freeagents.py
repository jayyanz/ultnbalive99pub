"""Free agent exchange between the two roster sets (0.5.1).

Each set gets, as free agents, the players of the other set that it does not have: the shipped
set gets the players EA added in the v1.1 patch (and our 12), the patch set gets the players the
patch deleted (and Jordan). Nothing of EA's is stored here: the records are copied at install
time from the user's own tables, so this is a rule, not data.

Rule (the installer's C++ in src/common/freeagents.inc follows it byte for byte):
  - a player of the source set moves if his ID7 is not in the target set, he is on a club or a
    free agent there (team 0 to 29, not the All-Star teams 30 and 31), and he is not one of the
    same-man pairs below whose other key the target set has;
  - moved players are added in NAME then FNAME order (the padded field bytes), with PLAYERID from
    the target's highest + 1 (kept under 1000, where the game numbers its own new players), TEAM
    and ORIGTEAM 29 (Free Agents) and ROSTERPOS after the target's free agents; every other field
    is the source set's own;
  - their CAREER rows follow in the same order, each with the new PLAYERID;
  - then every free agent of the target set (team 29) gets a new ROSTERPOS, 0 up, in NAME then
    FNAME order (record order for ties), because the game lists free agents by ROSTERPOS.
Repeating it changes nothing (the moved players are then in the target set).
"""
import dbf99

FA_TEAM = 29
GAME_IDS_FROM = 1000
# one man under two keys: Brian Williams took the name Bison Dele in 1998
SAME_MAN = (('BRWILLI', 'BIDELE'),)


def _live(t):
    return [r for r in t.records if r[0:1] != b'*']


def _num(t, r, f):
    v = t.get(r, f)
    return int(v) if v else 0


def plan(to_pl, from_pl):
    """The source records that move into the target, in the order they are added."""
    have = {t for t in (to_pl.get(r, 'ID7') for r in _live(to_pl)) if t}
    out, seen = [], set()
    for r in _live(from_pl):
        k = from_pl.get(r, 'ID7')
        if not k or k in have or k in seen or _num(from_pl, r, 'TEAM') > FA_TEAM:
            continue
        if any(k in pair and (set(pair) - {k}) & have for pair in SAME_MAN):
            continue
        seen.add(k)
        out.append(r)
    o_n, l_n = from_pl.index['NAME'][4], from_pl.index['NAME'][2]
    o_f, l_f = from_pl.index['FNAME'][4], from_pl.index['FNAME'][2]
    out.sort(key=lambda r: (bytes(r[o_n:o_n + l_n]), bytes(r[o_f:o_f + l_f])))
    return out


def exchange(to_pl, to_ca, from_pl, from_ca):
    """Add the moved players to to_pl and their rows to to_ca (in place). Returns (players, rows)."""
    if to_pl.layout() != from_pl.layout() or to_ca.layout() != from_ca.layout():
        raise ValueError('the two sets have different table layouts')
    moved = plan(to_pl, from_pl)
    if not moved:
        return 0, 0
    next_id = max(_num(to_pl, r, 'PLAYERID') for r in _live(to_pl)) + 1
    if next_id + len(moved) > GAME_IDS_FROM:
        raise ValueError('PLAYERIDs would reach %d' % GAME_IDS_FROM)
    pos = sum(1 for r in _live(to_pl) if _num(to_pl, r, 'TEAM') == FA_TEAM)
    if pos + len(moved) > 99:
        raise ValueError('more than 99 free agents')
    rows_by_id = {}
    for r in _live(from_ca):
        rows_by_id.setdefault(_num(from_ca, r, 'PLAYERID'), []).append(r)
    nrows = 0
    for i, r in enumerate(moved):
        old = _num(from_pl, r, 'PLAYERID')
        n = bytearray(r)
        to_pl.put(n, 'PLAYERID', next_id + i)
        to_pl.put(n, 'TEAM', FA_TEAM)
        to_pl.put(n, 'ORIGTEAM', FA_TEAM)
        to_pl.put(n, 'ROSTERPOS', pos + i)
        to_pl.records.append(n)
        for c in rows_by_id.get(old, []):
            m = bytearray(c)
            to_ca.put(m, 'PLAYERID', next_id + i)
            to_ca.records.append(m)
            nrows += 1
    o_n, l_n = to_pl.index['NAME'][4], to_pl.index['NAME'][2]
    o_f, l_f = to_pl.index['FNAME'][4], to_pl.index['FNAME'][2]
    fas = [r for r in _live(to_pl) if _num(to_pl, r, 'TEAM') == FA_TEAM]
    fas.sort(key=lambda r: (bytes(r[o_n:o_n + l_n]), bytes(r[o_f:o_f + l_f])))
    for i, r in enumerate(fas):
        to_pl.put(r, 'ROSTERPOS', i)
    return len(moved), nrows
