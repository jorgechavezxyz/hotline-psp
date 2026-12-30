"""data.py: reads data/psp back with code of its own and compares every picture, collision mask, room and sound with data/pack and data/gmx. Ends with "data right" """
import sys,struct,zlib,os,io,wave,re,numpy as np
sys.path.insert(0,'tools')
R=lambda f:open(f,'rb').read()
def z(f):
    b=R(f);n=struct.unpack_from('<I',b)[0];d=zlib.decompressobj();o=d.decompress(b[4:]);assert len(o)==n and d.eof and not d.unused_data,f;return o
M0=R('data/pack/meta.bin');M=z('data/psp/meta.z');T=z('data/psp/tex.z');px=np.fromfile('data/pack/pix.bin',np.uint32)
class C:
    def __init__(s,b):s.b=b;s.at=4
    def I(s,k):v=struct.unpack_from('<%di'%k,s.b,s.at);s.at+=4*k;return v
def meta(b):
    c=C(b);I=c.I;m={}
    m['spr']=[(h:=I(10),[I(6) for _ in range(h[4])]) for _ in range(I(1)[0])]
    m['bg']=[I(3) for _ in range(I(1)[0])];m['font']=[(h:=I(5),[I(9) for _ in range(h[3])]) for _ in range(I(1)[0])];m['snd']=I(I(1)[0]);m['room']=[(I(8),I(96),I(80),I(3)) for _ in range(I(1)[0])];m['tail']=b[c.at:];return m
a,b=meta(M0),meta(M)
assert M0[:4]==M[:4];print('snd',a['snd']==b['snd'],'rooms head',a['room']==b['room'],len(a['room']))
# tex
assert T[:4]==b'HMT2';nS,nP,nC,nT,nH=struct.unpack_from('<5i',T,4);o=24
S=[struct.unpack_from('<iHHBBBBi',T,o+16*i) for i in range(nS)];o+=16*nS;PL=struct.unpack_from('<%di'%nP,T,o);o+=4*nP
PC=[struct.unpack_from('<2i',T,o+8*i) for i in range(nC)];o+=8*nC;PT=[struct.unpack_from('<8H',T,o+16*i) for i in range(nT)];o+=16*nT;H=struct.unpack_from('<%dH'%nH,T,o);o+=2*nH
print('sheets',nS,'pals',nP,'pics',nC,'parts',nT,'hints',nH,'maxW,H',max(s[1] for s in S),max(s[2] for s in S))
D=[]
big={}
for i,s in enumerate(S):
    n=s[1]*s[2]//(1 if s[5] else 2);d=zlib.decompressobj(-15);r=d.decompress(T[s[0]:s[0]+s[7]])
    assert len(r)==n and d.eof and not d.unused_data,i;assert 1<<s[3]>=s[1] and 1<<s[4]>=s[2] and (1<<s[3])<2*s[1] and (1<<s[4])<2*s[2],s;assert s[1]*(1 if s[5] else .5)%16==0 and s[2]%8==0
    bw=s[1] if s[5] else s[1]//2;q=np.frombuffer(r,'u1').reshape(s[2]//8,bw//16,8,16).transpose(0,2,1,3).reshape(s[2],bw)
    if not s[5]:q=np.stack([q&15,q>>4],2).reshape(s[2],s[1])
    D.append(q)
for q in PT:
    k=S[q[6]][5];big.setdefault(q[7],set()).add(k)
print('pal both kinds',sum(len(v)>1 for v in big.values()),'unused pals',nP-len(big),'pal misaligned to 64',sum(p%64 for p in PL)>0)
ends=sorted([(p,p+(1024 if 1 in big.get(i,()) else 64)) for i,p in enumerate(PL)]+[(s[0],s[0]+s[7]) for s in S]);assert ends[0][0]>=o and all(x[1]<=y[0] for x,y in zip(ends,ends[1:])) and ends[-1][1]<=len(T);print('no overlaps')
G={};exact=red=0;w1=0;bad=[]
def pic(n,off,w,h,name):
    global exact,red,w1
    f,k=PC[n];g=np.zeros((h,w),np.uint32);cov=np.zeros((h,w),np.uint8)
    for x,y,pw,ph,u,v,s,p in PT[f:f+k]:
        assert u+pw<=S[s][1] and v+ph<=S[s][2] and x+pw<=w and y+ph<=h
        g[y:y+ph,x:x+pw]=np.frombuffer(T,np.uint32,256 if S[s][5] else 16,PL[p])[D[s][v:v+ph,u:u+pw]];cov[y:y+ph,x:x+pw]+=1
    want=px[off:off+w*h].reshape(h,w)
    if w*h and (cov!=1).any():bad.append((name,'coverage'))
    if (g==want).all():exact+=1
    else:
        e=np.abs(g.view('u1').astype(int)-want.view('u1').astype(int));cols=len(np.unique(want));red+=1
        # colours reduced only where a block had >256
        for x,y,pw,ph,u,v,s,p in PT[f:f+k]:
            wb=want[y:y+ph,x:x+pw]
            if len(np.unique(wb))<=256 and (g[y:y+ph,x:x+pw]!=wb).any():bad.append((name,'wrong though <=256'))
        w1=max(w1,e.mean());
        if e.mean()>3 or e.max()>60:big_e.append((name,round(e.mean(),2),int(e.max()),cols))
big_e=[];n=0
for i,((h,f),(h2,f2)) in enumerate(zip(a['spr'],b['spr'])):
    assert h==h2,i
    for j,(x,y) in enumerate(zip(f,f2)):assert x[:4]==y[:4] and y[4]==n,(i,j);pic(n,x[4],x[2],x[3],'spr%d.%d'%(i,j));n+=1
