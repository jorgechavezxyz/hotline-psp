"""How big is the art as 4-bit / 8-bit PSP textures?  usage: texstat.py <pack dir>"""
import sys,struct,numpy as np
from concurrent.futures import ProcessPoolExecutor
D=sys.argv[1];m=open(D+'/meta.bin','rb').read();px=np.memmap(D+'/pix.bin',np.uint32);at=4
def I(n=1):
    global at;v=struct.unpack_from('<%di'%n,m,at);at+=4*n;return v
S=[]
for i in range(I()[0]):
    w,h,ox,oy,n,pr,l,t,r,b=I(10);S.append(('s',i,[I(6) for _ in range(n)],w,h,pr))
for i in range(I()[0]):w,h,p=I(3);S.append(('b',i,[(0,0,w,h,p,-1)],w,h,0))
for i in range(I()[0]):
    w,h,p,n,_=I(5);I(7*n);S.append(('f',i,[(0,0,w,h,p,-1)],w,h,0))
def one(s):
    k,i,fr,w,h,pr=s;c=set();a=0;mx=0
    for x,y,fw,fh,p,_ in fr:
        if fw*fh==0:continue
        q=px[p:p+fw*fh];q=np.where(q>>24==0,0,q) if k!='x' else q
        u=np.unique(q);mx=max(mx,len(u));c.update(u.tolist());a+=fw*fh
    return k,i,len(fr),w,h,a,len(c),mx
if __name__=='__main__':
    with ProcessPoolExecutor(6) as ex:R=list(ex.map(one,S,chunksize=16))
    for k in 'sbf':
        q=[r for r in R if r[0]==k];t=lambda f:sum(r[5] for r in q if f(r))/1e6
        print(k,len(q),'Mpx %.1f; <=16 colours %.1f, <=256 %.1f, more %.1f (per frame <=16 %.1f, >256 %.1f)'%(t(lambda r:1),t(lambda r:r[6]<=16),t(lambda r:16<r[6]<=256),t(lambda r:r[6]>256),t(lambda r:r[7]<=16),t(lambda r:r[7]>256)))
    for r in sorted(R,key=lambda r:-r[5])[:25]:print(r)
