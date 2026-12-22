"""sounds.py [gmx] [out]: the game's sound effects as one file (size + zlib, see runtime/pack.cpp), 44.1 kHz IMA ADPCM (4 bits per sample), in the order of the project. Read by runtime/mixer.cpp."""
import os,re,struct,sys,wave,zlib
from multiprocessing import Pool
import numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
STEP=[7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
MOVE=[-1,-1,-1,-1,2,4,6,8]
def encode(x):                                          # -> nibbles; what the decoder will hold is tracked, so errors do not add up
    p=i=0;out=bytearray(len(x))
    for k,v in enumerate(x.tolist()):
        s=STEP[i];d=v-p;c=0
        if d<0:c=8;d=-d
        q=s>>3
        if d>=s:c|=4;d-=s;q+=s
        if d>=s>>1:c|=2;d-=s>>1;q+=s>>1
        if d>=s>>2:c|=1;q+=s>>2
        p=p-q if c&8 else p+q;p=-32768 if p<-32768 else 32767 if p>32767 else p;i+=MOVE[c&7];i=0 if i<0 else 88 if i>88 else i;out[k]=c
    return np.frombuffer(bytes(out),'u1')
def load(f):                                            # -> channels x samples at 44.1 kHz; two equal channels become one
    with wave.open(f) as w:a=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,w.getnchannels()).T;r=w.getframerate();assert w.getsampwidth()==2,f
    if len(a)==2 and np.abs(a[0].astype(int)-a[1]).mean()<=.01*np.abs(a.astype(int)).mean():a=a[:1]
    if r!=44100:n=a.shape[1]*44100//r;t=np.arange(n)*r/44100;a=np.array([np.interp(t,np.arange(a.shape[1]),c) for c in a]).round().astype('<i2')
    return a
def one(f):
    a=load(f);n=[encode(c) for c in a]
    if len(n)==2:b=n[0]|n[1]<<4
    else:q=np.append(n[0],np.zeros(len(n[0])&1,'u1'));b=q[::2]|q[1::2]<<4
    return len(a),a.shape[1],b.astype('u1').tobytes()
def main():
    import project;G=sys.argv[1] if len(sys.argv)>1 else 'data/gmx';out=sys.argv[2] if len(sys.argv)>2 else 'data/psp/sound.z';N=project.Project(G).res['sound']
    with Pool(6) as p:R=p.map(one,[G+'/sound/audio/'+n+'.wav' for n in N],1)
    h=b'';tab=[];pk=bytearray();P=4096;at=0             # every 4 KB deflated on its own: a PSP with little memory unpacks only what it plays
    for n,(c,k,b) in zip(N,R):
        v=float(re.search(r'<volume>([0-9.]+)</volume>',open(G+'/sound/'+n+'.sound.gmx').read()).group(1));h+=struct.pack('<IIII',len(tab),k,c,round(v*4096))
        for q in range(0,len(b),P):z=zlib.compress(b[q:q+P],9)[2:-4];tab.append(len(pk));pk+=z
        at+=len(b)
    os.makedirs(os.path.dirname(out),exist_ok=True);tab.append(len(pk));b=struct.pack('<4s2I',b'HMS2',len(R),len(tab)-1)+h+struct.pack('<%dI'%len(tab),*tab)+bytes(pk)+bytes(8);z=struct.pack('<I',len(b))+zlib.compress(b,9);open(out,'wb').write(z);print('sound.z %.2f MB (%.2f unpacked), %d sounds, %d in stereo'%(len(z)/1e6,at/1e6,len(R),sum(r[0]==2 for r in R)))
if __name__=='__main__':main()
