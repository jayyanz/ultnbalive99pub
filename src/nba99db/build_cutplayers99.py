"""Builds out/nba99_cutplayers.dat: the 12 players EA's v1.1 patch left off its rosters, as free agents.

Inputs  research/cutplayers99.json         public facts and NBA seasons to 1997-98, with sources
        research/cutplayers99_values.json  ratings, codes, skin tone and D block (resulting values only,
                                           fitted locally; 28 Nov 2026: no fitting code in the repo)
Output  out/nba99_cutplayers.dat           NBA99ADD v1, applied by the installer to the patch set's dbdata and
                                           origdb only (the shipped set is not changed)
        out/cutplayers99_review.csv        every value written, with its source and flags

Sections:
  PLAYERS APPEND  12 records, PLAYERID 638 to 649 in surname order (the patch set ends at 637), team 29 (Free
                  Agents), filled the way EA's patch filled the 63 players it added: blank salary, value,
                  envelope, injury and accessory fields; ISROM T; the art and speech key is the patch's own key.
  CAREER  APPEND  one row per NBA season to 1997-98 (Avent, Macon, Sasser, Cunningham), regular season and
                  playoffs; traded seasons as one row ("MIL-ORL"), as EA's table has them.
Needs no game files (layouts.py). Output is deterministic.
"""
import csv, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rosterdat as R     # noqa: E402

OUT = os.path.join(HERE, 'out')
FIRST_ID = 638            # the patch set's PLAYERIDs end at 637
FA_TEAM = 29
POS = {'C': 0, 'PF': 1, 'SF': 2, 'SG': 3, 'PG': 4}
# SCHOOLS.DBF ids (format knowledge: the table's own numbering); 109 = "High School", as EA used for 1998's
# high-school draftees
SCHOOL = {'Seton Hall': 250, 'Ohio State': 211, 'Liberty': 139, 'Temple': 280, 'Texas Tech': 290, 'Nebraska': 188,
          'Eastern Michigan': 80, 'Kentucky': 133, 'North Carolina': 198, 'Rhode Island': 231, None: 109}
COLS = ['G', 'GS', 'MP', 'FG', 'FGA', '3P', '3PA', 'FT', 'FTA', 'ORB', 'DRB', 'AST', 'STL', 'BLK', 'TOV', 'PF', 'PTS']
UNPREFIXED = [('GAMES', 'G'), ('MINUTES', 'MP'), ('FGATTEMPTS', 'FGA'), ('FGMADE', 'FG'), ('THREEPTATT', '3PA'),
              ('THREEPTMAD', '3P'), ('FTATTEMPTS', 'FTA'), ('FTMADE', 'FT'), ('OFFREB', 'ORB'), ('DEFREB', 'DRB'),
              ('ASSISTS', 'AST'), ('STEALS', 'STL'), ('BLOCKS', 'BLK'), ('TURNOVERS', 'TOV'), ('PERFOUL', 'PF')]
C_S = [('SGAMES', 'G'), ('SSTART', 'GS'), ('SMINUTES', 'MP'), ('SFGMADE', 'FG'), ('SFGATTEMPT', 'FGA'),
       ('STHREEPTMA', '3P'), ('STHREEPTAT', '3PA'), ('SFTMADE', 'FT'), ('SFTATTEMPT', 'FTA'), ('SOFFREB', 'ORB'),
       ('SDEFREB', 'DRB'), ('SASSISTS', 'AST'), ('SSTEALS', 'STL'), ('STURNOVERS', 'TOV'), ('SBLOCKS', 'BLK'),
       ('SPERFOUL', 'PF')]
C_P = [(k.replace('S', 'P', 1), c) for k, c in C_S]


def check(facts):
    for p in facts:
        for y, s in list(p['seasons'].items()) + [(y, ['po'] + v) for y, v in p['playoffs'].items()]:
            v = dict(zip(COLS, s[1:]))
            if v['PTS'] != 2 * v['FG'] + v['3P'] + v['FT'] or v['FG'] > v['FGA'] or v['3P'] > v['3PA'] \
                    or v['FT'] > v['FTA'] or v['3P'] > v['FG'] or v['GS'] > v['G']:
                raise SystemExit('%s %s: figures do not add up' % (p['key'], y))
        if len(p['key']) != 7:
            raise SystemExit('%s: key must be 7 characters' % p['key'])


