#!/usr/bin/env python3
"""Find Thumb MOVW/MOVT pairs loading a constant in [LO, HI] in av-cam.bin. usage: findmovw.py LO HI"""
import struct,sys
import os
FW = os.environ.get('AVCAM_BIN', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 're', 'fw', 'av-cam.bin'))
D=open(FW,'rb').read()
BASE=0x43541000
lo,hi=int(sys.argv[1],16),int(sys.argv[2],16)
H=struct.unpack_from('<%dH'%(len(D)//2),D)
res={}
for i in range(len(H)-1):
    a,b=H[i],H[i+1]
    if (a & 0xfbf0)==0xf240 and (b & 0x8000)==0:   # T3 movw
        imm=((a&0xf)<<12)|(((a>>10)&1)<<11)|(((b>>12)&7)<<8)|(b&0xff)
        if lo<=imm<=hi: res.setdefault(imm,[]).append((BASE+i*2,(b>>8)&0xf))
for k in sorted(res): print(hex(k),len(res[k]),[(hex(a),'r%d'%r) for a,r in res[k][:10]])
