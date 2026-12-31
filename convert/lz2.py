"""LZ for the picture archive. Token: lits(3) | long offset(1) | match-3 (4); lits 7 and match 15 take extension bytes; offset 1 or 2 bytes, 0 ends."""
def lz2(d):
    n=len(d);INF=1<<30
    ext=lambda v,m:0 if v<m else 1+(v-m)//255
    # longest match at each place, for near (<256) and far offsets
    tab={};near=[(0,0)]*n;far=[(0,0)]*n
    for i in range(n-2):
        k=d[i:i+3];L=tab.setdefault(k,[]);bn=bf=(0,0)
        for c in reversed(L[-64:]):
            l=3
            while i+l<n and d[c+l]==d[i+l]:l+=1
            if i-c<256:
                if l>bn[0]:bn=(l,i-c)
            elif l>bf[0] and l>bn[0]:bf=(l,i-c)
        near[i]=bn;far[i]=bf;L.append(i)
    # cost of coding from i on, with a sequence starting at i: literals then a match
    cost=[INF]*(n+1);ch=[None]*(n+1);cost[n]=2;ch[n]=(0,0,0)
    # end sequence: literals to the end + zero offset
    for i in range(n-1,-1,-1):
        best=1+ext(n-i,7)+(n-i)+1;bc=(n-i,0,0)
        for r in range(0,min(n-i,48)):
            j=i+r;base=1+ext(r,7)+r
            for (l,o),ob in((near[j],1),(far[j],2)):
                if l<3:continue
                for q in ({l,min(l,17),max(3,l-1),max(3,l-2),3} if l<400 else {l}):
                    c=base+ob+ext(q-3,15)+cost[j+q]
                    if c<best:best=c;bc=(r,q,o)
        cost[i]=best;ch[i]=bc
    out=bytearray();i=0
    def e(v):
        while v>=255:out.append(255);v-=255
        out.append(v)
    while 1:
        r,q,o=ch[i];out.append(min(r,7)<<5|(16 if o>255 else 0)|(min(q-3,15) if q else 0))
        if r>=7:e(r-7)
        out+=d[i:i+r]
        if not q:out.append(0);break
        if o>255:out+=bytes((o>>8,o&255))
        else:out.append(o)
        if q-3>=15:e(q-18)
        i+=r+q
    return bytes(out)
def unlz2(s):
    o=bytearray();i=0
    def e(v):
        nonlocal i
        while 1:
            b=s[i];i+=1;v+=b
            if b<255:return v
    while 1:
        t=s[i];i+=1;r=t>>5
        if r==7:r=e(7)
        o+=s[i:i+r];i+=r
        if t&16:f=s[i]<<8|s[i+1];i+=2
        else:f=s[i];i+=1
        if not f:return bytes(o)
        m=t&15
        if m==15:m=e(15)
        for _ in range(m+3):o.append(o[-f])