for i,(x,y) in enumerate(zip(a['bg'],b['bg'])):assert x[:2]==y[:2] and y[2]==n;pic(n,x[2],x[0],x[1],'bg%d'%i);n+=1
for i,((h,f),(h2,f2)) in enumerate(zip(a['font'],b['font'])):assert h[:2]==h2[:2] and h[3:]==h2[3:] and f==f2 and h2[2]==n;pic(n,h[2],h[0],h[1],'font%d'%i);n+=1
print('pictures',n,nC,'exact',exact,'reduced',red,'worst mean',round(w1,2),'bad',bad[:9],len(bad));print('large error',len(big_e),big_e[:12])
# masks
t0=a['tail'];n0=struct.unpack_from('<i',t0)[0];m0=t0[4:];t=b['tail'];neg,n1=struct.unpack_from('<2i',t);mk=t[8:];assert n0==len(m0) and neg==-1 and n1==len(mk);c=0;mb=0;raw=set();zl=set()
for (h,f),(h2,f2) in zip(a['spr'],b['spr']):
    for x,y in zip(f,f2):
        if x[5]<0:assert y[5]<0;continue
        k=(x[2]+7)//8*x[3];l=mk[y[5]]|mk[y[5]+1]<<8;r=mk[y[5]+2:y[5]+2+(l or k)];r=zlib.decompressobj(-15).decompress(r) if l else r
        (zl if l else raw).add(y[5]);c+=1;mb+=r!=m0[x[5]:x[5]+k]
print('masks',c,'bad',mb,'stored raw',len(raw),'packed',len(zl))
# rooms
rz=R('data/psp/rooms.z');nr=struct.unpack_from('<I',rz)[0];R0=R('data/pack/rooms.bin');rbad=0;big=0
for i in range(nr):
    o,l=struct.unpack_from('<2I',rz,4+8*i);r=zlib.decompress(rz[o:o+l]) if l else b'';at,ni,nt=a['room'][i][3];rbad+=r!=R0[at:at+28*ni+36*nt];big=max(big,len(r))
print('rooms',nr,'bad',rbad,'largest',big,'last end ok',o+l==len(rz))
# hints
i=0;rm=[];hb=0
while i+1<nH and H[i+1]:rm.append(H[i]);hb+=any(k>=nS for k in H[i+2:i+2+H[i+1]]);i+=2+H[i+1]
sz=lambda k:S[k][1]*S[k][2]//(1 if S[k][5] else 2)
print('hint rooms',len(rm),'dupes',len(rm)-len(set(rm)),'max',max(rm) if rm else 0,'of',nr,'bad sheets',hb,'left',nH-i,'table lines',len(R('tools/art_hints.txt').split(b'\n'))-2)

assert not bad and not rbad and not mb and not hb and (not nH or (rm and max(rm)<nr)) and c==8826 and exact+red==n and red<=10 and not big_e,'pictures, masks, rooms or hints differ'

# sounds
import wave,project,sounds
P=project.Project('data/gmx');N=P.res['sound'];b=open('data/psp/sound.z','rb').read();n=struct.unpack_from('<I',b)[0];b=zlib.decompress(b[4:]);assert len(b)==n
m,ns,np_=struct.unpack_from('<4s2I',b);assert m==b'HMS2' and ns==len(N);tab=[struct.unpack_from('<4I',b,12+16*i) for i in range(ns)];o=12+16*ns;pt=struct.unpack_from('<%dI'%(np_+1),b,o);o+=4*(np_+1)
nxt=0;worst=[];tiny=[]
for name,(at,k,c,v) in zip(N,tab):
    assert at==nxt;w=wave.open('data/gmx/sound/audio/'+name+'.wav');x=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,w.getnchannels()).T;r=w.getframerate()
    need=((k*c+1)//2);np1=-(-need//4096);nxt+=np1;d=b''.join(zlib.decompressobj(-15).decompress(b[o+pt[q]:o+pt[q+1]]) for q in range(at,at+np1));assert len(d)==need,(name,len(d),need)
    a=np.frombuffer(d,'u1');nb=np.stack([a&15,a>>4],1).ravel();chs=[nb[i::c][:k] for i in range(c)] if c==2 else [nb[:k]]
    exp=w.getnframes()*44100//r
    err=[]
    for ci,q in enumerate(chs):
        p=i=0;out=np.zeros(k,int)
        for j,cc in enumerate(q.tolist()):
            s=sounds.STEP[i];z=(s>>3)+(s if cc&4 else 0)+(s>>1 if cc&2 else 0)+(s>>2 if cc&1 else 0);p=max(-32768,min(32767,p-z if cc&8 else p+z));i=max(0,min(88,i+sounds.MOVE[cc&7]));out[j]=p
        src=x[ci] if r==44100 else np.interp(np.arange(k)*r/44100,np.arange(x.shape[1]),x[ci])
        e=out-src[:k];rm=np.sqrt((e**2).mean());sg=np.sqrt((src[:k].astype(float)**2).mean());err.append((round(20*np.log10(sg/max(rm,1e-9)),1) if sg else 99))
    vol=float(re.search(r'<volume>([0-9.]+)</volume>',open('data/gmx/sound/'+name+'.sound.gmx').read()).group(1))
    if k!=exp or v!=round(vol*4096):raise SystemExit('FAILED: length or volume of '+name)
    if c<x.shape[0]:
        dd=np.abs(x[0].astype(int)-x[1]).max();
        if dd:tiny.append((name,int(dd)))
    worst.append((min(err),name,k,c,r))
assert nxt==np_;worst.sort();print(ns,'sounds',np_,'pieces; lowest SNR dB',worst[:8]);print('merged stereo with a difference:',tiny);print('rates',{w[4] for w in worst})

assert worst[0][0]>13,'FAILED: a sound is wrong';print('data right')
