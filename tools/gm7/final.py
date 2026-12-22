import struct,zlib,pickle,numpy as np,os,re,collections,hashlib,html,difflib
from PIL import Image
S='/private/tmp/claude-501/s/044933620756/scratchpad/gm7/'; x=open(S+'inv.bin','rb').read(); G='data/gmx/'; B=pickle.load(open(S+'blocks.pkl','rb'))
src={f[:-4]:open(G+'scripts/'+f,errors='replace',newline='').read().replace('\r\n','\n') for f in os.listdir(G+'scripts')}
raw={}
for n in src:
    i=x.find(struct.pack('<I',len(n))+n.encode()+b'\x90\x01\0\0')
    if i<0: continue
    i+=8+len(n); l,=struct.unpack_from('<I',x,i)
    try: raw[n]=zlib.decompress(x[i+4:i+4+l])[4:]
    except zlib.error: pass
print('scripts stored in the exe that the project has:',len(raw),'of',len(src))
# letter key: vote over all scripts whose length (with or without \r) fits
V=collections.defaultdict(collections.Counter)
for n,r in raw.items():
    for t in (src[n],src[n].replace('\n','\r\n'),src[n].rstrip('\n'),src[n].rstrip('\n').replace('\n','\r\n')):
        if len(t)==len(r):
            for a,b in zip(r,t.encode('latin1','replace')): V[a][b]+=1
            break
key={a:c.most_common(1)[0][0] for a,c in V.items()}; print('letters in key',len(key),'agreement %.4f'%(sum(c.most_common(1)[0][1] for c in V.values())/max(1,sum(sum(c.values()) for c in V.values()))))
ex={n:bytes(key.get(b,63) for b in r).decode('latin1') for n,r in raw.items()}
sq=lambda t:re.sub(r'\s+','',t)
same=[n for n in ex if sq(ex[n])==sq(src[n])]; diff=[n for n in ex if n not in same]; print('scripts identical',len(same),'different',len(diff)); 
print(sorted(((round(difflib.SequenceMatcher(None,sq(ex[n])[:4000],sq(src[n])[:4000],autojunk=False).ratio(),2),n) for n in diff[:80])))
print('not in exe:',sorted(set(n for n in src if n not in raw and not n.startswith('Steam'))))
open(S+'scrLook.txt','w').write(ex.get('scrLook',''))
E=set(); n=0
def H(a): a=a.copy(); a[a[...,3]==0]=0; return (a.shape[1],a.shape[0],hashlib.md5(a.tobytes()).hexdigest())
for p,l,r in B:
    w,h=struct.unpack_from('<II',x,p-12)
    if w*h*4==len(r): n+=1; a=np.frombuffer(r,np.uint8).reshape(h,w,4); E.add(H(a[...,[2,1,0,3]].copy()))
bad=[]; tot=0
for d in ('sprites/images','background/images'):
    for f in sorted(os.listdir(G+d)):
        if f.endswith('.png'): tot+=1; a=np.asarray(Image.open(G+d+'/'+f).convert('RGBA')); H(a) in E or bad.append((f,a.shape[1],a.shape[0]))
c=collections.Counter(re.sub(r'_\d+\.png$','',f) for f,*_ in bad); print('pictures: identical',tot-len(bad),'of',tot,'; missing in',len(c),'sprites:',c.most_common(60))
