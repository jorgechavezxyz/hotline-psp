"""music.py FOLDER [OUT]: turn the songs of your own copy of the game (.ogg, .mp3 or .wav, any depth) into music for the PSP: OUT/<name>.mp3 and OUT/songs.txt.
Needs ffmpeg. The bit reservoir is off so that a song can start again anywhere without a glitch. songs.txt: name, samples of the song itself, frames in the file."""
import os,re,subprocess,sys,wave
from concurrent.futures import ThreadPoolExecutor
S=sys.argv[1];O=sys.argv[2] if len(sys.argv)>2 else 'data/music';os.makedirs(O,exist_ok=True);G='data/gmx'
want={n.lower():n for d in('objects','scripts') for f in os.listdir(G+'/'+d) for n in re.findall(r'([A-Za-z0-9]+)\.(?:mp3|ogg)',open(G+'/'+d+'/'+f,errors='replace').read())};have={}
for d,_,F in os.walk(S):
    for f in F:
        b,e=os.path.splitext(f)
        if e.lower() in('.ogg','.mp3','.wav') and b.lower() in want:have.setdefault(b.lower(),os.path.join(d,f))
def run(*a):subprocess.run(['ffmpeg','-v','error','-nostdin','-y',*a],check=True)
def frames(b):                                          # every frame has to be a whole MPEG-1 layer 3 frame at 44.1 kHz
    n=at=0
    while at+4<=len(b):
        assert b[at]==255 and b[at+1]&0xfe==0xfa and b[at+2]>>2&3==0,'bad frame at %d'%at;r=(0,32,40,48,56,64,80,96,112,128,160,192,224,256,320)[b[at+2]>>4];at+=144000*r//44100+(b[at+2]>>1&1);n+=1
    return n
def one(k):
    t='%s/%s.tmp.wav'%(O,want[k]);m='%s/%s.mp3'%(O,want[k])
    try:
        run('-i',have[k],'-map','0:a:0','-ar','44100','-ac','2','-c:a','pcm_s16le',t)
        with wave.open(t) as w:n=w.getnframes()
        run('-i',t,'-c:a','libmp3lame','-b:a','160k','-reservoir','0','-write_xing','0','-id3v2_version','0','-write_id3v1','0','-map_metadata','-1','-fflags','+bitexact',m);b=open(m,'rb').read();return '%s %d %d'%(want[k],n,frames(b)),len(b),n
    finally:
        if os.path.exists(t):os.remove(t)
with ThreadPoolExecutor(6) as p:R=list(p.map(one,sorted(have)))
open(O+'/songs.txt','w').write(''.join(r[0]+'\n' for r in R));print('%d songs, %.1f minutes, %.1f MB'%(len(R),sum(r[2] for r in R)/44100/60,sum(r[1] for r in R)/1e6))
print('named in the game but not found:',', '.join(sorted(want[k] for k in want if k not in have)) or 'none')
