"""Builds out/nba99_jordan.dat: Michael Jordan in the shipped rosters' Roster Player records.

Input   research/jordan99.json   public facts, season figures and our choices, with sources
Output  out/nba99_jordan.dat     NBA99ADD v1 (rosterdat.py), applied by the installer to the
                                 shipped set's dbdata and origdb
        out/nba99_jordan_allstar.dat  0.7.3: the same PLAYERS MODIFY for record 505 only (no CAREER),
                                 applied to the patch set's origdb after the free agent exchange,
                                 when 505 is still EA's Roster Player there
        out/jordan99_review.csv  every value written, with its source

Sections:
  PLAYERS MODIFY  records 303 (Chicago) and 505 (East All-Stars): bio, draft, keys, the
                  1997-98 regular season (unprefixed block) and playoffs (P block), starts.
                  Ratings, team, roster position, flags, the D block and everything else
                  stay as the user's table has them.
  CAREER  REPLACE PLAYERID 303 (the disc has one zero 1997 row): one row per season played,
                  1984-85 to 1997-98 (no 1993-94), regular season and playoffs. 505 gets none,
                  like every All-Star duplicate.
Needs no game files: the table layouts are in layouts.py. Output is deterministic.
"""
import csv, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rosterdat as R     # noqa: E402

OUT = os.path.join(HERE, 'out')

# PLAYERS stat fields <- research columns
REG = [('GAMES', 'G'), ('MINUTES', 'MIN'), ('FGATTEMPTS', 'FGA'), ('FGMADE', 'FGM'), ('THREEPTATT', '3PA'),
       ('THREEPTMAD', '3PM'), ('FTATTEMPTS', 'FTA'), ('FTMADE', 'FTM'), ('OFFREB', 'ORB'), ('DEFREB', 'DRB'),
       ('ASSISTS', 'AST'), ('STEALS', 'STL'), ('BLOCKS', 'BLK'), ('TURNOVERS', 'TOV'), ('PERFOUL', 'PF')]
PO = [('PGAMES', 'G'), ('PMINUTES', 'MIN'), ('PFGATTEMPT', 'FGA'), ('PFGMADE', 'FGM'), ('PTHREEPTAT', '3PA'),
      ('PTHREEPTMA', '3PM'), ('PFTATTEMPT', 'FTA'), ('PFTMADE', 'FTM'), ('POFFREB', 'ORB'), ('PDEFREB', 'DRB'),
      ('PASSISTS', 'AST'), ('PSTEALS', 'STL'), ('PBLOCKS', 'BLK'), ('PTURNOVERS', 'TOV'), ('PPERFOUL', 'PF')]
# CAREER fields <- research columns (S = regular season, P = playoffs)
C_REG = [('SGAMES', 'G'), ('SSTART', 'GS'), ('SMINUTES', 'MIN'), ('SFGMADE', 'FGM'), ('SFGATTEMPT', 'FGA'),
         ('STHREEPTMA', '3PM'), ('STHREEPTAT', '3PA'), ('SFTMADE', 'FTM'), ('SFTATTEMPT', 'FTA'),
         ('SOFFREB', 'ORB'), ('SDEFREB', 'DRB'), ('SASSISTS', 'AST'), ('SSTEALS', 'STL'), ('STURNOVERS', 'TOV'),
         ('SBLOCKS', 'BLK'), ('SPERFOUL', 'PF')]
C_PO = [('PGAMES', 'G'), ('PMINUTES', 'MIN'), ('PFGMADE', 'FGM'), ('PFGATTEMPT', 'FGA'), ('PTHREEPTMA', '3PM'),
        ('PTHREEPTAT', '3PA'), ('PFTMADE', 'FTM'), ('PFTATTEMPT', 'FTA'), ('POFFREB', 'ORB'), ('PDEFREB', 'DRB'),
        ('PASSISTS', 'AST'), ('PSTEALS', 'STL'), ('PTURNOVERS', 'TOV'), ('PBLOCKS', 'BLK'), ('PPERFOUL', 'PF')]


def seasons(d, kind):
    cols = d[kind + '_cols']
    return {int(y): dict(zip(cols, v)) for y, v in d[{'regular': 'regular_season', 'playoff': 'playoffs'}[kind]].items()}


