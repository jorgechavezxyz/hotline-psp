"""Check a .gmx project for missing files and undefined names. usage: complete.py <project> [git-tree.json]"""
import sys,os,re,json,collections,xml.etree.ElementTree as ET
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import gml
G=sys.argv[1];r=ET.parse(G+'/HotlineMiami.project.gmx').getroot()
tree=json.load(open(sys.argv[2]))['tree'];pre='Source/GameMaker Studio 1.4/';have={t['path'][len(pre):].lower() for t in tree if t['path'].startswith(pre)}
ext={'sprite':'.sprite.gmx','object':'.object.gmx','room':'.room.gmx','sound':'.sound.gmx','background':'.background.gmx','font':'.font.gmx','script':'','path':'.path.gmx'}
names=collections.defaultdict(set)
for k,e in ext.items():
    miss=[];n=0
    for x in r.iter(k):
        if not x.text:continue
        p=x.text.strip().replace('\\','/');n+=1;names[k].add(os.path.basename(p).split('.')[0])
        if (p+e).lower() not in have:miss.append(p)
    print(k,n,'missing',len(miss),miss[:5])
m=0
for p in os.listdir(G+'/sprites'):
    if p.endswith('.gmx'):
        for f in ET.parse(G+'/sprites/'+p).getroot().iter('frame'):
            if ('sprites/'+f.text.replace('\\','/')).lower() not in have:m+=1
print('missing sprite frames',m)
s=0;ms=[]
for p in os.listdir(G+'/sound'):
    if p.endswith('.gmx'):
        d=ET.parse(G+'/sound/'+p).getroot().findtext('data');s+=1
        if ('sound/audio/'+(d or '')).lower() not in have:ms.append(d)
print('sounds',s,'missing audio',ms)
known=set().union(*names.values());use=collections.Counter()
def scan(src):
    try:a=gml.parse(src)
    except Exception:return
    for n in gml.walk(a):
        if n[0] in('id','call') and re.match(r'(spr|obj|rm|snd|scr|fnt|bg|tl)[A-Z]',n[1]) and n[1] not in known:use[n[1]]+=1
for f in os.listdir(G+'/scripts'):scan(open(G+'/scripts/'+f,encoding='utf-8-sig',errors='replace').read())
for f in os.listdir(G+'/objects'):
    for x in ET.parse(G+'/objects/'+f).getroot().iter('string'):scan(x.text or '')
print('undefined resource names used in code',use.most_common(40))
songs=set(re.findall(r'\\([A-Za-z0-9]+)\.(?:mp3|ogg|wma)',' '.join(open(os.path.join(d,f),errors='replace').read() for d in(G+'/scripts',G+'/objects') for f in os.listdir(d))))
ogg={os.path.basename(h).split('.')[0] for h in have if h.endswith(('.ogg','.mp3'))}
print('songs named in code',len(songs),'without a file',sorted(x for x in songs if x.lower() not in ogg))
