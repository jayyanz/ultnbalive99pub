"""Developer tool for NBA Live 99's tables. Reads the user's own files; never ships their contents.

  python dbtool.py dump  TABLE.DBF [out.csv] [--where FIELD=VALUE]
        every record as CSV (all fields, deleted records marked)
  python dbtool.py diff  A.DBF B.DBF --key FIELD[,FIELD]
        records only in A, only in B, and field by field changes for records in both
  python dbtool.py apply DATA.dat FOLDER [OUTFOLDER]
        apply one of our roster data files (NBA99ADD) to the tables in FOLDER, the Python
        reference for the installer's C++ applier (writes OUTFOLDER, default FOLDER)
  python dbtool.py info  DATA.dat
        list the sections of a roster data file
  python dbtool.py layout TABLE.DBF
        check a table against our known layout (layouts.py)
  python dbtool.py exchange SHIPPED PATCH OUT
        the free agent exchange (freeagents.py): each set gets the other's players it lacks;
        writes OUT/shipped and OUT/patch (PLAYERS.DBF, CAREER.DBF), the reference for the installer
"""
import csv, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dbf99            # noqa: E402
import layouts          # noqa: E402
import rosterdat        # noqa: E402
import freeagents       # noqa: E402


def cmd_dump(args):
    t = dbf99.read(args[0])
    out = open(args[1], 'w', newline='', encoding='utf-8') if len(args) > 1 and not args[1].startswith('--') else sys.stdout
    where = None
    if '--where' in args:
        k, v = args[args.index('--where') + 1].split('=', 1)
        where = (k, v)
    names = [f[0] for f in t.fields]
    w = csv.writer(out)
    w.writerow(['_deleted'] + names)
    for r in t.rows():
        if where and r.get(where[0]) != where[1]:
            continue
        w.writerow(['*' if r['_deleted'] else ''] + [r[n] for n in names])


def cmd_diff(args):
    a, b = dbf99.read(args[0]), dbf99.read(args[1])
    key = args[args.index('--key') + 1].split(',')
    if a.layout() != b.layout():
        print('layouts differ:')
        print('  only in A:', [f for f in a.layout() if f not in b.layout()])
        print('  only in B:', [f for f in b.layout() if f not in a.layout()])
    ka = {tuple(r[k] for k in key): r for r in a.rows()}
    kb = {tuple(r[k] for k in key): r for r in b.rows()}
    names = [f[0] for f in a.fields if f[0] in b.index]
    only_a = sorted(set(ka) - set(kb)); only_b = sorted(set(kb) - set(ka))
    print('records: A %d, B %d; only in A %d, only in B %d' % (len(ka), len(kb), len(only_a), len(only_b)))
    for k in only_a: print('  - only in A', k)
    for k in only_b: print('  + only in B', k)
    nchg = 0
    for k in sorted(set(ka) & set(kb)):
        ch = [(n, ka[k][n], kb[k][n]) for n in names if ka[k][n] != kb[k][n]]
        if ch:
            nchg += 1
            print('  ~', k, '; '.join('%s %r -> %r' % c for c in ch))
    print('changed records:', nchg)


def cmd_apply(args):
    data = rosterdat.load(args[0])
    src = args[1]; dst = args[2] if len(args) > 2 else src
    os.makedirs(dst, exist_ok=True)
    for msg in rosterdat.apply_folder(data, src, dst):
        print(msg)


def cmd_info(args):
    for s in rosterdat.load(args[0]):
        print('%-12s %-7s %4d records, key %s, layout %08x' % (s.table, rosterdat.OP_NAMES[s.op], len(s.records),
                                                              s.key_name, s.layout_crc))


def cmd_layout(args):
    t = dbf99.read(args[0])
    name = os.path.basename(args[0]).upper()
    want = layouts.TABLES.get(name)
    if want is None:
        print('%s: no known layout' % name); return
    got = t.layout()
    print('%s: %d fields, %d bytes, layout %08x (%s)' % (name, len(got), t.record_length, layouts.layout_crc(got),
                                                        'as expected' if got == list(want) else 'DIFFERS'))


def cmd_exchange(args):
    ship, patch, out = args[:3]
    t = {(s, n): dbf99.read(os.path.join(d, n + '.DBF')) for s, d in (('s', ship), ('p', patch)) for n in ('PLAYERS', 'CAREER')}
    import copy
    s0 = copy.deepcopy((t['s', 'PLAYERS'], t['s', 'CAREER']))
    print('shipped: %d free agents, %d career rows' % freeagents.exchange(t['s', 'PLAYERS'], t['s', 'CAREER'], t['p', 'PLAYERS'], t['p', 'CAREER']))
    print('patch: %d free agents, %d career rows' % freeagents.exchange(t['p', 'PLAYERS'], t['p', 'CAREER'], *s0))
    for s, name in (('s', 'shipped'), ('p', 'patch')):
        os.makedirs(os.path.join(out, name), exist_ok=True)
        for n in ('PLAYERS', 'CAREER'):
            dbf99.write(t[s, n], os.path.join(out, name, n + '.DBF'))


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ('dump', 'diff', 'apply', 'info', 'layout', 'exchange'):
        print(__doc__); sys.exit(1)
    globals()['cmd_' + sys.argv[1]](sys.argv[2:])


if __name__ == '__main__':
    main()
