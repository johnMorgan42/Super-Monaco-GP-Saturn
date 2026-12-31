"""Add the arcade's sound data to disc 7's DATA.BIN: python3 addsnd.py <rom folder> <disc 7 data folder> <output folder>"""
import sys,shutil,re
R,I,O=sys.argv[1:4]
B=bytearray(open(I+'/DATA.BIN','rb').read());h=re.sub(r'#define DATA_SECTORS \d+\n','',open(I+'/data.h').read())
z=open(R+'/epr-12436.17','rb').read()[:0x5000];p=b''.join(open(R+'/mpr-124%d.%d'%q,'rb').read() for q in((37,11),(38,12),(39,13)))
assert len(p)==0x60000
for n,b in(('Z80',z),('PCM',bytes(x^0x80 for x in p))):
    while len(B)&2047:B.append(0)
    h+=f'#define {n}_AT {len(B)//2048}\n#define {n}_LEN {len(b)}\n';B+=b
while len(B)&2047:B.append(0)
h+=f'#define DATA_SECTORS {len(B)//2048}\n';open(O+'/DATA.BIN','wb').write(B);open(O+'/data.h','w').write(h);print(len(B)>>10,'KB')
