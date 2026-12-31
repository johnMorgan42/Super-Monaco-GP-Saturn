"""Follow the Z80 sound program from reset and NMI, tables included. walk() -> {address: (text, size)}"""
import os
import z80,re
rom=open(os.environ['SMGP_ROM']+'/epr-12436.17','rb').read()[:0xF000];w=lambda a:rom[a]|rom[a+1]<<8
_m=z80.Z80Machine()
TAB={0x1e4:[w(0x1ef+2*i) for i in range(32)],0x467:sorted({w(0x468+2*i) for i in range(256)}),0xb0a:[w(0xb0f+2*i) for i in range(8)],0xda0:[w(0xda1+2*i) for i in range(8)],0x15c8:[w(0x15c9+2*i) for i in range(5)]}
def num(s):
    s=s.strip();m=re.fullmatch(r'(0x[0-9a-f]+|[0-9a-f]+h|\d+)',s)
    if not m:return None
    return int(s,16) if s[:2]=='0x' else int(s[:-1],16) if s[-1]=='h' else int(s)
def walk(entry=(0,0x66,0x1e5)):
    I={};q=list(entry)
    while q:
        a=q.pop()
        while a not in I:
            t,n=_m._disasm(rom[a:a+6])[:2];t=re.sub('[A-Z]','',t).strip();I[a]=(t,n);op=t.split()[0]
            if op in('jp','jr','call','djnz'):
                x=t.split(None,1)[1].split(',')[-1].strip()
                if x=='(hl)' or x=='hl':q+=TAB[a];break
                if x.startswith('$'):v=a+int(x.replace('$','').replace(' ','') or '0')
                else:v=num(x)
                q.append(v)
                if op in('jp','jr') and ',' not in t:break
            if t in('ret','retn','reti'):break
            if op=='rst':print('rst at',hex(a))
            a+=n
    return I
if __name__=='__main__':
    I=walk();import collections
    print(len(I),hex(max(I)));f=collections.Counter()
    for a,(t,n) in I.items():f[re.sub(r'(0x[0-9a-f]+|\b\d+\b)','N',t)]+=1
    print('; '.join(f'{k}' for k in sorted(f)))
