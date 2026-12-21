#!/usr/bin/env python3
# From match_functions.py's EXACT pairs: the addresses each pair of functions builds with
# lui + addiu/ori/load/store, side by side, giving the US -> PAL map of data addresses and
# jal targets. Usage: match_data.py us.z64 pal.z64 map.txt out.json
import sys,struct,collections
us=open(sys.argv[1],'rb').read(); pal=open(sys.argv[2],'rb').read()
rows=[l.split() for l in open(sys.argv[3])]
def usrom(v): return 0x1000+v-0x200400 if v<0x00400000 else 0x164000+v-0x400000
MEMOPS={0x20,0x21,0x23,0x24,0x25,0x27,0x28,0x29,0x2B,0x31,0x35,0x37,0x39,0x3D,0x3F,0x22,0x26,0x2A,0x2E}
def addrs(d,start,n):
    ws=struct.unpack('>%dI'%n,d[start:start+4*n]); hi={}; out=[]
    for i,w in enumerate(ws):
        op=w>>26; rs=(w>>21)&31; rt=(w>>16)&31; rd=(w>>11)&31; imm=w&0xFFFF
        if op==0x0F: hi[rt]=imm<<16; continue
        if op in (2,3): out.append((i,('J',(w&0x3FFFFFF)<<2))); continue
        if (op in (9,0x0D) or op in MEMOPS) and rs in hi:
            v=(hi[rs]+(imm if op==0x0D else (imm-0x10000 if imm&0x8000 else imm)))&0xFFFFFFFF
            out.append((i,v))
            if op in (9,0x0D): hi[rt]=v; continue
        if op==0: hi.pop(rd,None)
        elif op not in (0x2B,0x29,0x28,0x39,0x3D,0x3F,0x2A,0x2E,4,5,1,6,7,0x14,0x15,0x16,0x17): hi.pop(rt,None)
    return out
pairs=collections.Counter()
for r in rows:
    if r[3]!='EXACT': continue
    v=int(r[0],16); n=int(r[1],16)//4; p=int(r[4],16)
    a=addrs(us,usrom(v),n); b=addrs(pal,p,n)
    for (i,x),(j,y) in zip(a,b):
        if i==j: pairs[(x,y)]+=1
data=collections.defaultdict(collections.Counter); jt=collections.defaultdict(collections.Counter)
for (x,y),c in pairs.items():
    if isinstance(x,tuple): jt[x[1]][y[1]]+=c
    else: data[x][y]+=c
# delta runs for data
d=sorted((x,max(data[x],key=data[x].get)) for x in data)
runs=[]
for x,y in d:
    dl=y-x
    if runs and runs[-1][2]==dl: runs[-1][1]=x; runs[-1][3]+=1
    else: runs.append([x,x,dl,1])
print(len(d),"data addresses,",len(runs),"runs")
for r in runs:
    if r[3]>=8: print("%08X-%08X %+X n=%d"%(r[0],r[1],r[2],r[3]))
import json
json.dump({"data":{"%08X"%x:"%08X"%y for x,y in d},"jal":{"%08X"%x:"%08X"%max(jt[x],key=jt[x].get) for x in jt}},open(sys.argv[4],'w'))
