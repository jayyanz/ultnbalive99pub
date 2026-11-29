"""Our roster data files (NBA99ADD v1): writer, reader and the Python reference applier.

A data file holds only our own values (public facts, our choices); it is applied to the user's
own tables on the user's machine by the installer (src/common/rosterdb.h does the same in C++).

File layout (little endian):
  header, 32 bytes: "NBA99ADD", u32 version (1), u32 section count, u32 CRC-32 of every byte
                    after the header, 12 bytes zero
  per section, a 32-byte header: table name (16 bytes, zero padded, e.g. "PLAYERS.DBF"),
                    u32 layout CRC (layouts.layout_crc), u16 record length, u16 key offset,
                    u8 key length, u8 operation, u16 zero, u32 record count
                    then for MODIFY a record-length byte mask (0xFF = our byte)
                    then the records (record length each, byte 0 the delete flag, a space)
Operations, each safe to repeat:
  APPEND   add the records; skipped if all their keys are there already, refused if only some are
  MODIFY   for each record, copy the masked bytes into every live record with the same key
  REPLACE  remove every record with one of our keys, then add ours
Records are built from blanks: bytes outside a MODIFY mask are spaces and are never written.
"""
import os, shutil, struct, zlib

import dbf99
import layouts

MAGIC = b'NBA99ADD'
VERSION = 1
OP_APPEND, OP_MODIFY, OP_REPLACE = 0, 1, 2
OP_NAMES = {OP_APPEND: 'APPEND', OP_MODIFY: 'MODIFY', OP_REPLACE: 'REPLACE'}


class Section:
    def __init__(self, table, op, key_name, records, mask=None, layout=None):
        self.table = table.upper()
        self.op = op
        self.key_name = key_name
        self.records = [bytes(r) for r in records]
        self.mask = bytes(mask) if mask is not None else None
        fields = layout if layout is not None else layouts.TABLES[self.table]
        self.layout_crc = layouts.layout_crc(fields)
        self.reclen = layouts.record_length(fields)
        off = 1
        for n, t, l, d in fields:
            if n == key_name:
                self.key_off, self.key_len = off, l
                break
            off += l
        else:
            raise ValueError('no key field %s in %s' % (key_name, table))
        for r in self.records:
            if len(r) != self.reclen:
                raise ValueError('%s: record of %d bytes, expected %d' % (table, len(r), self.reclen))
        if op == OP_MODIFY and (self.mask is None or len(self.mask) != self.reclen):
            raise ValueError('%s: MODIFY needs a %d-byte mask' % (table, self.reclen))

    def key(self, rec):
        return bytes(rec[self.key_off:self.key_off + self.key_len])


def mask_for(table, names):
    """Byte mask covering the named fields of a table."""
    t = layouts.TABLES[table.upper()]
    m = bytearray(layouts.record_length(t)); off = 1
    for n, ty, l, d in t:
        if n in names:
            m[off:off + l] = b'\xff' * l
        off += l
    missing = set(names) - {f[0] for f in t}
    if missing:
        raise ValueError('not in %s: %s' % (table, sorted(missing)))
    return bytes(m)


def blank_record(table):
    return bytearray(b' ' * layouts.record_length(layouts.TABLES[table.upper()]))


def put(table, rec, name, value):
    off = 1
    for n, t, l, d in layouts.TABLES[table.upper()]:
        if n == name:
            rec[off:off + l] = dbf99.encode_value(t, l, d, value, name)
            return
        off += l
    raise KeyError(name)


def save(sections, path):
    body = bytearray()
    for s in sections:
        name = s.table.encode('ascii')
        if len(name) > 16:
            raise ValueError(s.table)
        body += name.ljust(16, b'\0')
        body += struct.pack('<IHHBBHI', s.layout_crc, s.reclen, s.key_off, s.key_len, s.op, 0, len(s.records))
        if s.op == OP_MODIFY:
            body += s.mask
        for r in s.records:
            body += r
    head = MAGIC + struct.pack('<III', VERSION, len(sections), zlib.crc32(bytes(body)) & 0xFFFFFFFF) + b'\0' * 12
    with open(path, 'wb') as f:
        f.write(head + body)


class LoadedSection:
    pass


