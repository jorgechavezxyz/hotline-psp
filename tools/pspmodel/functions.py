import sys,collections,subprocess
# fn.py setphase top files... : self time per function in ms per step
k=sys.argv[1]; top=int(sys.argv[2]); S=0; f=collections.defaultdict(lambda:[0,0,0,0]); inc=collections.Counter(); ic=collections.Counter()
for p in sys.argv[3:]:
    try: h=open('%s.p%s'%(p,k))
    except: continue
    S+=int(h.readline().split()[1])
    for l in h:
        a=l.split(); n=a[6]; x=f[n]; x[0]+=int(a[1]); x[1]+=int(a[2]); x[2]+=int(a[3]); x[3]+=int(a[4]); inc[n]+=int(a[5])
names=subprocess.run(['c++filt'],input='\n'.join('_'+n if 0 else n for n in f),capture_output=True,text=True).stdout.split('\n'); D=dict(zip(f,names))
tot=sum(x[0] for x in f.values()); print('steps',S,'total ms/step %.2f'%(tot/S/333e3),'imiss %.0f (%.2f ms) dmiss %.0f (%.2f ms)'%(sum(x[1] for x in f.values())/S,sum(x[1] for x in f.values())*90/S/333e3,sum(x[2] for x in f.values())/S,sum(x[2] for x in f.values())*95/S/333e3))
for n,x in sorted(f.items(),key=lambda t:-t[1][0])[:top]: print('%6.3f  i %5.0f d %5.0f calls %7.1f  incl %6.3f  %s'%(x[0]/S/333e3,x[1]/S,x[2]/S,x[3]/S,inc[n]/S/333e3,D[n][:90]))
