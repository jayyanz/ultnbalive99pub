"""0.7.0 probe A5: where EA's THRASH driver names its settings.

Searches a 3rash\\voodooa.dll for the strings zbuffer, textures_ad, nba99.ini and details (any
case, as 8-bit text and as UTF-16) and prints, for each hit, the file offset, the section and
virtual address it maps to, and the text around it. Reads the user's own file and writes nothing;
the output stays on the user's machine (it is EA's text: do not commit it).

    python -I voodooa_strings.py "C:\\Games\\NBA Live 99\\3rash\\voodooa.dll"
    python -I voodooa_strings.py voodooa.dll more words to look for
"""
import struct
import sys

WORDS = ['zbuffer', 'textures_ad', 'nba99.ini', 'details']


def sections(d):
    """(name, virtual address, raw size, raw offset) per section, and the image base; empty if not a PE file"""
    try:
        if d[:2] != b'MZ':
            return [], 0
        pe = struct.unpack_from('<I', d, 0x3C)[0]
        if d[pe:pe + 4] != b'PE\0\0':
            return [], 0
        ns = struct.unpack_from('<H', d, pe + 6)[0]
        so = struct.unpack_from('<H', d, pe + 20)[0]
        base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
        out = []
        for i in range(ns):
            n, vs, va, rs, ra = struct.unpack_from('<8sIIII', d, pe + 24 + so + 40 * i)
            out.append((n.rstrip(b'\0').decode('latin-1'), va, rs, ra))
        return out, base
    except struct.error:
        return [], 0


def where(off, secs, base):
    for n, va, rs, ra in secs:
        if ra <= off < ra + rs:
            return '%-8s VA 0x%08X' % (n, base + va + off - ra)
    return 'header/none'


def context(d, off, n, wide):
    """the printable text around a hit (the whole string it is in), at most 80 characters"""
    step = 2 if wide else 1
    ok = lambda c: 32 <= c < 127
    a = off
    while a - step >= 0 and ok(d[a - step]) and (not wide or d[a - step + 1] == 0) and off - a < 80 * step:
        a -= step
    b = off + n
    while b + step <= len(d) and ok(d[b]) and (not wide or d[b + 1] == 0) and b - a < 80 * step:
        b += step
    raw = d[a:b]
    return raw.decode('utf-16-le' if wide else 'latin-1', 'replace')


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    path = sys.argv[1]
    words = WORDS + sys.argv[2:]
    d = open(path, 'rb').read()
    secs, base = sections(d)
    print('%s: %d bytes, %s' % (path, len(d), 'PE image base 0x%08X, %d sections' % (base, len(secs)) if secs else 'not a PE file'))
    low = d.lower()
    total = 0
    for w in words:
        for wide in (False, True):
            pat = w.lower().encode('utf-16-le' if wide else 'latin-1')
            i = low.find(pat)
            hits = 0
            while i >= 0:
                hits += 1
                print('  %-12s %s file 0x%08X  %s  "%s"' % (w, 'utf16' if wide else 'text ', i, where(i, secs, base),
                                                       context(d, i, len(pat), wide)))
                i = low.find(pat, i + 1)
            if not wide or hits:
                print('  %-12s %s %d hit(s)' % (w, 'utf16' if wide else 'text ', hits))
            total += hits
    print('%d hit(s) in all' % total)
    return 0


if __name__ == '__main__':
    sys.exit(main())
