#!/usr/bin/env python3
"""Disassemble av-cam.bin (ARM, base 0x43541000) with literal-pool string resolution.
usage: avdis.py ADDR [BEFORE_BYTES] [AFTER_BYTES]"""
import sys, struct, re
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM, CS_MODE_THUMB
BASE = 0x43541000
import os
FW = os.environ.get('AVCAM_BIN', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 're', 'fw', 'av-cam.bin'))
D = open(FW, 'rb').read()

def word(a):
    o = a - BASE
    return struct.unpack_from('<I', D, o)[0] if 0 <= o <= len(D) - 4 else None

def cstr(a):
    o = a - BASE
    if not (0 <= o < len(D)): return None
    e = D.find(b'\0', o, o + 200)
    s = D[o:e]
    if len(s) >= 4 and all(32 <= c < 127 or c in (9, 10) for c in s):
        return s.decode()
    return None

def dis(start, end, thumb=True):
    md = Cs(CS_ARCH_ARM, CS_MODE_THUMB if thumb else CS_MODE_ARM)
    out = []
    for ins in md.disasm(D[start - BASE:end - BASE], start):
        note = ''
        m = re.search(r'\[pc, #(-?0x[0-9a-f]+|-?\d+)\]', ins.op_str)
        if ins.mnemonic.startswith('ldr') and m:
            la = ((ins.address + 4) & ~3 if thumb else ins.address + 8) + int(m.group(1), 0)
            v = word(la)
            if v is not None:
                s = cstr(v)
                note = f'  ; ={v:#x}' + (f' "{s}"' if s else '')
        out.append(f'{ins.address:#x}: {ins.mnemonic:8} {ins.op_str}{note}')
    return out

if __name__ == '__main__':
    a = int(sys.argv[1], 16)
    b = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x80
    f = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x80
    print('\n'.join(dis(a - b, a + f, '-a' not in sys.argv)))
