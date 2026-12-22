"""The pictures of check_pictures.sh.  cmp_pictures.py scripts <list> <folder>: a script for tests/hm.cpp per run of the list (tests/pictures.txt), and the limits.  cmp_pictures.py compare <folder>: Mac against PSP"""
import sys,os,glob,numpy as np
from PIL import Image
EVERY,OFF=60,24                                                  # a picture every 60 steps; a point is off when a colour differs by more than 24 of 255
def scripts(src,out):
    runs=[[]]
    for l in open(src):
        l=l.split('#')[0].strip()
        if l=='----':runs.append([])
        elif l:runs[-1].append(l)
    for n,run in enumerate(runs):
        s=65;S=[];T=[]                                           # rooms change 5 steps after a picture
        for l in run:
            head,*more=l.split(';');room,steps,limit=head.split();S.append('%d goto %s'%(s,room))
            for m in more:a,b=m.split(None,1);S.append('%d %s'%(s+int(a),b.strip()))
            T.append('%d %s %s'%(s,room,limit));s+=int(steps)
        open('%s/%d.txt'%(out,n),'w').write('\n'.join(S+['%d end'%(s-5)])+'\n');open('%s/%d.limits'%(out,n),'w').write('\n'.join(T)+'\n')
    print(len(runs))
def off(x,y):                                                    # points of x that y has neither there nor one point further
    q=np.pad(y,((1,1),(1,1),(0,0)),'edge');h,w=x.shape[:2];d=np.abs(x-y).max(2);far=np.nonzero(d>OFF)
    return sum(1 for j,i in zip(*far) if np.abs(q[j:j+3,i:i+3]-x[j,i]).max(2).min()>OFF) if len(far[0])<3000 else int((np.min([np.abs(q[j:j+h,i:i+w]-x).max(2) for j in range(3) for i in range(3)],0)>OFF).sum())
def compare(out):
    n=bad=0;worst={}
    for lim in sorted(glob.glob(out+'/*.limits')):
        k=os.path.basename(lim)[:-7];T=[l.split() for l in open(lim)];mac=sorted(glob.glob('%s/mac%s/r*.ppm'%(out,k)));seen=0
        for f in mac:
            step=int(os.path.basename(f)[1:-4]);r=[t for t in T if int(t[0])<=step]
            if not r:continue
            room,limit=r[-1][1],float(r[-1][2]);g='%s/psp%s/%s'%(out,k,os.path.basename(f))
            if not os.path.exists(g):continue                    # the last steps of a run
            x,y=(np.array(Image.open(q).convert('RGB').crop((0,0,480,270))).astype(np.int16) for q in(f,g));p=max(off(x,y),off(y,x))*100/x[...,0].size;n+=1;seen+=1
            worst[room]=max(worst.get(room,(0,0,0,0)),(p,limit,k,step))
            if p>limit:
                bad+=1;print('FAILED: %s, run %s step %d: %.1f%% of the points are off, limit %g'%(room,k,step,p,limit))
                S=Image.new('RGB',(960,270));S.paste(Image.open(f),(0,0));S.paste(Image.open(g),(480,0));S.save('%s/off_%s_%s_%d.png'%(out,room,k,step))
        if seen<len(T)*2:bad+=1;print('FAILED: run %s: only %d pictures'%(k,seen))
    print('closest to their limits: '+', '.join('%s %.1f of %g%%'%(r,v[0],v[1]) for r,v in sorted(worst.items(),key=lambda t:-t[1][0]/t[1][1])[:6]));print('%d pictures of %d rooms compared, %d failed'%(n,len(worst),bad));return bad
if __name__=='__main__':
    if sys.argv[1]=='scripts':scripts(*sys.argv[2:4])
    else:sys.exit(1 if compare(sys.argv[2]) else 0)
