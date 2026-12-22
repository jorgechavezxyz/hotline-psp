import struct,os,numpy as np,zlib
S=os.path.dirname(os.path.abspath(__file__))+'/'; r=open(S+'raw.bin','rb').read(); bee,man=struct.unpack_from('<II',r,0); at=8+4*bee; seed,=struct.unpack_from('<I',r,at); q=at+4+4*man; print('seed',seed,'data at',q, struct.unpack_from('<4I',r,at-8), r[q:q+24].hex())
def table(seed):
    a=6+seed%250; b=seed//250; t=list(range(256))
    for i in range(1,10001): j=1+(i*a+b)%254; t[j],t[j+1]=t[j+1],t[j]
    inv=[0]*256
    for i,x in enumerate(t): inv[x]=i
    return np.array(t,np.uint8),np.array(inv,np.uint8)
t,inv=table(seed)
for q0 in (q,q+1):
  d=np.frombuffer(r,np.uint8)[q0:]; pos=(np.arange(len(d))&255).astype(np.uint8)
  for nm,T in (('inv',inv),('fwd',t)):
    for off in range(256):
        for sg in (1,-1):
            x=(T[d[:64]].astype(int)-sg*(np.arange(64)+off))&255; z=x.astype(np.uint8).tobytes(); 
            if z.count(0)>18: print(q0,nm,off,sg,z.hex(),struct.unpack_from('<8I',z))
