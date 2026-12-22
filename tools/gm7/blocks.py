import re,zlib,struct,os,collections,pickle,html
S='/private/tmp/claude-501/s/044933620756/scratchpad/gm7/'; x=open(S+'inv.bin','rb').read(); G='data/gmx/'
B=[];i=0
for m in re.finditer(b'x\x9c',x):
    p=m.start()
    if p<i or p<4: continue
    l,=struct.unpack_from('<I',x,p-4)
    if not 8<l<20000000: continue
    try: r=zlib.decompress(x[p:p+l])
    except zlib.error: continue
    i=p+l; B.append((p,l,r))
pickle.dump(B,open(S+'blocks.pkl','wb'))
def kind(r):
    if r[:4]==b'RIFF': return 'wav'
    if all(c in b'\t\r\n' or 32<=c<256 for c in r[:200]) and not any(c==0 for c in r[:200]): return 'text'
    return 'data'
c=collections.Counter(kind(r) for _,_,r in B); print(c)
d=[b for b in B if kind(b[2])=='data']; print([(p,l,len(r),r[:20].hex(),x[p-40:p].hex()) for p,l,r in d[:3]+d[500:502]])
T=re.sub(rb'\s+',b'',x)+b''.join(b'\0'+re.sub(rb'\s+',b'',r) for _,_,r in B if kind(r)=='text')
def test(L):
    h=0;miss=[]
    for n,t in L:
        k=re.sub(r'\s+','',t).encode('latin1','replace')
        if len(k)<8: continue
        if k in T: h+=1
        else: miss.append(n)
    return h,miss
sc=[(f[:-4],open(G+'scripts/'+f,errors='replace').read()) for f in sorted(os.listdir(G+'scripts'))]
h,m=test(sc); print('scripts: same',h,'different or new',len(m)); m=[k for k in m if not k.startswith('Steam')]; print(m)
ob=[]
for f in sorted(os.listdir(G+'objects')):
    for i,q in enumerate(re.findall(r'<string>(.*?)</string>',open(G+'objects/'+f,errors='replace').read(),re.S)): ob.append((f[:-11],html.unescape(q)))
h,m=test(ob); print('object code: same',h,'different or new',len(m),'in',len(set(m)),'objects')
