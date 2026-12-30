"""Count the 68000 instructions reachable from each object routine. Figures only, and a lower bound.

Usage: uv run --no-project --with capstone --python 3.12 python tools/codesize.py
Follows branches, local calls and tables of bra.w. Does not follow other jump tables or objects that an object creates.
"""
import collections
import re
import struct

import capstone

from contents import NAMES, RING, ROUTINES, at, objects, stages

rom=open('local/ju.32x','rb').read()
md=capstone.Cs(capstone.CS_ARCH_M68K,capstone.CS_MODE_BIG_ENDIAN|capstone.CS_MODE_M68K_000)
L=lambda a:struct.unpack_from('>I',rom,at(a))[0]
SHARED=0x892000   # calls below this go to shared helpers
def walk(start):
    seen={}; todo=[start]; calls=set(); tables=0
    while todo:
        a=todo.pop()
        while a not in seen and 0x880000<=a<0x900000:
            i=next(md.disasm(rom[at(a):at(a)+10],a,1),None)
            if i is None: break
            seen[a]=i.size; m=i.mnemonic.split('.')[0]; o=i.op_str
            t=re.search(r'\$([0-9a-f]+)(\.l)?$',o)
            if m in('bsr','jsr') and t:
                x=int(t[1],16)
                if x>=0x880000: (todo.append(x) if m=='bsr' or x>=SHARED and abs(x-start)<0x1800 else calls.add(x))
            elif m=='jmp' or m=='jsr':
                if 'pc' in o:   # table of bra.w entries, or of word offsets
                    b=int(re.search(r'\$([0-9a-f]+)\(pc',o)[1],16); n=0
                    while struct.unpack_from('>H',rom,at(b))[0]==0x6000 and n<64: todo.append(b); b+=4; n+=1
                    if n==0: tables+=1
            elif m[0]=='b' and m not in('btst','bset','bclr','bchg') or m.startswith('db'):
                if t: todo.append(int(t[1],16))
            if m in('rts','rte','jmp','bra'): 
                if m=='jmp' and t and int(t[1],16)>=0x880000: calls.add(int(t[1],16))
                break
            a+=i.size
    return seen,calls,tables
zones=collections.defaultdict(set)
for z,a,l in stages(rom):
    for p in l:
        for o in objects(rom,p):
            if o[2]!=RING: zones[o[2]].add(z)
allc={}; helpers=collections.Counter(); size={}; unk=0
for k in zones:
    s,c,t=walk(L(ROUTINES+k)); size[k]=s; allc.update(s); helpers.update(c); unk+=t
print('all placed kinds:',len(allc),'instructions',sum(allc.values()),'bytes; unresolved jump tables',unk,'; helpers called',len(helpers))
for z in range(8):
    own={}; 
    for k in zones:
        if zones[k]=={z}: own.update(size[k])
    print(z,NAMES[z],'kinds of its own',sum(v=={z} for v in zones.values()),'instructions',len(own))
sh={}
for k in zones:
    if len(zones[k])>1: sh.update(size[k])
print('shared by zones: kinds',sum(len(v)>1 for v in zones.values()),'instructions',len(sh))
sz=sorted((len(size[k]),hex(k)) for k in zones); print('smallest',sz[:8],'largest',sz[-10:])
b,c,t=walk(0x8acbf6); print('kind 58 of list 2:',len(b),'instructions',sum(b.values()),'bytes',t)
