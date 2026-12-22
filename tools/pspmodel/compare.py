"""compare.py LABEL [NEW]: times from run.sh, in ms on a modelled PSP. One label: slowest rooms and steps; two: before and after."""
import sys,re,glob,os,collections
def load(l):
    out={}
    for p in glob.glob('build/run/model/%s/*.steps'%l):
        n=os.path.basename(p)[:-6]; R=[]; a=0
        for x in open(p[:-6]+'.log',errors='replace'):
            m=re.match(r'\[(rm\w+)\] to step (\d+)',x)
            if m: R.append((a,int(m[2]),m[1])); a=int(m[2])
        k=0
        for x in open(p):
            v=list(map(int,x.split()))
            while k<len(R) and v[0]>R[k][1]: k+=1
            out[n,v[0]]=((v[1]+v[2])/333e3,v[1]/333e3,v[2]/333e3,R[k][2] if k<len(R) else '?',k<len(R) and v[0]-R[k][0]<=2)
    return out
S=[load(l) for l in sys.argv[1:]]; K=set(S[0]).intersection(*S)
def line(t,ks):
    ks=list(ks)
    if not ks: return
    s='%-24s %6d'%(t,len(ks))
    for d in S: v=sorted(d[k][0] for k in ks); s+=' | avg %5.2f (logic %5.2f draw %5.2f) 99%% %5.2f worst %5.1f over 16.7: %5d, 33.3: %3d'%(sum(v)/len(v),sum(d[k][1] for k in ks)/len(v),sum(d[k][2] for k in ks)/len(v),v[len(v)*99//100],v[-1],sum(x>16.7 for x in v),sum(x>33.3 for x in v))
    print(s)
G=collections.defaultdict(list)
for k in K: G[S[0][k][3]].append(k)
line('everything',K); line('no room change',[k for k in K if not S[0][k][4]]); line('first steps in a room',[k for k in K if S[0][k][4]])
for r,ks in sorted(G.items(),key=lambda x:-sum(S[0][k][0]>16.7 for k in x[1]))[:8]: line(r,ks)
if len(S)==1: print('slowest:',*('%s step %d %s %.1f'%(k[0],k[1],S[0][k][3],S[0][k][0]) for k in sorted((k for k in K if not S[0][k][4]),key=lambda k:-S[0][k][0])[:12]),sep='\n  ')
