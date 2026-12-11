#!/usr/bin/env python3
"""Find code referencing a string in av-cam.bin via Thumb 'ldr rX,[pc,#i]; ... add rX,pc' (PIC) or absolute literal.
usage: strxref.py 'substring'"""
import sys, struct
import os
FW = os.environ.get('AVCAM_BIN', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 're', 'fw', 'av-cam.bin'))
D = open(FW, 'rb').read()
BASE = 0x43541000
needle = sys.argv[1].encode()
targets = []
p = 0
while True:
    p = D.find(needle, p)
    if p < 0: break
    s = D.rfind(b'\0', 0, p) + 1
    targets.append(BASE + s); p += 1
targets = set(targets)
print('string at', [hex(t) for t in targets])
H = struct.unpack_from('<%dH' % (len(D) // 2), D)
for i, h in enumerate(H):
    if (h & 0xf800) == 0x4800:            # ldr rd,[pc,#imm8*4]
        rd = (h >> 8) & 7
        pc = (BASE + i * 2 + 4) & ~3
        la = pc + (h & 0xff) * 4
        o = la - BASE
        if o + 4 > len(D): continue
        v = struct.unpack_from('<I', D, o)[0]
        if v in targets:
            print('abs ref at', hex(BASE + i * 2))
        for j in range(1, 8):
            if i + j >= len(H): break
            if H[i + j] == 0x4478 | rd:    # add rd, pc
                t = (BASE + (i + j) * 2 + 4 + v) & 0xffffffff
                if t in targets: print('pic ref at', hex(BASE + i * 2))
                break
