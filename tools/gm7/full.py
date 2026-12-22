import struct,os,re,numpy as np,collections
exec(open(os.path.dirname(os.path.abspath(__file__))+'/seed.py').read().split('for q0 in')[0])
d=np.frombuffer(r,np.uint8)[q:]; pos=((np.arange(len(d))+q)&255).astype(int)
for nm,T in (('inv',inv),('fwd',t)):
    x=((T[d].astype(int)-pos)&255).astype(np.uint8).tobytes(); print(nm,{w:x.count(w) for w in (b'objEnemy',b'scrLook',b'instance_create',b'rmMenu',b'sprPlayer',b'x\x9c',b'BM')})
    open(S+nm+'.bin','wb').write(x)
print('tables equal:',(t==inv).all())
