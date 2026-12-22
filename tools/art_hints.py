"""art_hints.py: writes tools/art_hints.txt, the picture sheets each room wants soon, so the PSP can unpack them in spare time (runtime/gfx_ge.cpp, artIdle). Numbers only; a wrong or missing hint costs a little time, never a picture.
Needed again only when tools/psp_art.py or the game's pictures change (the first line holds the number of sheets).
  art_hints.py --patch COPY/runtime/gfx_ge.cpp      in a scratch copy of the project: log what is drawn; then ./build_psp.sh there and replay the recordings with it (BENCH=COPY/build/psp/HMBENCH ./run_ppsspp.sh ...)
  art_hints.py LOG...                               make the list from those logs"""
import collections,os,statistics,struct,sys,zlib
H=os.path.dirname(os.path.abspath(__file__))
if sys.argv[1]=='--patch':
    t=open(sys.argv[2]).read();a='static inline uint8_t* pixels(const Sheet& h) { int k = &h - sheets;';assert t.count(a)==1
    open(sys.argv[2],'w').write(t.replace(a,'''static void trace(int k) { static std::vector<char> seen(4096); static int room = -1, at; if ((int)R.room != room) { room = (int)R.room; at = frameNo; std::fill(seen.begin(), seen.end(), 0); pspLog("H %d\\\\n", room); } if (seen[k]) return; seen[k] = 1; pspLog("U %d %d\\\\n", frameNo - at, k); }
'''+a+' trace(k);'));sys.exit()
b=zlib.decompress(open(H+'/../data/psp/tex.z','rb').read()[4:]);n=struct.unpack_from('<i',b,4)[0];S=[struct.unpack_from('<iHHBB',b,24+16*i) for i in range(n)];size=[s[1]*s[2] for s in S]
fmt=[b[24+16*i+10] for i in range(n)];size=[s if f else s//2 for s,f in zip(size,fmt)]
late=collections.defaultdict(lambda:collections.defaultdict(list));early=collections.defaultdict(collections.Counter);after=collections.defaultdict(collections.Counter)
for f in sys.argv[1:]:
    r=-1
    for l in open(f,errors='replace'):
        w=l.split()
        if len(w)==2 and w[0]=='H':
            q=int(w[1]);after[r][q]+=1;r=q
        elif len(w)==3 and w[0]=='U':
            t,k=int(w[1]),int(w[2])
            if t>2:late[r][k].append(t)
            else:early[r][k]+=1
out=[]
for r in sorted(set(late)|set(after)):
    if r<0:continue
    L=[];full=0
    def add(k):
        global full
        if k not in L and k not in early[r] and full+size[k]<=1536<<10:L.append(k);full+=size[k]
    for k in sorted(late[r],key=lambda k:statistics.median(late[r][k])):add(k)
    for q,_ in after[r].most_common(3):
        for k,_ in early[q].most_common():add(k)
    if L:out.append(' '.join(map(str,[r]+L)))
open(H+'/art_hints.txt','w').write('%d\n'%n+'\n'.join(out)+'\n');print('%d rooms, %d hints'%(len(out),sum(len(o.split())-1 for o in out)))
