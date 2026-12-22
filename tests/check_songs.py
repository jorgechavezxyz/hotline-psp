"""check_songs.py <folder with the original songs>: recordings of the song test and of the speed test against the originals."""
import os,re,subprocess,sys,numpy as np
G=os.path.expanduser('~/.config/ppsspp/PSP/GAME/');src=sys.argv[1]
def rec(d):return np.fromfile(G+d+'/sound.raw','<i2').reshape(-1,2)[:,0].astype(np.float32)
def song(n):return np.frombuffer(subprocess.run(['ffmpeg','-v','error','-nostdin','-i',src+'/'+n+'.ogg','-ar','44100','-ac','2','-f','s16le','-'],capture_output=True).stdout,'<i2').reshape(-1,2)[:,0].astype(np.float32)
def find(x,y):                                         # where does piece x start in y, and how alike are they
    n=1<<(len(x)+len(y)).bit_length();c=np.fft.irfft(np.fft.rfft(y,n)*np.conj(np.fft.rfft(x,n)),n)[:len(y)-len(x)+1];e=np.sqrt(np.maximum(np.convolve(y*y,np.ones(1),'same').cumsum(),1));e2=np.concatenate([[0],(y.astype(float)**2).cumsum()]);w=np.sqrt(np.maximum(e2[len(x):]-e2[:-len(x)],1));q=c/(w*np.linalg.norm(x)+1);k=q.argmax();return k,q[k]
if __name__=='__main__':
    r=rec('HOTLINE')
    for m in re.finditer(r'song \d+ (\w+) at sample (\d+)',open('build/run/songs.txt').read()):
        n,a=m[1],int(m[2]);y=song(n);t=np.concatenate([y[-44100*3:],y[:44100*4]]);E=44100*3;x=r[a+13230:a+13230+44100*5//2];k=None
        # the piece before the end, the piece after it, and how far the two are apart from where they should be
        p=[find(x[int(s*44100):int((s+.6)*44100)],t)+(int(s*44100),) for s in(.1,.4,1.8)];v=[float(np.abs(x[int(s*44100):int((s+.6)*44100)]).max()) for s in(.1,.4,1.8)]
        o=[q[0]-q[2] for q in p];print('%-14s alike before %.3f %.3f, after %.3f; joint off by %.1f ms; loudness %d %d %d'%(n,p[0][1],p[1][1],p[2][1],(o[2]-o[1])/44.1,*v))
    r=rec('HMBENCH');y=song('HorseSteppin');print('Metro, start:',[(round(k/44100,2),round(float(q),3)) for k,q in[find(r[int(s*44100):int((s+2)*44100)],y[:44100*80]) for s in(1.2,5,16,26,39)]])