def load(path):
    b = open(path, 'rb').read()
    if len(b) < 32 or b[:8] != MAGIC:
        raise ValueError('%s: not a roster data file' % path)
    ver, nsec, crc = struct.unpack_from('<III', b, 8)
    if ver != VERSION:
        raise ValueError('%s: version %d not supported' % (path, ver))
    if zlib.crc32(b[32:]) & 0xFFFFFFFF != crc:
        raise ValueError('%s: damaged (CRC)' % path)
    o, out = 32, []
    for i in range(nsec):
        s = LoadedSection()
        s.table = b[o:o + 16].split(b'\0')[0].decode('ascii')
        s.layout_crc, s.reclen, s.key_off, s.key_len, s.op, _, n = struct.unpack_from('<IHHBBHI', b, o + 16)
        o += 32
        s.mask = None
        if s.op == OP_MODIFY:
            s.mask = b[o:o + s.reclen]; o += s.reclen
        s.records = [b[o + k * s.reclen:o + (k + 1) * s.reclen] for k in range(n)]
        o += n * s.reclen
        s.key = (lambda r, s=s: bytes(r[s.key_off:s.key_off + s.key_len]))
        s.key_name = '@%d+%d' % (s.key_off, s.key_len)
        out.append(s)
    if o != len(b):
        raise ValueError('%s: %d bytes left over' % (path, len(b) - o))
    return out


def apply_section(t, s):
    """Apply one section to a dbf99.Table in place. Returns (changed, message)."""
    if t.record_length != s.reclen or layouts.layout_crc(t.layout()) != s.layout_crc:
        return False, 'layout differs from the one the data was built for; not changed'
    live = [r for r in t.records if r[0:1] != b'*']
    ours = {s.key(r) for r in s.records}
    if s.op == OP_APPEND:
        present = {s.key(r) for r in live} & ours
        if len(present) == len(ours):
            return False, 'already has these %d records' % len(s.records)
        if present:
            return False, 'already has %d of our %d keys; not changed' % (len(present), len(ours))
        t.records.extend(bytearray(r) for r in s.records)
        return True, 'appended %d records (now %d)' % (len(s.records), len(t.records))
    if s.op == OP_MODIFY:
        changed = 0; missing = 0
        for src in s.records:
            k = s.key(src); hit = False
            for r in live:
                if s.key(r) == k:
                    hit = True
                    new = bytearray(r)
                    for i, m in enumerate(s.mask):
                        if m:
                            new[i] = src[i]
                    if new != r:
                        r[:] = new; changed += 1
            if not hit:
                missing += 1
        msg = 'modified %d records' % changed + (', %d keys not found' % missing if missing else '')
        return changed > 0, msg if changed else 'already has our changes' + (' (%d keys not found)' % missing if missing else '')
    if s.op == OP_REPLACE:
        mine = [r for r in t.records if s.key(r) in ours]
        if len(mine) == len(s.records) and all(bytes(a) == b for a, b in zip(mine, s.records)) \
                and all(r[0:1] != b'*' for r in mine):
            return False, 'already has our %d rows' % len(s.records)
        t.records = [r for r in t.records if s.key(r) not in ours] + [bytearray(r) for r in s.records]
        return True, 'replaced %d rows with %d (now %d)' % (len(mine), len(s.records), len(t.records))
    return False, 'unknown operation %d' % s.op


def apply_folder(sections, src, dst):
    """Apply every section to the tables in src, writing dst; drops the changed tables' indexes."""
    msgs = []
    if os.path.abspath(src) != os.path.abspath(dst):
        for f in os.listdir(src):
            if os.path.isfile(os.path.join(src, f)):
                shutil.copyfile(os.path.join(src, f), os.path.join(dst, f))
    names = {f.upper(): f for f in os.listdir(dst)}
    for tname in sorted({s.table for s in sections}):
        if tname not in names:
            msgs.append('%s: not in %s, skipped' % (tname, dst)); continue
        path = os.path.join(dst, names[tname])
        t = dbf99.read(path); any_change = False
        for s in [x for x in sections if x.table == tname]:
            ch, m = apply_section(t, s)
            msgs.append('%s %s: %s' % (tname, OP_NAMES.get(s.op, '?'), m))
            any_change |= ch
        if any_change:
            dbf99.write(t, path)
            stem = tname[:-4]
            for idx in (stem + '1.CDX', stem + '2.CDX', stem + '.CDX'):
                if idx in names:
                    os.remove(os.path.join(dst, names[idx])); msgs.append('removed %s (the game rebuilds it)' % idx)
    return msgs
