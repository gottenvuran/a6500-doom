#!/usr/bin/env python3
"""Parse Sony ulogio text records from a RAM dump. Record = 7 x u32 header (len, type, ts, 0, flags, vfc, task) + text.
usage: ulog.py after.bin [before.bin]  -> prints records new in after (sorted by timestamp)"""
import sys, struct, re
def recs(buf):
    out = {}
    for m in re.finditer(rb'[\x20-\x7e][\x09\x0a\x20-\x7e]{5,}', buf):
        p = m.start()
        if p < 28: continue
        L, typ, ts, z, flags, vfc, task = struct.unpack_from('<7I', buf, p - 28)
        if z != 0 or not (4 <= L <= 600) or typ > 0xffff: continue
        text = buf[p:p + L].split(b'\0')[0].decode('ascii', 'replace').rstrip()
        out[p] = (ts, vfc, task, typ, text)
    return out
a = recs(open(sys.argv[1], 'rb').read())
b = recs(open(sys.argv[2], 'rb').read()) if len(sys.argv) > 2 else {}
new = [v for k, v in a.items() if b.get(k) != v]
for ts, vfc, task, typ, text in sorted(new):
    print(f'{ts:08x} vfc={vfc:06x} t={task:04x} {text}')
