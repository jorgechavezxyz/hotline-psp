#!/usr/bin/env python3
# gefit.py: how long the PSP's graphics chip needs, estimated. Counts what a test build paints (COUNT=1 ./build_psp.sh, run by pspmodel/run.sh; log lines "count ROOM ms ...") and the times a real PSP logged give a price per point.
# gefit.py fit REALLOG COUNTLOG   -> tools/gefit.txt, prints how well it fits
# gefit.py LOG...                 -> estimated ms per picture for every room
import re,sys,numpy as np
N=['plain','sheet','ram16','ram32','vram','clear','copy','quads','calls']; F=__file__.replace('.py','.txt')
def counts(f):
    o=[]
    for l in open(f,errors='replace'):
        m=re.match(r'count (\w+) ([\d.]+) (.*)',l)
        if m: o.append((m[1],np.array([float(x) for x in m[3].split()])))
    return o
def real(f):
    o=[];r=None
    for l in open(f,errors='replace'):
        m=re.match(r'\[(\w+)\] to step',l)
        if m: r=m[1]
        m=re.match(r'\s+GE  +avg +([\d.]+)',l)
        if m and r: o.append((r,float(m[1]))); r=None
    return o
def nnls(A,b):
    P=[];x=np.zeros(A.shape[1])
    for _ in range(200):
        w=A.T@(b-A@x); c=[i for i in range(A.shape[1]) if i not in P and w[i]>1e-9]
        if not c: break
        P.append(max(c,key=lambda i:w[i]))
        while True:
            s=np.zeros_like(x); s[P]=np.linalg.lstsq(A[:,P],b,rcond=None)[0]
            if min(s[P])>0: x=s; break
            a=min(x[i]/(x[i]-s[i]) for i in P if s[i]<=0); x=x+a*(s-x); P=[i for i in P if x[i]>1e-12]
    return x
if __name__=='__main__' and sys.argv[1]=='fit':
    R=real(sys.argv[2]);C=counts(sys.argv[3]); print(len(R),len(C)); k=0;A=[];b=[];n=[]
    for r,t in R:                                      # the same rooms in the same order
        while k<len(C) and C[k][0]!=r: k+=1
        if k==len(C): break
        if t<100: A.append(np.append(C[k][1],1e4)); b.append(t); n.append(r)
        k+=1
    A=np.array(A);b=np.array(b); W=1/b; S=A.max(0)+1e-9; x=nnls(A/S*W[:,None],b*W)/S; np.savetxt(F,x)
    for q,v in zip(N+['always'],x): print('%-7s %8.3f ns'%(q,v*1e6))
    for q,t,e in zip(n,b,A@x): print('%-28s PSP %5.2f  estimated %5.2f'%(q,t,e))
elif __name__=='__main__':
    x=np.loadtxt(F)
    for f in sys.argv[1:]:
        print('==',f)
        for r,c in counts(f): print('%-26s %5.1f ms  '%(r,np.append(c,1e4)@x)+' '.join('%s %.1f'%(q,v*p) for q,v,p in zip(N,c,x) if v*p>.05))
