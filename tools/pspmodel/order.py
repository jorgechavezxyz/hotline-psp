"""order.py LABEL...: writes tools/hot.txt, the order of the program's busiest functions for the linker (link.awk puts them first). The PSP's instruction cache holds 16 KB; busy functions lying apart push each other out.
Input: run.sh results of the program in build/obj_psp-O2 (its hotline.map says what lies where)."""
import re,sys,glob,random,bisect
secs=[]; name=None
for l in open('build/obj_psp-O2/hotline.map',errors='replace'):
    m=re.match(r'^ (\.text\S*)\s*$',l)
    if m: name=m[1]; continue
    m=re.match(r'^ (\.text\S*)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S.*)$',l)
    if m and (m[1] or name):
        if int(m[3],16): secs.append((int(m[2],16),int(m[3],16),m[1] or name,m[4].strip()))
    name=None
secs.sort(); at=[s[0] for s in secs]
def prof(phase):                                                    # section -> instructions per step in each 64-byte line, counted from the section's start (sections begin on 4 bytes only: close enough)
    c={}
    for lab in sys.argv[1:]:
        P=glob.glob('build/run/model/%s/*.p%d'%(lab,phase))
        for p in P:
            f=open(p); S=int(f.readline().split()[1])
            for l in f:
                a=l.split(); x=int(a[0],16); k=bisect.bisect_right(at,x)-1
                if k<0 or x>=secs[k][0]+secs[k][1]: continue
                c.setdefault(k,np.zeros(secs[k][1]//64+2))[(x-secs[k][0])//64]+=max(0,int(a[1])-95*(int(a[2])+int(a[3])))/S/len(P)
    return c
import numpy as np
C=[prof(0),prof(1)]; heat=lambda k:max(c[k].sum() if k in c else 0 for c in C)
K=sorted(set(C[0])|set(C[1]),key=lambda k:-heat(k)/max(64,secs[k][1])); hot=[]; n=0
for k in K:
    if heat(k)>=20 and n+secs[k][1]<192<<10: hot.append(k); n+=secs[k][1]
size=[(secs[k][1]+3)&~3 for k in hot]; L=[[np.minimum(c[k],4000) if k in c else None for c in C] for k in hot]
def cost(order):                                                    # 128 sets of 2 lines: every line beyond the two busiest of its set is fetched again and again
    at=0; pos=[]
    for f in order: pos.append(at>>6); at+=size[f]
    t=0
    for ph in (0,1):
        s=np.concatenate([(p+np.arange(len(L[f][ph])))&127 for p,f in zip(pos,order) if L[f][ph] is not None]); h=np.concatenate([L[f][ph] for f in order if L[f][ph] is not None])/16
        i=np.lexsort((-h,s)); s=s[i]; h=h[i]; first=np.searchsorted(s,s); t+=h[np.arange(len(h))-first>=2].sum()
    return t
rnd=random.Random(1); order=list(range(len(hot))); best=cost(order); print('%d functions, %d bytes; repeated fetches %.0f'%(len(hot),n,best),end=' ')
for i in range(12000):
    a=rnd.randrange(min(140,len(order))); b=rnd.randrange(min(260,len(order))); o=order[:]
    if i&1: o[a],o[b]=o[b],o[a]
    else: o.insert(b,o.pop(a))
    c=cost(o)
    if c<=best: best,order=c,o
print('-> %.0f'%best)
with open('tools/hot.txt','w') as f:
    for x in order:
        k=hot[x]; o=secs[k][3]; m=re.match(r'.*/([^/]+\.a)\((.+)\)$',o); f.write('%s %s\n'%('*%s:%s'%(m[1],m[2]) if m else '*'+o.split('/')[-1],secs[k][2]))
