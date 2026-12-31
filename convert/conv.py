#!/usr/bin/env python3
"""Convert the qualifying circuit and the art it uses into Saturn data for the drive disc.
Usage: python3 -I conv.py <unpacked smgp ROM folder> <track-data folder> <out dir> [preview]"""
import csv,struct,sys,os,math
import numpy as np
R,T,O=sys.argv[1:4]
rd=lambda n:np.fromfile(os.path.join(R,n),dtype=np.uint8)
il=lambda *n:np.stack([rd(x) for x in n],1).reshape(-1)
main=il('epr-12563b.58','epr-12564b.63').tobytes();sub=il('epr-12576a.20','epr-12577a.29').tobytes()
spr=np.concatenate([il('mpr-12425.90','mpr-12426.94','mpr-12427.98','mpr-12428.102'),il('mpr-12421.91','mpr-12422.95','mpr-12423.99','mpr-12424.103'),il('mpr-12417.92','mpr-12418.96','mpr-12419.100','mpr-12420.104'),il('epr-12609.93','epr-12610.97','epr-12611.101','epr-12612.105')])
words=spr.view('<u4');pix=np.stack([(words>>(28-4*i))&15 for i in range(8)],1).astype(np.uint8)
u=lambda r,x:struct.unpack_from('>H',r,x)[0]
def rec(q):
    a,b=u(main,q),u(main,q+2);t=(q+4+u(main,q+4))&0x3ffff
    return (a>>9)*65536+b,u(main,t)>>8,u(main,t+2)>>6
def clean(q):
    o,p,h=rec(q);a=pix[o:o+p*h].reshape(h,p*8).copy();e=a.reshape(h,p,8)[:,:,6]==15
    f=np.where(e.any(1),e.argmax(1),p)
    for y in range(h):a[y,(f[y]+1)*8:]=0
    a[a==15]=0;return a
def bbox(a):
    y=np.nonzero(a.any(1))[0];x=np.nonzero(a.any(0))[0]
    return (0,0,1,1) if len(y)==0 else (int(x[0]),int(y[0]),int(x[-1])+1,int(y[-1])+1)
cl={}
for c in csv.DictReader(open(os.path.join(T,'clusters.csv'))):cl.setdefault(c['cluster'],[]).append(c)
seg=list(csv.DictReader(open(os.path.join(T,'circuit_short.csv'))));N=len(seg)
# --- art store ---------------------------------------------------------------
blob=bytearray();pieces=[];levels=[];sprites=[];sidx={};cache={}
def store(a):
    """a: h x w indices, w a multiple of 8. Returns address/8."""
    b=((a[:,0::2]<<4)|a[:,1::2]).astype(np.uint8).tobytes()
    if b in cache:return cache[b]
    while len(blob)&7:blob.append(0)
    r=len(blob)>>3;blob.extend(b);cache[b]=r;return r
def cut(a,cw):
    """split into columns, each trimmed on its own"""
    st=len(pieces);h,w=a.shape
    for x in range(0,w,cw):
        c=a[:,x:x+cw]
        if not c.any():continue
        x0,y0,x1,y1=bbox(c);c=c[y0:y1,x0:x1];cwid=(x1-x0+7)//8*8
        c=np.pad(c,((0,0),(0,cwid-c.shape[1])))
        pieces.append((c,x+x0,y0,cwid,y1-y0))
    return st,len(pieces)-st
def sprite(q,n=5,slab=0):
    if (q,slab) in sidx:return sidx[q,slab]
    fw=rec(q)[1]*8;fh=rec(q)[2];ls=len(levels)
    for k in range(n):
        a=clean(q+6*k);b=bbox(a)
        if k==0:b0=b
        a=a[b[1]:b[3],b[0]:b[2]];levels.append((b[2]-b[0],b[3]-b[1])+cut(a,64))
    if 0:
        a=clean(q);a=a[b0[1]:b0[3],b0[0]:b0[2]];levels.append((b0[2]-b0[0],b0[3]-b0[1])+cut(a,16))
    sidx[q,slab]=len(sprites);sprites.append((fw,fh)+b0+(ls,));return sidx[q,slab]
# --- track -------------------------------------------------------------------
X=[int(q['x_right']) for q in seg];Z=[int(q['z_forward']) for q in seg];Y=[int(q['y_down']) for q in seg];H=[int(q['heading']) for q in seg]
pals={};defs={};objs=[];views=[];vidx={}
def pal(p):return pals.setdefault(p,len(pals)+1)
for i,s in enumerate(seg):
    for c in cl.get(s['cluster'],[]):
        at=int(c['attributes'],16);r=int(c['sprite_or_table'],16);off=int(c['side_offset_x4'])/4;m=s['mirrored']=='1';v=c['type']=='12'
        if m:
            off=-off
            if not v:at^=0x400
        slab=c['side_offset_x4']=='0' and c['height']=='-120'
        if v:
            if r not in vidx:
                vidx[r]=len(views);views.append([sprite(u(sub,r+2*k)) for k in range(32)])
            a=vidx[r]
        else:a=sprite(r,5,slab)
        d=(int(c['size_shift'])+1,int(v),pal(at&255),(at>>10&1)|(at>>11&1)<<1|(at>>13&1)<<2|slab<<3,a)
        g=H[i]*math.pi/512
        objs.append((round(X[i]+off*math.cos(g)),round(Z[i]-off*math.sin(g)),Y[i]-int(c['height']),i,defs.setdefault(d,len(defs)),H[i]))
PCAR=pal(0);PWHEEL=pal(0x77);PHAND=pal(0x68);PWING=pal(0x78)
cars=[sprite(0x10E0+30*k) for k in range(8)]
# --- palettes ----------------------------------------------------------------
P=[[u(main,0x49be+28*p+2*i) for i in range(14)] for p in range(0xef)]
a=0x79e6+u(main,0x79e6);n=u(main,a)+1;a+=2
for k in range(n):
    s,d,c,m=[u(main,a+2*j) for j in range(4)];a+=8
    if m==4 and d<0x2000:
        for q in range(c+1):
            if d//32+q<len(P):P[d//32+q]=[u(main,s+28*q+2*i) for i in range(14)]
def rgb(v):return ((v&15)<<1|v>>12&1,(v>>4&15)<<1|v>>13&1,(v>>8&15)<<1|v>>14&1)
if __name__=='__main__':
    for n_,(c,x,y,w,h) in enumerate(pieces):pass
    order=sorted(range(len(pieces)),key=lambda i:-pieces[i][0].size);src={}
    for i in order:src[i]=store(pieces[i][0])
    print('objects',len(objs),'defs',len(defs),'views',len(views),'sprites',len(sprites),'pieces',len(pieces),'palettes',len(pals),'art KB',len(blob)/1024)
    print('x',min(X),max(X),'z',min(Z),max(Z),'y',min(Y),max(Y),'objy',min(o[2] for o in objs),max(o[2] for o in objs),'max per seg',max(np.bincount([o[3] for o in objs])))
    near=[sum(1 for o in objs if (o[3]-p)%N<340) for p in range(0,N,16)];print('objects in 340 segs: median',sorted(near)[len(near)//2],'max',max(near))