def build():
    facts = json.load(open(os.path.join(HERE, 'research', 'cutplayers99.json')))['players']
    vals = json.load(open(os.path.join(HERE, 'research', 'cutplayers99_values.json')))
    check(facts)
    facts.sort(key=lambda p: (p['last'], p['first']))
    precs, crecs, review = [], [], []
    for i, p in enumerate(facts):
        v = vals['players'][p['key']]
        pid = FIRST_ID + i
        flags = list(v['flags'])
        pos_l = [POS[x] for x in p['positions'].split('-')]
        hand = {'R': 0, 'L': 1}.get(p['hand'])
        if hand is None:
            hand = 0; flags.append('shooting hand not in the sources: right assumed')
        d = p.get('draft')
        if d:
            draft = dict(DPLACE=d['overall'], DROUND=d['round'], DOVERALL=d['overall'], DRAFTYEAR=d['year'], DRAFTEDBY=d['team'])
        else:
            draft = dict(DPLACE=-1, DROUND=-1, DOVERALL=-1, DRAFTYEAR=p['draft_year_undrafted'], DRAFTEDBY='--')
        seasons = sorted(p['seasons'].items())
        rec = dict(NAME=p['last'], FNAME=p['first'], PLAYERID=pid, NUMBER=p['jersey'], POSITION=pos_l[0],
                   POSITION2=pos_l[1] if len(pos_l) > 1 else -1, HEIGHT=p['height_in'], WEIGHT=p['weight_lb'],
                   YEARSEXP=len(seasons), SCHOOLNUM=SCHOOL[p['college']], COLOR=v['COLOR'], HAND=hand,
                   EYEWEAR=0, OVERALLRTG=v['OVERALLRTG'], ORIGTEAM=FA_TEAM, TEAM=FA_TEAM, ROSTERPOS=i,
                   BIRTHDATE=p['birth_date'].replace('-', ''), BIRTHTOWN=p['birth_city'], BIRTHSTATE=p['birth_state'],
                   DHOW='F', DFROM='--', ISPLAYABLE='T', ISCREATED='F', ISROM='T', ISHIDDEN='F', ISFEMALE='F',
                   ID7=p['key'], L_PORT='1%s.FSH' % p['key'], PLAYERPKG='0%s.FSH' % p['key'],
                   INSEASON='F', INPLAYOFF='F', **draft)
        rec.update(v['ratings'])
        rec.update({k: int(x) if k != 'CAREERPKG' else x for k, x in v['codes'].items()})
        rec.update(v['dblock'])
        last = p['seasons'].get('1997')
        if last:      # the unprefixed block is the 1997-98 season only (EA left it blank otherwise)
            s = dict(zip(COLS, last[1:]))
            rec.update({f: s[c] for f, c in UNPREFIXED}, EJECT=0, GAMESSTART=s['GS'])
        r = R.blank_record('PLAYERS.DBF')
        for k, x in rec.items():
            R.put('PLAYERS.DBF', r, k, x)
        precs.append(r)
        for y, s in seasons:
            sv = dict(zip(COLS, s[1:]))
            row = [('YEAR', int(y)), ('TEAM', s[0]), ('PLAYERID', pid)] + [(f, sv[c]) for f, c in C_S] + [('SEJECT', 0)]
            po = p['playoffs'].get(y)
            if po:
                pv = dict(zip(COLS, po))
                row += [(f, pv[c]) for f, c in C_P if c != 'GS'] + [('PSTART', pv['GS']), ('PEJECT', 0)]
            else:
                row += [(f, 0) for f, c in C_P] + [('PEJECT', 0)]
            cr = R.blank_record('CAREER.DBF')
            for k, x in row:
                R.put('CAREER.DBF', cr, k, x)
            crecs.append(cr)
        rv = dict(KEY=p['key'], PLAYERID=pid, NAME='%s %s' % (p['first'], p['last']), SOURCE=p['source'],
                  JERSEY_SOURCE=p.get('jersey_source', ''), DRAFT_SOURCE=p.get('draft_source', ''),
                  NBA_SEASONS=' '.join(y for y, _ in seasons), NBA_1998_99=p.get('nba_1998_99', ''),
                  FLAGS='; '.join(flags + ([p['notes']] if p.get('notes') else [])))
        rv.update({k: rec[k] for k in ('NUMBER', 'POSITION', 'POSITION2', 'HEIGHT', 'WEIGHT', 'YEARSEXP', 'SCHOOLNUM',
                                       'COLOR', 'HAND', 'BIRTHDATE', 'BIRTHTOWN', 'BIRTHSTATE', 'DRAFTEDBY', 'DRAFTYEAR',
                                       'DOVERALL', 'OVERALLRTG')})
        rv.update(v['ratings']); rv.update(v['codes']); rv.update(v['dblock'])
        review.append(rv)
    os.makedirs(OUT, exist_ok=True)
    R.save([R.Section('PLAYERS.DBF', R.OP_APPEND, 'PLAYERID', precs),
            R.Section('CAREER.DBF', R.OP_APPEND, 'PLAYERID', crecs)], os.path.join(OUT, 'nba99_cutplayers.dat'))
    with open(os.path.join(OUT, 'cutplayers99_review.csv'), 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=list(review[0])); w.writeheader(); w.writerows(review)
    print('nba99_cutplayers.dat: PLAYERS APPEND %d (IDs %d-%d), CAREER APPEND %d rows'
          % (len(precs), FIRST_ID, FIRST_ID + len(precs) - 1, len(crecs)))


if __name__ == '__main__':
    build()
