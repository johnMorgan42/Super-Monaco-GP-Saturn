"""Translate the arcade's Z80 sound program to C: python3 z80c.py snd.c. The C keeps the Z80's memory map in M[] and returns each time the original would wait for the next packet."""
from walk import *
import sys
I=walk();A=sorted(I);T=set();out=[]
R8=set('abcdehl');P={'hl':'h,l','de':'d,e','bc':'b,c'}
def rp(r):
    return {'hl':'HL','de':'DE','bc':'BC','ix':'ix','iy':'iy','sp':'sp'}[r]
def srp(r,v):
    if r in P:x,y=P[r].split(',');return f'{{u16 q={v};{x}=q>>8;{y}=q;}}'
    return f'{rp(r)}={v};'
def ea(o):
    x=o[1:-1].replace(' ','')
    if x in('hl','de','bc'):return rp(x)
    if x[:2] in('ix','iy'):return f'(u16)({x[:2]}{x[2:] if len(x)>2 else ""})'
    return str(num(x))
def g(o):
    if o in R8:return o
    if o[0]=='(':return f'M[{ea(o)}]'
    return str(num(o))
cond={'z':'!z','nz':'z','c':'cy','nc':'!cy','m':'(s&128)','p':'!(s&128)'}
def tgt(a,x):
    x=x.strip();return a+int(x.replace('$','').replace(' ','') or '0') if x[0]=='$' else num(x)
def alu(op,v,sub=0):
    if op=='add':return f'{{u8 v={v};u16 q=a+v;a=q;cy=q>>8;z=s=a;}}'
    if op in('sub','cp'):return f'{{u8 v={v};cy=a<v;z=s=(u8)(a-v);{"" if op=="cp" else "a=z;"}}}'
    return f'a{ {"and":"&","or":"|","xor":"^"}[op]}={v};z=s=a;cy=0;'
def rmw(o,f):
    return f'{{u8 v={g(o)};{f}{g(o)}=v;}}'
def tr(a,t,n):
    op,_,r=t.partition(' ');o=[x.strip() for x in r.split(',')] if r else []
    nx=a+n
    if op=='nop' or op in('di','im','ei'):return ';'
    if op=='ld':
        d,s_=o
        if t=='ld a, r':return 'a=RND;'
        if d in('hl','de','bc','ix','iy','sp'):
            if s_[0]=='(':return srp(d,f'(M[{ea(s_)}]|M[{ea(s_)}+1]<<8)')
            return srp(d,rp(s_) if s_ in('hl','ix','iy') else str(num(s_)))
        if s_=='hl':return f'M[{ea(d)}]=l;M[{ea(d)}+1]=h;'
        if d==s_:return ';'
        x=f'{g(d)}={g(s_)};'
        if a==0xF7D:x+='key[iy>>3&15]=1;'
        return x
    if op in('add','sub','cp','and','or','xor'):
        if op=='add' and o[0] in('hl','ix','iy'):return f'{{u32 w=(u32){rp(o[0])}+{rp(o[1])};cy=w>>16&1;{srp(o[0],"(u16)w")}}}'
        if t=='xor a':return 'a=z=s=0;cy=0;'
        return alu(op,g(o[-1]))
    if op=='sbc':return f'{{u32 q=(u32)HL-{rp(o[1])}-cy;cy=q>>16&1;z=(u16)q!=0;s=q>>8;h=q>>8;l=q;}}'
    if op in('inc','dec'):
        k='+' if op=='inc' else '-'
        if o[0] in('hl','de','bc','ix','iy'):return srp(o[0],f'(u16)({rp(o[0])}{k}1)')
        return rmw(o[0],f'v{k}=1;z=s=v;')
    if op in('set','res'):
        b=1<<int(o[0]);return f'{g(o[1])}{"|=" if op=="set" else "&="}{b if op=="set" else 255-b};'
    if op=='bit':b=1<<int(o[0]);return f'z=s={g(o[1])}&{b};'
    if op=='rlca':return 'cy=a>>7;a=a<<1|cy;'
    if op=='rrca':return 'cy=a&1;a=a>>1|cy<<7;'
    if op in('sla','srl','rl','rr'):
        f={'sla':'cy=v>>7;v<<=1;','srl':'cy=v&1;v>>=1;','rl':'{u8 k=v>>7;v=v<<1|cy;cy=k;}','rr':'{u8 k=v&1;v=v>>1|cy<<7;cy=k;}'}[op];return rmw(o[0],f+'z=s=v;')
    if op=='cpl':return 'a=~a;'
    if op=='push':
        if o[0]=='af':return 'M[--sp]=a;M[--sp]=(s&128)|(z?0:64)|cy;'
        return f'{{u16 q={rp(o[0])};M[--sp]=q>>8;M[--sp]=q;}}'
    if op=='pop':
        if o[0]=='af':return '{u8 f=M[sp++];a=M[sp++];cy=f&1;z=!(f&64);s=f&128;}'
        return f'{{u8 lo=M[sp++];{srp(o[0],"(u16)(lo|M[sp++]<<8)")}}}'
    if op=='ex':
        if o[0]=='de':return '{u8 q=d;d=h;h=q;q=e;e=l;l=q;}'
        return '{u8 q=a;a=a2;a2=q;q=(s&128)|(z?0:64)|cy;cy=f2&1;z=!(f2&64);s=f2&128;f2=q;}'
    if op=='exx':return '{u8 q;q=b;b=b2;b2=q;q=c;c=c2;c2=q;q=d;d=d2;d2=q;q=e;e=e2;e2=q;q=h;h=h2;h2=q;q=l;l=l2;l2=q;}'
    if op=='ldir':return '{u16 q=BC,x=HL,y=DE;do M[y++]=M[x++];while(--q);b=c=0;h=x>>8;l=x;d=y>>8;e=y;}'
    if op=='in':return 'a=0;'
    if op=='out':return 'ym_r=a;' if 'x00' in r else 'ym_write(ym_r,a);' if 'x01' in r else ';'
    if op=='call':
        v=tgt(a,o[-1]);x=f'M[--sp]={nx>>8};M[--sp]={nx&255};goto L{v:X};'
        return x if len(o)==1 else f'if({cond[o[0]]}){{{x}}}'
    if op in('jp','jr'):
        if o[-1]=='(hl)':return '{pc=HL;goto J;}'
        v=tgt(a,o[-1]);return f'goto L{v:X};' if len(o)==1 else f'if({cond[o[0]]})goto L{v:X};'
    if op=='djnz':return f'if(--b)goto L{tgt(a,o[0]):X};'
    if op in('ret','retn'):
        return 'goto R;' if not o else f'if({cond[o[0]]})goto R;'
    raise Exception((hex(a),t))
