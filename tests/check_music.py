"""check_music.py sound.raw metro.wav: the recorded PSP mix against the Mac's effects plus the test tone that should be under them."""
import sys,wave,numpy as np
r=np.fromfile(sys.argv[1],'<i2').reshape(-1,2)[:,0].astype(float);n=len(r);print('recorded %.1f s'%(n/44100))
B=2205;w=np.hanning(B);S=np.abs(np.fft.rfft(r[:n//B*B].reshape(-1,B)*w,B*4));hz=S.argmax(1)*44100/(B*4)
last=None
for i,h in enumerate(hz):
    if S[i].max()<1e5:h=0
    if last is None or abs(h-last)>8:print('%6.2f s: %5.0f Hz'%(i*B/44100,h))
    last=h
# breaks: a pure tone obeys x[n+1]+x[n-1]=2cos(w)x[n]; where only music plays, any jump shows
f=hz[40];k=2*np.cos(2*np.pi*round(f*7.3)/7.3/44100);e=np.abs(r[2:]+r[:-2]-k*r[1:-1]);bad=np.flatnonzero(e>40);g=bad[np.insert(np.diff(bad)>4410,0,True)] if len(bad) else [];print('jumps (effects count too) at s:',np.round(np.array(g)/44100,2)[:40])
# anything besides the tone while no effect plays: loudest other frequency, in dB under the tone
q=np.abs(np.fromfile(sys.argv[2],'<i2',offset=44).reshape(-1,2)).max(1);quiet=[i for i in range(4,n//B-4) if S[i].max()>1e6]
o=[]
for i in quiet:
    s=S[i].copy();p=s.argmax();m=s[p];s[max(0,p-12):p+13]=0;o.append((20*np.log10(s.max()/m),s.argmax()*44100/(B*4),i*B/44100))
o.sort();print('quietest fifth of the pieces: other sound at %.0f dB under the tone, near %.0f Hz'%o[len(o)//10][:2])
