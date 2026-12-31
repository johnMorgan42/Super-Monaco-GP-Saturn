#!/usr/bin/env python3
"""Translate chosen routines of the arcade's main 68000 program into C, one instruction at a time.
Usage: python3 -I m68k2c.py <main.asm listing> <out.c>
All 68000 registers and flags become C variables; memory goes through r8/r16/r32/w8/w16/w32 (arcade.h)."""
import os
import re,sys
# reset, one main-loop step in three parts, the frame interrupt's parts, phase table, object handlers named only in tables
ENTRY=[0x99E6,0x7A8A,
 0xC6C6,0x119DA,0x11CC0,0x1357A,0x137CC,0x11D82,0x11DA0,0x11DBE,0x11DD2,0x1266A,0x1268A,0x1270C,0x12ED0]
# the picture, the wait for the next one, cabinet links and the test menu are ours or left out
STUB={0x8802:'draw_list(1);',0x8C98:'draw_list(0);',0x7B2A:'',0x8F1C:'sprites_off();',0xA7D4:'',0xA808:''}
# single instructions replaced: the loop that waits for the next picture
PATCH={0xAFCE:'wait_frame();D0=0;',0xAFD4:'',0x7E48:'',0x7E5E:''}
SUB=len(sys.argv)>3 and sys.argv[3]=='sub'
if SUB:
    # the second CPU: from reset, plus its frame interrupt. Left out: cabinet links, self test, stop
    ENTRY=[0x3348,0x30D2]
    STUB={0x3182:'',0x370C:'',0x355A:'',0x35AE:''}
    PATCH={0x3534:'sub_wait();D1=0;',0x353C:'',0x35BA:'sub_wait();',0x35C0:''}
