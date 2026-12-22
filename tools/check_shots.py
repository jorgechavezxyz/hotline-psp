"""Compare PSP screenshots with the Mac reference: check_shots.py <folder with .raw> <data folder> <out.png>"""
import sys,os,numpy as np
from PIL import Image
D,R,O=sys.argv[1:4];rd=lambda n:np.fromfile(D+'/'+n,np.uint8).reshape(272,480,4)[...,:3]
rooms=['rmHouse3Basement','rmHighballer'];P=[(250,140),(560,420)]
for r in(0,1):
    ref=np.array(Image.open('%s/%s_ref.png'%(R,rooms[r])).convert('RGB')).astype(int)
    for k in(0,1):
        a=rd('still%d%d.raw'%(r,k)).astype(int);x,y=P[k][0]-240,P[k][1]-136;H,W=ref.shape[:2]
        x0,y0,x1,y1=max(x,0),max(y,0),min(x+480,W),min(y+272,H);d=np.abs(a[y0-y:y1-y,x0-x:x1-x]-ref[y0:y1,x0:x1]).max(2)
        print(rooms[r],k,'exact %.2f%%  within 2/255: %.2f%%  visibly different (>16): %d px of %d'%((d==0).mean()*100,(d<=2).mean()*100,(d>16).sum(),d.size))
        if k==0:Image.fromarray((np.minimum(d*4,255)).astype(np.uint8)).save(O[:-4]+'_diff%d.png'%r)
for r in(0,1):
    a,b=rd('stamp%d0.raw'%r).astype(int),rd('stamp%d1.raw'%r).astype(int);d=np.abs(a-b).max(2);print('blood layer vs drawn directly',r,'different px (>8):',(d>8).sum(),'worst',d.max())
n=[f for f in('still10.raw','action1.raw','fight0.raw','fight1.raw')]
c=np.zeros((544,960,3),np.uint8)
for i,f in enumerate(n):c[i//2*272:i//2*272+272,i%2*480:i%2*480+480]=rd(f)
Image.fromarray(c).save(O)