def check(reg, po):
    for y, s in list(reg.items()) + list(po.items()):
        if s['PTS'] != 2 * s['FGM'] + s['3PM'] + s['FTM']:
            raise SystemExit('points do not add up in %d' % y)
        if s['FGM'] > s['FGA'] or s['3PM'] > s['3PA'] or s['FTM'] > s['FTA'] or s['3PM'] > s['FGM']:
            raise SystemExit('made > attempted in %d' % y)
    tr = {c: sum(s[c] for s in reg.values()) for c in ('G', 'PTS', 'MIN')}
    tp = {c: sum(s[c] for s in po.values()) for c in ('G', 'PTS', 'MIN')}
    # published totals: career 1,072 G / 32,292 PTS less Washington (2001-03: 142 G, 3,015 PTS); playoffs 179 / 5,987
    if (tr['G'], tr['PTS']) != (930, 29277) or (tp['G'], tp['PTS']) != (179, 5987):
        raise SystemExit('season totals differ from the published career totals: %r %r' % (tr, tp))
    if set(reg) != set(po) or sorted(reg) != [1984, 1985, 1986, 1987, 1988, 1989, 1990, 1991, 1992, 1994, 1995, 1996, 1997]:
        raise SystemExit('unexpected seasons')
    return tr, tp


def build():
    d = json.load(open(os.path.join(HERE, 'research', 'jordan99.json')))
    reg, po = seasons(d, 'regular'), seasons(d, 'playoff')
    tr, tp = check(reg, po)
    last = int(d['last_season'])
    review = []

    # PLAYERS MODIFY
    vals = [(f, v, why) for f, v, why in d['players']]
    vals += [(f, reg[last][c], 'regular season %d-%02d, public' % (last, (last + 1) % 100)) for f, c in REG]
    vals += [('EJECT', 0, 'no ejection recorded in 1997-98')]
    vals += [(f, po[last][c], 'playoffs %d, public' % (last + 1)) for f, c in PO]
    vals += [('PEJECT', 0, 'no ejection recorded in the 1998 playoffs')]
    names = [f for f, _, _ in vals]
    if len(set(names)) != len(names):
        raise SystemExit('field set twice')
    mask = R.mask_for('PLAYERS.DBF', names)
    precs = []
    for pid in d['slots']:
        rec = R.blank_record('PLAYERS.DBF')
        R.put('PLAYERS.DBF', rec, 'PLAYERID', pid)       # key only, not in the mask
        for f, v, why in vals:
            R.put('PLAYERS.DBF', rec, f, v)
            if pid == d['slots'][0]:
                review.append(['PLAYERS', 'MODIFY 303 and 505', f, v, why])
        precs.append(rec)
    sec_p = R.Section('PLAYERS.DBF', R.OP_MODIFY, 'PLAYERID', precs, mask)

    # CAREER REPLACE
    crecs = []
    for y in sorted(reg):
        rec = R.blank_record('CAREER.DBF')
        row = [('YEAR', y), ('TEAM', d['career_team']), ('PLAYERID', d['slots'][0])]
        row += [(f, reg[y][c]) for f, c in C_REG] + [('SEJECT', 0)]
        row += [(f, po[y][c]) for f, c in C_PO] + [('PSTART', po[y]['G']), ('PEJECT', 0)]
        for f, v in row:
            R.put('CAREER.DBF', rec, f, v)
        review.append(['CAREER', 'REPLACE 303', 'row %d-%02d' % (y, (y + 1) % 100),
                       ' '.join('%s=%s' % fv for fv in row[3:]), 'season figures, public; PSTART = PGAMES (decision)'])
        crecs.append(rec)
    sec_c = R.Section('CAREER.DBF', R.OP_REPLACE, 'PLAYERID', crecs)

    os.makedirs(OUT, exist_ok=True)
    R.save([sec_p, sec_c], os.path.join(OUT, 'nba99_jordan.dat'))
    # 0.7.3: the patch set's East All-Stars record 505 (EA's Roster Player there too); Jordan himself
    # reaches the patch set as a free agent through the exchange, which runs first
    allstar = [r for pid, r in zip(d['slots'], precs) if int(pid) == 505]
    if len(allstar) != 1:
        raise SystemExit('no record 505 in the slots')
    R.save([R.Section('PLAYERS.DBF', R.OP_MODIFY, 'PLAYERID', allstar, mask)], os.path.join(OUT, 'nba99_jordan_allstar.dat'))
    with open(os.path.join(OUT, 'jordan99_review.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['table', 'operation', 'field', 'value', 'source or note'])
        w.writerows(review)
    print('nba99_jordan_allstar.dat: PLAYERS MODIFY 505 (%d fields)' % len(names))
    print('nba99_jordan.dat: PLAYERS MODIFY %d records (%d fields), CAREER REPLACE %d rows; '
          'regular %d G %d PTS, playoffs %d G %d PTS' % (len(precs), len(names), len(crecs),
                                                         tr['G'], tr['PTS'], tp['G'], tp['PTS']))


if __name__ == '__main__':
    build()