lab=set();ind=set()
for a,(t,n) in I.items():
    op,_,r=t.partition(' ');
    if op in('jp','jr','call','djnz') and '(hl)' not in r:lab.add(tgt(a,r.split(',')[-1]))
    if op=='call':ind.add(a+n)
for v in TAB.values():ind|=set(v)
ind|={0x1e5,0xC0};lab|=ind
ind={a for a in ind if a in I}
c=['/* made by z80c.py from the arcade sound program; do not edit */','#include "snd.h"','#define HL (u16)(h<<8|l)','#define DE (u16)(d<<8|e)','#define BC (u16)(b<<8|c)',
'static u8 S8[16]; static u16 S16[4]; static u8 started, rnd; u8 key[16], ym_r; u16 z80_bad;','void z80_tick(void)','{',
'  u8 a=S8[0],b=S8[1],c=S8[2],d=S8[3],e=S8[4],h=S8[5],l=S8[6],a2=S8[7],b2=S8[8],c2=S8[9],d2=S8[10],e2=S8[11],h2=S8[12],l2=S8[13],f2=S8[14],cy=0,z=0,s=0; u16 ix=S16[0],iy=S16[1],sp=S16[2],pc;',
'  static const short off[]={'+','.join(f'[{a}]=&&L{a:X}-&&BAD' for a in sorted(ind))+'};',
'  if(started){goto LC0go;} started=1; goto L0;']
prev=None
for a in A:
    if a in(0x66,) or 0x66<=a<0x80:continue
    t,n=I[a]
    if prev is not None and prev!=a:c.append(f'  goto L{prev:X}x;' if False else '')
    x=tr(a,t,n)
    if a==0xC0:
        x='if(!M[0xF81E]){S8[0]=a;S8[1]=b;S8[2]=c;S8[3]=d;S8[4]=e;S8[5]=h;S8[6]=l;S8[7]=a2;S8[8]=b2;S8[9]=c2;S8[10]=d2;S8[11]=e2;S8[12]=h2;S8[13]=l2;S8[14]=f2;S16[0]=ix;S16[1]=iy;S16[2]=sp;return;}LC0go: a=M[0xF81E];'
    c.append((f'L{a:X}: ' if a in lab|{0} else '  ')+x+f' /* {a:04X} {t} */');prev=a+n
c+=['R: pc=M[sp++];pc|=M[sp++]<<8;','J: if(pc<sizeof off/2&&off[pc])goto *(&&BAD+off[pc]);','BAD: z80_bad=pc?pc:1;','}']
open(sys.argv[1],'w').write('\n'.join(c)+'\n')
print(len(I),'instructions',len(ind),'indirect targets')