ROM=open(os.environ['SMGP_ROM']+'/m.raw','rb').read();CODE=open(os.environ['SMGP_ROM']+'/m.code','rb').read();ROMW=lambda a:CODE[a]<<8|CODE[a+1]
PRE={0x3C2A:'sub_ready();'} if SUB else {0xB5D6:'sub_turn();'}   # the second CPU's step starts here: after the phase is agreed, before the main program moves the camera
ins={};order=[]
for l in open(sys.argv[1]):
    m=re.match(r'([0-9A-F]{5})  ([0-9a-f]{4,20}) +(\S+) *([^;]*)',l)
    if m and not m[3].startswith('dc'):
        a=int(m[1],16);ins[a]=(m[3],m[4].strip(),len(m[2])//2)
# the listing's disassembler reads sbcd -(An),-(Am) as four bytes long: split those again
for a in list(ins):
    op,q,n=ins[a]
    if op=='sbcd' and '#' in q:
        w=int(q.split('$')[1],16);ins[a]=('sbcd.b',q[:q.index(', #')],2)
        if w>>12 in(8,0xC) and w&0x1f8==0x108:ins[a+2]=('sbcd.b' if w>>12==8 else 'abcd.b',f'-(a{w&7}), -(a{w>>9&7})',2)
        elif w==0x10fc:v=ROMW(a+4);ins[a+2]=('move.b',f'#${v&255:x}, (a0)+',4);assert ROMW(a+6)==0x524a;ins[a+6]=('addq.w','#$1, a2',2)
        elif w==0x2012:ins[a+2]=('move.l','(a2), d0',2)
        else:raise SystemExit(f'sbcd {a:x}')
num=lambda s:int(s.replace('$','0x'),0)
def ops(s):
    o=[];d=0;c=''
    for ch in s:
        if ch=='(':d+=1
        if ch==')':d-=1
        if ch==',' and d==0:o.append(c.strip());c=''
        else:c+=ch
    if c:o.append(c.strip())
    return o
def tgt(o):
    if not re.match(r'\$',o):raise SystemExit(f'{a:x} {op} {s}')
    return num(re.match(r'\$[0-9a-f]+',o)[0])
# --- reachability
seen=set();lab=set();ret=set();todo=list(ENTRY);jt={};ptrs=set()
while todo:
    a=todo.pop();lab.add(a)
    while a not in seen:
        if a in STUB:break
        if a not in ins:raise SystemExit(f'no code at {a:x}')
        seen.add(a);op,s,n=ins[a];o=ops(s);b=op.split('.')[0]
        mm=re.match(r'#(\$[0-9a-f]+), \$20\(a',s)
        m7=re.match(r'#(\$[0-9a-f]+), \(a7\)$',s)
        if op=='move.l' and m7 and num(m7[1]) in ins:ret.add(num(m7[1]));todo.append(num(m7[1]))
        if op=='move.l' and mm and num(mm[1]) in ins:ret.add(num(mm[1]));todo.append(num(mm[1]))
        if b=='lea' and '(pc)' in s and tgt(o[0]) in ins and tgt(o[0]) not in seen:ptrs.add(tgt(o[0]))
        if b in('jsr','jmp') and re.match(r'\(a\d\)$',o[0]):
            print('indirect',hex(a))
            if b=='jmp':break
            ret.add(a+n);lab.add(a+n)
        elif b in('jmp','jsr') and ',' in o[0]:
            t=tgt(o[0]);L=[];q=t;k=ins[q][0].split('.')[0]
            while q in ins and ins[q][0].split('.')[0]==k and ',' not in ins[q][1]:L.append(q);q+=ins[q][2]
            if k not in('jmp','bra'):print('odd table',hex(a),s)
            if q in ins and not (ins[q][0].startswith('ori') and k=='jmp' and len(L)>1 and q+4 not in ins):L.append(q)  # the case after the last entry can be written in place
            if a==0xE2FC and not SUB:L+=[0xE314,0xE318]  # gears 6 and 7 land in the middle of the code after the table, as on the arcade
            jt[a]=L;todo+=L
            if b=='jmp':break
            ret.add(a+n);lab.add(a+n)
        elif b in('jsr','bsr'):
            t=tgt(o[0]);ret.add(a+n)
            lab.add(a+n)
            if t not in STUB:todo.append(t)
        elif b in('bra','jmp'):
            t=tgt(o[0]);lab.add(t)
            if t in STUB:break
            todo.append(t);break
        elif b=='pea' and o[0][0]=='(':print('pea',hex(a),s)
        elif b=='pea':
            t=tgt(o[0])
            if t in STUB:ret.add(t)
            elif t in ins:ret.add(t);todo.append(t)
        elif b in('rts','rte'):break
        elif re.match(r'b(cc|cs|eq|ne|ge|gt|hi|le|ls|lt|mi|pl|vs|vc)$',b):todo.append(tgt(o[0]))
        elif b.startswith('db'):todo.append(tgt(o[1]))
        a+=n
SZ={'b':8,'w':16,'l':32};S={8:'(s8)',16:'(s16)',32:'(s32)'};U={8:'(u8)',16:'(u16)',32:'(u32)'}
hexs=lambda v:f'0x{v&0xffffffff:X}u'
def ea(o,sz,pre):
    """returns ('d'|'a'|'i'|'m', expression)"""
    if m:=re.match(r'd(\d)$',o):return 'd','D'+m[1]
    if m:=re.match(r'a(\d)$',o):return 'a','A'+m[1]
    if o[0]=='#':
        v=num(o[1:]) if o[1]!='-' else -num(o[2:]);return 'i',v
    st=max(sz//8,1)
    if m:=re.match(r'\(a(\d)\)\+$',o):
        s=2 if m[1]=='7' and st==1 else st;pre.append(f'ea=A{m[1]};A{m[1]}+={s};');return 'm','ea'
    if m:=re.match(r'-\(a(\d)\)$',o):
        pre.append(f'A{m[1]}-={st};ea=A{m[1]};');return 'm','ea'
    if m:=re.match(r'\(a(\d)\)$',o):return 'm','A'+m[1]
    if m:=re.match(r'(-?)(\$[0-9a-f]+)\(a(\d)\)$',o):return 'm',f'(A{m[3]}{m[1] or "+"}{num(m[2])})'
    if m:=re.match(r'(?:(-?)(\$[0-9a-f]+))?\(a(\d), ([da])(\d)\.(w|l)\)$',o):
        x=f'{m[4].upper()}{m[5]}';x=f'(s16){x}' if m[6]=='w' else x
        return 'm',f'(A{m[3]}+{x}{(m[1] or "+")+str(num(m[2])) if m[2] else ""})'
    if m:=re.match(r'(\$[0-9a-f]+)\(pc\)$',o):return 'm',hexs(num(m[1]))
    if m:=re.match(r'(\$[0-9a-f]+)\(pc, d(\d)\.w\)$',o):return 'm',f'({num(m[1])}+(s16)D{m[2]})'
    if m:=re.match(r'(\$[0-9a-f]+)\.(w|l)$',o):
        v=num(m[1]);v=v|0xffff0000 if m[2]=='w' and v&0x8000 else v
        return 'm',hexs(v)
    raise SystemExit('operand '+o)
def rd(k,e,sz):
    if k=='i':return hexs(e&((1<<sz)-1))
    if k in'da':return e if sz==32 else f'({U[sz]}{e})'
    return f'r{sz}({e})'
def wr(k,e,sz,v):
    if k=='a':return f'{e}=(u32)(s32){S[sz]}({v});'
    if k=='d':return f'{e}={v};' if sz==32 else f'{e}=({e}&{hexs(~((1<<sz)-1))})|{U[sz]}({v});'
    return f'w{sz}({e},{v});'
CC={'vs':'V','vc':'!V','cc':'!C','cs':'C','eq':'Z','ne':'!Z','ge':'N==V','lt':'N!=V','gt':'(!Z&&N==V)','le':'(Z||N!=V)','hi':'(!C&&!Z)','ls':'(C||Z)','mi':'N','pl':'!N'}
def go(t,frm=None):
    if t in STUB:return f'{{{STUB[t]}goto R;}}'
    return f'goto L{t:X};'
def nz(v,sz):return f'N={S[sz]}{v}<0;Z={U[sz]}{v}==0;'
out=[];cur=None
for a in sorted(seen):
    op,s,n=ins[a];o=ops(s);b,_,z=op.partition('.');sz=SZ.get(z,16);pre=[];x=''
    if a in PATCH:x=PATCH[a]
    elif o and o[-1]=='sr' or b in('nop','reset','trap','stop') or b=='lea' and o[1]=='a7':x=''
    elif o and o[-1]=='ccr':
        q=num(o[0][1:]);F='CVZNX'
        x=''.join((f'{f}=1;' if q>>i&1 else '') if b=='ori' else (f'{f}=0;' if not q>>i&1 else '') if b=='andi' else f'{f}={q>>i&1};' for i,f in enumerate(F));assert b in('ori','andi','move')
    elif b in('move','movea'):
        k,e=ea(o[0],sz,pre);v=rd(k,e,sz);pre.append(f't={v};');p2=[];k2,e2=ea(o[1],sz,p2)
        x=''.join(pre+p2)+wr(k2,e2,sz,'t')
        if k2!='a':x+=nz('t',sz)+'V=C=0;'
        pre=[]
    elif b=='moveq':
        v=num(o[0][1:]);v=v-256 if v&0x80 else v
        x=f'{o[1].upper()}={hexs(v)};N={int(v<0)};Z={int(v==0)};V=C=0;'
    elif b=='lea':k,e=ea(o[0],32,pre);x=f'{o[1].upper()}={e};'
    elif b=='pea':k,e=ea(o[0],32,pre);x=f'A7-=4;w32(A7,{e});'
    elif b in('add','addi','addq','sub','subi','subq','cmp','cmpi','adda','suba','cmpa'):
        k2,e2=None,None;k,e=ea(o[0],sz,pre)
        base=b[:3]
        if base=='cmp' and re.match(r'a\d$',o[1]):
            v=rd(k,e,sz);r=o[1].upper();x=f's=(u32)(s32){S[sz]}{v};d={r};t=d-s;V=((s^d)&(t^d))>>31&1;C=d<s;'+nz('t',32)
        elif o[1][0]=='a' and k2 is None and re.match(r'a\d$',o[1]):
            v=rd(k,e,sz);v=f'(u32)(s32){S[sz]}{v}' if b in('adda','suba') else v
            x=f'{o[1].upper()}{"+" if base=="add" else "-"}={v};'
        else:
            pre.append(f's={rd(k,e,sz)};');k2,e2=ea(o[1],sz,pre);pre.append(f'd={rd(k2,e2,sz)};')
            sg='+' if base=='add' else '-'
            x=f't={U[sz]}(d{sg}s);'
            if base!='cmp':x+=wr(k2,e2,sz,'t')
            sh=sz-1
            if base=='add':x+=f'V=((s^t)&(d^t))>>{sh}&1;C=((s&d)|((s|d)&~t))>>{sh}&1;X=C;'
            else:x+=f'V=((s^d)&(t^d))>>{sh}&1;C={"X=" if base=="sub" else ""}{U[sz]}d<{U[sz]}s;'
            x+=nz('t',sz)
    elif b=='addx':
        x=f's={rd("d",o[0].upper(),sz)};d={rd("d",o[1].upper(),sz)};t={U[sz]}(d+s+X);'+wr('d',o[1].upper(),sz,'t')+f'V=((s^t)&(d^t))>>{sz-1}&1;C=((s&d)|((s|d)&~t))>>{sz-1}&1;X=C;N={S[sz]}t<0;if({U[sz]}t)Z=0;'
    elif b in('and','andi','or','ori','eor','eori'):
        k,e=ea(o[0],sz,pre);pre.append(f's={rd(k,e,sz)};');k2,e2=ea(o[1],sz,pre)
        c={'an':'&','or':'|','eo':'^'}[b[:2]];x=f't={rd(k2,e2,sz)}{c}s;'+wr(k2,e2,sz,'t')+nz('t',sz)+'V=C=0;'
    elif b=='neg':
        k,e=ea(o[0],sz,pre);x=f'd={rd(k,e,sz)};t={U[sz]}(0-d);'+wr(k,e,sz,'t')+f'V=(d&t)>>{sz-1}&1;C=X=d!=0;'+nz('t',sz)
    elif b=='not':
        k,e=ea(o[0],sz,pre);x=f't={U[sz]}~{rd(k,e,sz)};'+wr(k,e,sz,'t')+nz('t',sz)+'V=C=0;'
    elif b=='clr':k,e=ea(o[0],sz,pre);x=wr(k,e,sz,'0')+'N=V=C=0;Z=1;'
    elif b=='tst':k,e=ea(o[0],sz,pre);x=f't={rd(k,e,sz)};'+nz('t',sz)+'V=C=0;'
    elif b=='st':k,e=ea(o[0],8,pre);x=wr(k,e,8,'255')
    elif b[0]=='s' and b[1:] in CC and len(b)==3:k,e=ea(o[0],8,pre);x=wr(k,e,8,f'({CC[b[1:]]})?255:0')
    elif b=='tas':k,e=ea(o[0],8,pre);x=f't={rd(k,e,8)};'+nz('t',8)+'V=C=0;'+wr(k,e,8,'t|128')
    elif b in('abcd','sbcd'):
        k,e=ea(o[0],8,pre);pre.append(f's={rd(k,e,8)};');k2,e2=ea(o[1],8,pre);pre.append(f'd={rd(k2,e2,8)};')
        x=('t=(d&15)+(s&15)+X;if(t>9)t+=6;t+=(d&0xF0)+(s&0xF0);C=X=t>0x99;if(C)t+=0x60;' if b=='abcd' else 't=(d&15)-(s&15)-X;ea2=0;if(t&16)t-=6;t+=(d&0xF0)-(s&0xF0);C=X=t>>8&1;if(C)t-=0x60;'.replace('ea2=0;',''))+wr(k2,e2,8,'t')+'if((u8)t)Z=0;N=t>>7&1;'
    elif b=='movep':
        if o[0][0]=='d':
            k,e=ea(o[1],8,pre);q=sz//8;x=''.join(f'w8({e}+{2*i},{o[0].upper()}>>{sz-8-8*i}&255);' for i in range(q))
        else:
            k,e=ea(o[0],8,pre);q=sz//8;x='t='+'|'.join(f'r8({e}+{2*i})<<{sz-8-8*i}' for i in range(q))+';'+wr('d',o[1].upper(),sz,'t')
    elif b=='movem':
        def lst(q):
            r=[]
            for p in q.split('/'):
                p=p.strip()
                if '-' in p:c,f0,f1=p[0],int(p[1]),int(p[4] if len(p)>4 else p[3]);r+=[c+str(i) for i in range(f0,f1+1)]
                else:r.append(p)
            return r
        q=sz//8
        if re.match(r'-\(a',o[1]):
            A='A'+o[1][3];x=''.join(f'{A}-={q};w{sz}({A},{r.upper()});' for r in reversed(lst(o[0])))
        elif re.search(r'\)\+$',o[0]):
            A='A'+o[0][2];x=''.join(f'{r.upper()}='+(f'(u32)(s32)(s16)r16({A})' if sz==16 else f'r32({A})')+f';{A}+={q};' for r in lst(o[1]))
        elif o[0][0] in 'da' and o[0][1].isdigit():
            k,e=ea(o[1],sz,pre);pre.append(f'ea={e};');x=''.join(f'w{sz}(ea+{q*i},{r.upper()});' for i,r in enumerate(lst(o[0])))
        else:
            k,e=ea(o[0],sz,pre);pre.append(f'ea={e};');x=''.join(f'{r.upper()}='+(f'(u32)(s32)(s16)r16(ea+{q*i})' if sz==16 else f'r32(ea+{q*i})')+';' for i,r in enumerate(lst(o[1])))
    elif b=='muls':k,e=ea(o[0],16,pre);r=o[1].upper();x=f'{r}=(u32)((s32)(s16){rd(k,e,16)}*(s32)(s16){r});'+nz(r,32)+'V=C=0;'
    elif b=='divs':
        k,e=ea(o[0],16,pre);r=o[1].upper();x=f's=(u32)(s32)(s16){rd(k,e,16)};if(s){{s64 q_=(s64)(s32){r}/(s32)s;if(q_>32767||q_<-32768)V=1;else{{d=(u32)((s32){r}-(s32)q_*(s32)s);t=(u32)q_&0xffff;{r}=d<<16|t;V=0;'+nz('t',16)+'}C=0;}'
    elif b=='ext':
        r=o[0].upper();x=(f't=(u16)(s16)(s8){r};'+wr('d',r,16,'t')+nz('t',16) if sz==16 else f'{r}=(u32)(s32)(s16){r};'+nz(r,32))+'V=C=0;'
    elif b=='swap':r=o[0].upper();x=f'{r}={r}<<16|{r}>>16;'+nz(r,32)+'V=C=0;'
    elif b=='exg':p,q=o[0].upper(),o[1].upper();x=f't={p};{p}={q};{q}=t;'
    elif b in('asl','asr','lsl','lsr','ror','rol'):
        
        if len(o)<2:
            k,e=ea(o[0],16,pre);assert k=='m'
            f={'l':'d<<1','r':'d>>1'}[b[-1]]
            if b=='asr':f='(u32)((s16)d>>1)'
            if b=='ror':f='d>>1|d<<15'
            if b=='rol':f='d<<1|d>>15'
            x=f'd={rd(k,e,16)};t=(u16)({f});C={"d>>15&1" if b[-1]=="l" else "d&1"};'+('' if b[0]=='r' else 'X=C;')+wr(k,e,16,'t')+nz('t',16)+('V=(d^t)>>15&1;' if b=='asl' else 'V=0;')
            out.append((f'L{a:X}: ' if a in lab else '  ')+''.join(pre)+x+f' /* {a:05X} {op} {s} */');continue
        if o[0][0]!='#':
            r=o[1].upper();q=o[0].upper();assert b in('lsl','lsr','asl','asr','ror','rol') and o[1][0]=='d',(hex(a),op,s)
            v=rd('d',r,sz);f={'lsl':'d<<s','asl':'d<<s','lsr':'d>>s','asr':f'(u32)({S[sz]}d>>s)','ror':f'd>>s|d<<({sz}-s)','rol':f'd<<s|d>>({sz}-s)'}[b]
            cc={'lsl':f'd>>({sz}-s)&1','asl':f'd>>({sz}-s)&1','rol':f'd>>({sz}-s)&1'}.get(b,'d>>(s-1)&1')
            out.append((f'L{a:X}: ' if a in lab else '  ')+f's={q}&63;d={v};t=d;C=0;if(s){{if(s>={sz})a_bad({a});t={U[sz]}({f});C={cc};'+('' if b[0]=='r' else 'X=C;')+'}'+wr('d',r,sz,'t')+nz('t',sz)+f'V=0; /* {a:05X} {op} {s} */');continue
        c=num(o[0][1:]);r=o[1].upper();assert 1<=c<=8;v=rd('d',r,sz)
        if b in('asl','lsl'):
            x=f'd={v};t={U[sz]}(d<<{c});C=X=d>>{sz-c}&1;'+(f'V=({S[sz]}t>>{c})!={S[sz]}d;' if b=='asl' else 'V=0;')
        elif b=='asr':x=f'd={v};t={U[sz]}({S[sz]}d>>{c});C=X=d>>{c-1}&1;V=0;'
        elif b=='lsr':x=f'd={v};t=d>>{c};C=X=d>>{c-1}&1;V=0;'
        elif b=='ror':x=f'd={v};t={U[sz]}(d>>{c}|d<<{sz-c});C=d>>{c-1}&1;V=0;'
        else:x=f'd={v};t={U[sz]}(d<<{c}|d>>{sz-c});C=d>>{sz-c}&1;V=0;'
        x+=wr('d',r,sz,'t')+nz('t',sz)
    elif b in('btst','bset','bclr','bchg'):
        if o[0][0]=='d':
            k,e=ea(o[1],8,pre);q=f'(1u<<({o[0].upper()}&{31 if k=="d" else 7}))';z={'btst':'','bset':'|','bclr':'&~','bchg':'^'}[b]
            x=(f'Z=!({e}&{q});'+(f'{e}={e}{z}{q};' if z else '')) if k=='d' else f't=r8({e});Z=!(t&{q});'+(f'w8({e},t{z}{q});' if z else '')
            out.append((f'L{a:X}: ' if a in lab else '  ')+''.join(pre)+x+f' /* {a:05X} {op} {s} */');continue
        c=num(o[0][1:]);k,e=ea(o[1],8,pre)
        if k=='d':q=f'{hexs(1<<(c&31))}';x=f'Z=!({e}&{q});'+{'btst':'','bset':f'{e}|={q};','bclr':f'{e}&=~{q};','bchg':f'{e}^={q};'}[b]
        else:q=1<<(c&7);x=f't=r8({e});Z=!(t&{q});'+{'btst':'','bset':f'w8({e},t|{q});','bclr':f'w8({e},t&{255-q});','bchg':f'w8({e},t^{q});'}[b]
    elif b in('jsr','jmp') and re.match(r'\(a\d\)$',o[0]):x=(f'A7-=4;w32(A7,{a+n});' if b=='jsr' else '')+f't=A{o[0][2]};goto J;'
    elif a in jt:
        t=tgt(o[0]);r=re.search(r'd(\d)\.w',o[0])[1]
        x=(f'A7-=4;w32(A7,{a+n});' if b=='jsr' else '')+f'switch({t}+(s16)D{r}){{'+''.join(f'case {q}:goto L{q:X};' for q in jt[a])+f'default:t={t}+(s16)D{r};goto J;}}'
    elif b in('jsr','bsr'):
        t=tgt(o[0])
        x=STUB[t] if t in STUB else f'A7-=4;w32(A7,{a+n});goto L{t:X};'
    elif b in('bra','jmp'):x=go(tgt(o[0]))
    elif b in('rts','rte'):x='goto R;'
    elif b[0]=='b' and b[1:] in CC:x=f'if({CC[b[1:]]}){go(tgt(o[0]))}'
    elif b[:2]=='db':
        c=b[2:];r=o[0].upper();q=f't=(u16)((u16){r}-1);{r}=({r}&0xFFFF0000u)|t;if(t!=0xFFFF){go(tgt(o[1]))}'
        x=q if c in('ra','f') else f'if(!({CC[c]})){{{q}}}'
    else:raise SystemExit(f'{a:x} {op} {s}')
    nxt=a+n;end=b in('bra','jmp','rts','rte')
    out.append((f'L{a:X}: ' if a in lab else '  ')+PRE.get(a,'')+''.join(pre)+x+f' /* {a:05X} {op} {s} */')
    if not end and nxt not in seen and b not in():out.append(f'  BAD({nxt});')
g=open(sys.argv[2],'w')
g.write('/* Made by m68k2c.py from the decrypted arcade program. Do not edit. */\n#include "'+('sub.h' if SUB else 'arcade.h')+'"\nvoid '+('sub_run' if SUB else 'arcade_run')+'(u32 entry){\n'
 'u32 D0=g_d0,D1=g_d1,D2=0,D3=0,D4=0,D5=0,D6=0,D7=0,A0=0,A1=0,A2=0,A3=0,A4=0,A5=g_a5,A6='+('0x2E0000u' if SUB else '0xE0000u')+',A7=g_sp;u32 s=0,d=0,t=0,ea=0,N=0,Z=0,V=0,C=0,X=0;\n'
 'A7-=4;w32(A7,1);t=entry;goto J;\nR: t=r32(A7);A7+=4;\nJ: switch(t){case 1:return;\n')
ret|={p for p in ptrs if p in seen}
for r in sorted(ret|set(ENTRY)):
    if r in seen:g.write(f'case {r}:goto L{r:X};\n')
    elif r in STUB:g.write(f'case {r}:{{{STUB[r]}goto R;}}\n')
g.write('default:BAD(t);}\n(void)s;(void)d;(void)ea;(void)N;(void)Z;(void)V;(void)C;(void)X;(void)D7;(void)A5;\n'+'\n'.join(out)+'\n}\n')
print('pointers not followed',[hex(p) for p in sorted(ptrs) if p not in seen][:40]);print(len(seen),'instructions',len(ret),'returns')
