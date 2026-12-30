"""Turn data/pack into PSP files: 4- and 8-bit swizzled texture sheets.  usage: export_psp.py <pack dir> <out dir>
tex.bin: 'HMT1', counts, sheets, palettes, pictures, parts, then data. Derived from the game: never publish."""
import sys,os,struct,shutil,numpy as np
from concurrent.futures import ProcessPoolExecutor
from PIL import Image
D,O=sys.argv[1:3];MAX=512
px=np.memmap(D+'/pix.bin',np.uint32,mode='r')
def shelves(R,W):                                     # R: (w,h) list -> positions per sheet
    order=sorted(range(len(R)),key=lambda i:(-R[i][1],-R[i][0]));pos={};sh=0;x=y=hh=0;H=[0]
    for i in order:
        w,h=R[i]
        if x+w>W:x=0;y+=hh;hh=0
        if y+h>MAX:sh+=1;x=y=hh=0;H.append(0)
        pos[i]=(sh,x,y);x+=w+1;hh=max(hh,h+1);H[sh]=max(H[sh],y+h)
    return pos,H
def swizzle(a):                                       # a: bytes, width a multiple of 16, height a multiple of 8
    h,w=a.shape;return a.reshape(h//8,8,w//16,16).transpose(0,2,1,3).tobytes()
def work(pics):                                       # pictures of one sprite -> sheets, palettes, parts
    A=[np.array(px[p:p+w*h]).reshape(h,w) for w,h,p in pics]
    U=[np.unique(a) for a in A if a.size];allc=np.unique(np.concatenate(U)) if U else np.zeros(1,np.uint32)
    pals=[];groups={}                                 # fmt -> [(picture, x, y, index array, palette)]
    def pal(c):
        c=tuple(int(v) for v in c);n=16 if len(c)<=16 else 256;c+=(0,)*(n-len(c))
        if c not in pals:pals.append(c)
        return pals.index(c)
    lossy=0
    for i,a in enumerate(A):
        if not a.size:continue
        def cut(x,y,w,h):                             # too many colours: blocks with a palette each
            nonlocal lossy
            b=a[y:y+h,x:x+w];c=allc if len(allc)<=256 else np.unique(b)
            if w>MAX or h>MAX or (len(c)>256 and max(w,h)>64):
                if w>=h:n=(w//2+15)//16*16;cut(x,y,n,h);cut(x+n,y,w-n,h)
                else:n=(h//2+15)//16*16;cut(x,y,w,n);cut(x,y+n,w,h-n)
                return
            if len(c)>256:                            # photos and gradients: best 256 colours of this block
                q=Image.fromarray(np.ascontiguousarray(b).view(np.uint8).reshape(b.shape+(4,)),'RGBA').quantize(256,Image.FASTOCTREE,dither=Image.Dither.NONE)
                ix=np.array(q);t=np.ascontiguousarray(np.frombuffer(q.palette.tobytes(),np.uint8).reshape(-1,4)[:256]).view(np.uint32).ravel();c=np.zeros(256,np.uint32);c[:len(t)]=t;lossy+=b.size
            else:ix=np.searchsorted(c,b).astype(np.uint8)
            groups.setdefault(0 if len(c)<=16 else 1,[]).append((i,x,y,ix,pal(c)))
        cut(0,0,a.shape[1],a.shape[0])
    sheets=[];parts=[]
    for f,g in sorted(groups.items()):
        key={};uniq=[];ref=[]
        for q in g:
            b=(q[3].shape,q[3].tobytes())
            if b not in key:key[b]=len(uniq);uniq.append(q[3])
            ref.append(key[b])
        R=[(u.shape[1],u.shape[0]) for u in uniq];best=None
        for lw in range(5 if f==0 else 4,10):
            W=1<<lw
            if W<max(r[0] for r in R):continue
            pos,H=shelves(R,W);cost=sum((h+7)//8*8*W for h in H)+len(H)*2048
            if best is None or cost<best[0]:best=(cost,W,pos,H)
        _,W,pos,H=best;S=[np.zeros(((h+7)//8*8,W),np.uint8) for h in H]
        for i,u in enumerate(uniq):s,x,y=pos[i];S[s][y:y+u.shape[0],x:x+u.shape[1]]=u
        base=len(sheets)
        for a in S:sheets.append((f,W,a.shape[0],swizzle(a if f else(a[:,0::2]|a[:,1::2]<<4))))
        for q,r in zip(g,ref):s,x,y=pos[r];parts.append((q[0],q[1],q[2],q[3].shape[1],q[3].shape[0],x,y,base+s,q[4]))
    return sheets,pals,parts,len(pics),lossy
def pack(O,m):                                        # meta.z, tex.z: size + zlib; rooms.z: every room on its own (runtime/pack.cpp)
    import zlib
    for n,b in(('meta',packMasks(m)),('tex',packTex(open(O+'/tex.bin','rb').read()))):open(O+'/'+n+'.z','wb').write(struct.pack('<I',len(b))+zlib.compress(b,9))
    os.remove(O+'/tex.bin');raw=open(D+'/rooms.bin','rb').read();at=roomsAt(m);R=[zlib.compress(raw[a:a+n],9) for a,n in at];o=4+8*len(R);ix=[]
    for b in R:ix.append((o,len(b)));o+=len(b)
    open(O+'/rooms.z','wb').write(struct.pack('<I',len(R))+b''.join(struct.pack('<2I',*q) for q in ix)+b''.join(R))
    for name in ('lang','ach'):
        lf=D+'/'+name+'.bin'
        if os.path.exists(lf):
            b=open(lf,'rb').read();open(O+'/'+name+'.z','wb').write(struct.pack('<I',len(b))+zlib.compress(b,9));print('%s %.2f MB'%(name,os.path.getsize(O+'/'+name+'.z')/1e6))
        elif os.path.exists(O+'/'+name+'.z'): os.remove(O+'/'+name+'.z')
    for n in('meta','rooms'):
        if os.path.exists(O+'/'+n+'.bin'):os.remove(O+'/'+n+'.bin')
    print('packed: '+', '.join('%s %.2f MB'%(n,os.path.getsize(O+'/'+n+'.z')/1e6) for n in('meta','rooms','tex')))
def packTex(b):                                       # 'HMT2': tables and palettes as they are, every sheet deflated on its own (Sheet: place, then packed size in the last field), so the PSP can keep all of them and unpack what it draws
    import zlib
    nS,nP,nC,nT=struct.unpack_from('<4i',b,4);o=20;S=[list(struct.unpack_from('<iHHBBBBi',b,o+16*i)) for i in range(nS)];o+=16*nS;pals=struct.unpack_from('<%di'%nP,b,o);o+=4*nP;rest=b[o:o+8*nC+16*nT];big=[0]*nP
    for i in range(nT):
        q=struct.unpack_from('<8H',rest,8*nC+16*i)
        if S[q[6]][5]:big[q[7]]=1
    L=open(os.path.dirname(os.path.abspath(__file__))+'/art_hints.txt').read().split('\n');H=[]                      # which sheets a room will want soon (tools/art_hints.py); made for another set of sheets it is left out
    if int(L[0].split()[0])==nS:
        for l in L[1:]:
            v=[int(x) for x in l.split()]
            if len(v)>1:H+=[v[0],len(v)-1]+v[1:]
    else:print('art_hints.txt is for other pictures: left out')
    H+=[0]*(len(H)%2);base=(20+4+16*nS+4*nP+len(rest)+2*len(H)+63)&~63;out=bytearray();np=[]
    for i,p in enumerate(pals):np.append(base+len(out));out+=b[p:p+(1024 if big[i] else 64)]
    for s in S:z=zlib.compress(b[s[0]:s[0]+s[1]*s[2]//(1 if s[5] else 2)],9)[2:-4];s[0]=base+len(out);s[7]=len(z);out+=z
    h=b'HMT2'+struct.pack('<5i',nS,nP,nC,nT,len(H))+b''.join(struct.pack('<iHHBBBBi',*s) for s in S)+struct.pack('<%di'%nP,*np)+rest+struct.pack('<%dH'%len(H),*H)
    return h+bytes(base-len(h))+bytes(out)+bytes(8)
def packMasks(m):                                     # collision masks: -1, size, then every mask as its packed size (0: stored as it is) and data; a frame's mask becomes the place in there
    import zlib
    m=bytearray(m);at=4;fr=[]
    def I(k=1):
        nonlocal at;v=struct.unpack_from('<%di'%k,m,at);at+=4*k;return v
    for _ in range(I()[0]):
        for _ in range(I(10)[4]):fr.append(at);I(6)
    I(3*I()[0])
    for _ in range(I()[0]):I(9*I(5)[3])
    I(I()[0])
    for _ in range(I()[0]):I(8+96+80+3)
    tail=at;n=I()[0];d=bytes(m[at:at+n]);assert at+n==len(m);out=bytearray();known={}
    for o in fr:
        w,h=struct.unpack_from('<2i',m,o+8);k=struct.unpack_from('<i',m,o+20)[0]
        if k<0:continue
        s=(w+7)//8*h;q=known.get((k,s))
        if q is None:
            r=d[k:k+s];z=zlib.compress(r,9)[2:-4];q=known[k,s]=len(out);assert len(r)==s and len(z)<65536;out+=struct.pack('<H',0 if len(z)>=s else len(z))+(r if len(z)>=s else z)
        struct.pack_into('<i',m,o+20,q)
    out+=bytes(8);print('collision masks: %d, %.2f -> %.2f MB'%(len(known),n/1e6,len(out)/1e6));return bytes(m[:tail])+struct.pack('<2i',-1,len(out))+bytes(out)
def roomsAt(m):
    at=4
    def I(k=1):
        nonlocal at;v=struct.unpack_from('<%di'%k,m,at);at+=4*k;return v
    for _ in range(I()[0]):I(6*I(10)[4])
    I(3*I()[0])
    for _ in range(I()[0]):I(9*I(5)[3])
    I(I()[0]);out=[]
    for _ in range(I()[0]):I(8+96+80);a,i,t=I(3);out.append((a,28*i+36*t))
    return out
def main():
    m=bytearray(open(D+'/meta.bin','rb').read());at=4;jobs=[];n=0
    def I(k=1):
        nonlocal at;v=struct.unpack_from('<%di'%k,m,at);at+=4*k;return v
    def fix(o,w,h):                                   # replace a pixel offset by a picture number
        nonlocal n;p=struct.unpack_from('<i',m,o)[0];struct.pack_into('<i',m,o,n);n+=1;return w,h,p
    for _ in range(I()[0]):
        k=I(10)[4];j=[]
        for _ in range(k):o=at;f=I(6);j.append(fix(o+16,f[2],f[3]))
        jobs.append(j)
    for _ in range(I()[0]):o=at;f=I(3);jobs.append([fix(o+8,f[0],f[1])])
    for _ in range(I()[0]):o=at;f=I(5);jobs.append([fix(o+8,f[0],f[1])]);I(9*f[3])
    with ProcessPoolExecutor(6) as ex:R=list(ex.map(work,jobs,chunksize=16))
    sheets=[];pals={};P=[];pics=[];lossy=0
    for sh,pl,pt,k,lo in R:
        b=len(sheets);sheets+=sh;ids=[pals.setdefault(q,len(pals)) for q in pl];lossy+=lo
        for i in range(k):q=[x for x in pt if x[0]==i];pics.append((len(P),len(q)));P+=[(x[1],x[2],x[3],x[4],x[5],x[6],b+x[7],ids[x[8]]) for x in q]
    os.makedirs(O,exist_ok=True);PL=list(pals);head=20+16*len(sheets)+4*len(PL)+8*len(pics)+16*len(P);off=(head+63)&~63;blob=[];po=[];so=[]
    def put(b):
        nonlocal off;o=off;b+=bytes(-len(b)%64);blob.append(b);off+=len(b);return o
    for q in PL:po.append(put(struct.pack('<%dI'%len(q),*q)))
    lg=lambda v:max(0,int(v-1).bit_length())
    for f,W,H,b in sheets:so.append((put(b),W,H,lg(W),lg(H),f,0))
    with open(O+'/tex.bin','wb') as F:
        F.write(b'HMT1'+struct.pack('<4i',len(sheets),len(PL),len(pics),len(P))+b''.join(struct.pack('<iHHBBBxi',*s) for s in so)+struct.pack('<%di'%len(po),*po)+b''.join(struct.pack('<2i',*q) for q in pics)+b''.join(struct.pack('<8H',*q) for q in P));F.write(bytes(-F.tell()%64));[F.write(b) for b in blob]
    pack(O,bytes(m))
    print('tex.bin %.1f MB: %d sheets, %d palettes, %d pictures, %d parts; reduced to 256 colours: %.2f Mpx'%(off/1e6,len(sheets),len(PL),len(pics),len(P),lossy/1e6))
if __name__=='__main__':main()
