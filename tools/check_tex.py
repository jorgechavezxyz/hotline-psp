"""Decode every picture in tex.bin and compare with the originals.  usage: check_tex.py <pack dir> <psp dir>"""
import sys,struct,numpy as np
a=open(sys.argv[1]+'/meta.bin','rb').read();b=open(sys.argv[2]+'/meta.bin','rb').read();px=np.memmap(sys.argv[1]+'/pix.bin',np.uint32,mode='r');T=open(sys.argv[2]+'/tex.bin','rb').read()
ns,nl,np_,nq=struct.unpack_from('<4i',T,4);at=20
S=[struct.unpack_from('<iHHBBBxi',T,at+16*i) for i in range(ns)];at+=16*ns;L=struct.unpack_from('<%di'%nl,T,at);at+=4*nl
P=[struct.unpack_from('<2i',T,at+8*i) for i in range(np_)];at+=8*np_;Q=[struct.unpack_from('<8H',T,at+16*i) for i in range(nq)]
C={}
def sheet(i):
    if i not in C:
        o,W,H,_,_,f,_=S[i];bw=W if f else W//2;h=(H+7)//8;r=np.frombuffer(T,np.uint8,bw*h*8,o).reshape(h,bw//16,8,16).transpose(0,2,1,3).reshape(h*8,bw)
        if not f:r=np.stack([r&15,r>>4],2).reshape(h*8,W)
        C.clear() if len(C)>50 else None;C[i]=r
    return C[i]
at=4;bad=lossy=0;worst=0;block=[];tot=0;split=empty=0
def I(k=1):
    global at;v=struct.unpack_from('<%di'%k,a,at);at+=4*k;return v
def chk(o,w,h):
    global bad,lossy,worst,tot,split,empty
    p=struct.unpack_from('<i',a,o)[0];q=struct.unpack_from('<i',b,o)[0];want=np.array(px[p:p+w*h]).reshape(h,w);got=np.zeros((h,w),np.uint32)
    f,n=P[q];split+=n>1;empty+=n==0;tot+=1
    for x,y,pw,ph,u,v,s,l in Q[f:f+n]:
        k=256 if S[s][5] else 16;got[y:y+ph,x:x+pw]=np.frombuffer(T,np.uint32,k,L[l])[sheet(s)[v:v+ph,u:u+pw]]
    if (got!=want).any():
        d=np.abs(got.view(np.uint8).astype(int)-want.view(np.uint8).astype(int)).mean();worst=max(worst,d);lossy+=1;e=np.abs(got.view(np.uint8).astype(int)-want.view(np.uint8).astype(int)).reshape(h,w,4).mean(2);e=np.pad(e,((0,-h%16),(0,-w%16)));e=e.reshape(e.shape[0]//16,16,-1,16).mean((1,3)).max();block.append(e);bad+=e>6
for _ in range(I()[0]):
    for _ in range(I(10)[4]):o=at;f=I(6);chk(o+16,f[2],f[3])
for _ in range(I()[0]):o=at;f=I(3);chk(o+8,f[0],f[1])
for _ in range(I()[0]):o=at;f=I(5);chk(o+8,f[0],f[1]);I(7*f[3])
print('worst 16x16 block error: %.2f/255'%max(block,default=0));print(tot,'pictures;',tot-lossy,'exact;',lossy,'colour-reduced, worst mean error %.2f/255;'%worst,bad,'bad;',split,'split,',empty,'empty')
