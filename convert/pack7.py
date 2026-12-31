"""Data for disc 7: every arcade picture, packed one by one; tiles; the ROM tables.
Usage: python3 pack7.py <rom dir> <track-data dir> <out dir>"""
import sys;exec(open('conv.py').read().replace("__name__=='__main__'","0"))
from multiprocessing import Pool
from lz2 import *
O=sys.argv[3];R0=sys.argv[1]
def packed(a):return ((a[:,0::2]<<4)|a[:,1::2]).astype(np.uint8).tobytes()
def cost(ps):return sum(w*h+160 for _,_,_,w,h in ps)
def trim(c,x,y):
    if not c.any():return []
    x0,y0,x1,y1=bbox(c);c=c[y0:y1,x0:x1];w=(x1-x0+7)//8*8
    return [(np.pad(c,((0,0),(0,w-c.shape[1]))),x+x0,y+y0,w,y1-y0)]
def split(a,x=0,y=0,d=0):
    """cut where it saves drawing: empty corners cost time on the console"""
    p=trim(a,x,y)
    if not p:return p
    c,x,y,w,h=p[0]
    if h>255:return split(c[:h//2],x,y,d)+split(c[h//2:],x,y+h//2,d)
    best=p;bc=cost(p)
    if d<3 and (w*h>=512):
        hs=[q for q in range(8,h,8)]
        for q in hs[::max(1,len(hs)//8)]:
            r=trim(c[:q],x,y)+trim(c[q:],x,y+q)
            if cost(r)<bc*.93:best=r;bc=cost(r)
        for q in range(8,w,8)[::max(1,w//64)]:
            r=trim(c[:,:q],x,y)+trim(c[:,q:],x+q,y)
            if cost(r)<bc*.93:best=r;bc=cost(r)
        if best is not p:
            o=[]
            for c,x,y,w,h in best:o+=split(c,x,y,d+1)
            return o
    return best
def one(q):
    try:a=clean(q)
    except Exception:return rec(q)[1]*8,rec(q)[2],[],b'',b''
    if a.shape[0]&0:pass
    ps=split(a);raw=bytearray();pl=[]
    for c,x,y,w,h in ps:
        while len(raw)&7:raw.append(0)
        pl.append((len(raw)>>3,x,y,w//8,h));raw+=packed(c)
    raw=bytes(raw);z=lz2(raw) if raw else b'';assert not raw or unlz2(z)==raw
    return a.shape[1],a.shape[0],pl,raw,z
def tiles(k):
    pp=[np.fromfile(os.path.join(R0,n),dtype=np.uint8) for n in('epr-12429.154','epr-12430.153','epr-12431.152')]
    b=[np.unpackbits(p[k*8192:k*8192+8192]).astype(np.uint8) for p in pp];v=(b[0]|b[1]<<1|b[2]<<2)
    d=((v[0::2]<<4)|v[1::2]).astype(np.uint8).tobytes();z=lz2(d);assert unlz2(z)==d;return z
if __name__=='__main__':
    recs=list(range(0x40E,0x2B5C,6))
    with Pool() as p:
        T_=p.map_async(tiles,range(8),chunksize=1);r=p.map(one,recs,chunksize=8);T_=T_.get()
    import pickle;pickle.dump((r,T_),open('/tmp/pack7.pkl','wb'))
    slabs=set()
    for c in csv.DictReader(open(os.path.join(T,'clusters.csv'))):
        if c['side_offset_x4']=='0' and c['height']=='-120' and c['type']!='12':
            q=int(c['sprite_or_table'],16);slabs|={q+6*k for k in range(5)}
    art=bytearray();tab=bytearray();pt=bytearray();np_=0;seen={};big=0
    for q,(fw,fh,pl,raw,z) in zip(recs,r):
        if z in seen:at=seen[z]
        else:at=seen[z]=len(art);art+=z
        tab+=struct.pack('>IHHHHBB',at,len(raw),np_,fw,fh,len(pl),q in slabs)+b'\0\0';big=max(big,len(raw))
        for o,x,y,w,h in pl:pt+=struct.pack('>HHHBB',o,x,y,w,h);np_+=1
    print('art KB',len(art)/1024,'raw KB',sum(len(x[3]) for x in r)/1024,'pieces',np_,'largest',big,'tiles KB',sum(map(len,T_))/1024,'slab pictures',len(slabs))
    mr=open(R0+'/m.raw','rb').read();sr=open(R0+'/s.raw','rb').read()
    B=bytearray();D={'NREC':len(recs),'MAXRAW':big}
    def put(n,b):
        global B
        while len(B)&2047:B.append(0)
        D[n+'_AT']=len(B)//2048;D[n+'_LEN']=len(b);B+=b
    put('ART',bytes(art))
    put('MROM0',mr[:0x1B800]);put('MROM1',mr[0x30000:0x3F000]);put('SROM0',sr[:0xE800]);put('SROM1',sr[0x20000:0x3A000])
    tb=b''
    for i,z in enumerate(T_):tb+=struct.pack('>I',len(z))+z+bytes(-len(z)%4)
    put('TILE',tb)
    while len(B)&2047:B.append(0)
    D['DATA_SECTORS']=len(B)//2048
    os.makedirs(O,exist_ok=True);open(O+'/DATA.BIN','wb').write(B)
    sec={'rec':bytes(tab),'pie':bytes(pt)};s='\t.section .rodata\n'
    for k,v in sec.items():
        open(f'{O}/{k}.bin','wb').write(v);s+=f'\t.align 2\n\t.global _d_{k}\n_d_{k}:\t.incbin "drive7/data/{k}.bin"\n'
    open(O+'/data.s','w').write(s);open(O+'/data.h','w').write(''.join(f'#define {k} {v}\n' for k,v in D.items()))
    print(D,{k:len(v) for k,v in sec.items()},'data KB',len(B)/1024)
