"""Reader and writer for NBA Live 99's dBase III tables (CodeBase, as the game uses them).

A table is read into a Table: the header bytes (kept as they are), the field list and the raw
records. Records are bytes; get() and put() convert one field. write() keeps the header the
game wrote and changes only the record count, so a table read and written back without changes
is byte-identical.

Values follow the game's own rules: character fields are space padded, numbers are right-aligned
text, logicals T/F, dates YYYYMMDD. An empty number field is all spaces.

Used by the developer tools (dbtool.py) and the cloud tests; the installer has its own C++ code
(src/common/rosterdb.h) that works on the same rules.
"""
import struct


class Table:
    def __init__(self, header, fields, records, tail):
        self.header = bytearray(header)    # every byte up to the first record, as read
        self.fields = fields               # list of (name, type, length, decimals, offset in record)
        self.records = records             # list of bytearray, each record_length long (byte 0 = delete flag)
        self.tail = tail                   # bytes after the last record (EA's files end with 0x1A)
        self.index = {f[0]: f for f in fields}

    @property
    def record_length(self):
        return struct.unpack_from('<H', self.header, 10)[0]

    def layout(self):
        return [(n, t, l, d) for n, t, l, d, _ in self.fields]

    def get(self, rec, name):
        n, t, l, d, o = self.index[name]
        return rec[o:o + l].decode('latin1').strip()

    def put(self, rec, name, value):
        n, t, l, d, o = self.index[name]
        rec[o:o + l] = encode_value(t, l, d, value, name)

    def blank(self):
        return bytearray(b' ' * self.record_length)

    def rows(self):
        """Records as dicts of stripped text (deleted records included, with '_deleted')."""
        out = []
        for r in self.records:
            d = {f[0]: self.get(r, f[0]) for f in self.fields}
            d['_deleted'] = r[0:1] == b'*'
            out.append(d)
        return out


def encode_value(t, l, d, value, name='?'):
    if value is None or value == '':
        s = ''
    elif t == 'N':
        if d:
            s = '%.*f' % (d, float(value))
        else:
            s = str(int(value))
        if len(s) > l:
            raise ValueError('%s=%r is wider than %d' % (name, value, l))
        return s.rjust(l).encode('latin1')
    elif t == 'L':
        s = str(value)[:1].upper()
        if s not in ('T', 'F', ' '):
            raise ValueError('%s=%r is not a logical' % (name, value))
    elif t == 'D':
        s = str(value)
        if len(s) != 8 or not s.isdigit():
            raise ValueError('%s=%r is not YYYYMMDD' % (name, value))
    else:
        s = str(value)
        if len(s.encode('latin1')) > l:
            raise ValueError('%s=%r is longer than %d' % (name, value, l))
    return s.encode('latin1').ljust(l)


def read(path):
    b = open(path, 'rb').read()
    return parse(b, path)


def parse(b, what='table'):
    if len(b) < 33 or b[0] not in (0x03, 0x30):     # dBase III; SCHOOLS.DBF is Visual FoxPro (0x30)
        raise ValueError('%s: not a dBase III or FoxPro table' % what)
    count, hlen, rlen = struct.unpack_from('<IHH', b, 4)
    fields, o, pos = [], 32, 1
    while o + 32 <= hlen and b[o] != 0x0D:
        name = b[o:o + 11].split(b'\0')[0].decode('ascii')
        fields.append((name, chr(b[o + 11]), b[o + 16], b[o + 17], pos))
        pos += b[o + 16]
        o += 32
    if pos != rlen:
        raise ValueError('%s: fields add up to %d bytes, header says %d' % (what, pos, rlen))
    end = hlen + count * rlen
    if end > len(b):
        raise ValueError('%s: %d records do not fit in %d bytes' % (what, count, len(b)))
    recs = [bytearray(b[hlen + i * rlen:hlen + (i + 1) * rlen]) for i in range(count)]
    return Table(b[:hlen], fields, recs, b[end:])


def serialise(t):
    h = bytearray(t.header)
    struct.pack_into('<I', h, 4, len(t.records))
    return bytes(h) + b''.join(bytes(r) for r in t.records) + (t.tail if t.tail else b'')


def write(t, path):
    with open(path, 'wb') as f:
        f.write(serialise(t))
