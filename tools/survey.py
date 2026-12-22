"""Survey a GameMaker: Studio 1.x .gmx project for a PSP port. usage: survey.py <project dir>"""
import sys,os,re,glob,collections,json
import xml.etree.ElementTree as ET
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import gml
R=sys.argv[1];C=collections.Counter
def files(d,e):return {os.path.basename(p)[:-len(e)]:p for p in glob.glob(os.path.join(R,d,'*'+e))}
code={};errs=[]
def add(key,src):
    try:code[key]=gml.parse(src)
    except (gml.GMLError,IndexError) as x:errs.append((key,str(x)));code[key]=('block',[])
for n,p in files('scripts','.gml').items():add(('script',n,''),open(p,encoding='utf-8-sig',errors='replace').read())
obj={};dnd=C();ET_={0:'create',1:'destroy',2:'alarm',3:'step',4:'collision',5:'keyboard',6:'mouse',7:'other',8:'draw',9:'keypress',10:'keyrelease',11:'trigger'}
for n,p in files('objects','.object.gmx').items():
    r=ET.parse(p).getroot();o=dict(sprite=r.findtext('spriteName'),parent=r.findtext('parentName'),mask=r.findtext('maskName'),solid=r.findtext('solid')!='0',ev={});obj[n]=o
    for e in r.iter('event'):
        k=(ET_[int(e.get('eventtype'))],e.get('enumb') or e.get('ename'))
        for j,a in enumerate(e.iter('action')):
            if a.findtext('kind')=='7' or a.findtext('id')=='603':
                key=('obj',n,'%s.%s#%d'%(k[0],k[1],j));add(key,''.join(x.findtext('string') or '' for x in a.iter('argument')))
            else:
                fn=a.findtext('functionname');dnd[fn or 'kind%s'%a.findtext('kind')]+=1;key=('dnd',n,'%s#%d'%(k[0],j));code[key]=('block',[])
            o['ev'].setdefault(k,[]).append(key)
rooms={}
for n,p in files('rooms','.room.gmx').items():
    r=ET.parse(p).getroot();add(('room',n,''),r.findtext('code') or '')
    ins=[i.get('objName') for i in r.iter('instance')]
    for i,x in enumerate(r.iter('instance')):
        if x.get('code'):add(('inst',n,str(i)),x.get('code'))
    v=[(x.get('wview'),x.get('hview')) for x in r.iter('view') if x.get('visible')=='-1']
    rooms[n]=dict(w=int(r.findtext('width')),h=int(r.findtext('height')),ins=ins,tiles=[(int(t.get('w')),int(t.get('h')),t.get('depth')) for t in r.iter('tile')],view=v)
spr={}
for n,p in files('sprites','.sprite.gmx').items():
    r=ET.parse(p).getroot();spr[n]=(int(r.findtext('width')),int(r.findtext('height')),len(list(r.iter('frame'))),r.findtext('colkind'),r.findtext('sepmasks'))
scripts={k[1] for k in code if k[0]=='script'}
calls=C();ids=C();strv=collections.defaultdict(set);allv=set();dotv=C();withs=C()
for k,a in code.items():
    for n in gml.walk(a):
        if n[0]=='call':calls[n[1]]+=1
        elif n[0]=='id':ids[n[1]]+=1
        elif n[0]=='with':withs[str(n[1][1])]+=1
        elif n[0]=='asg':
            t=n[2]
            while t[0]=='idx':t=t[1]
            nm=t[1] if t[0]=='id' else t[2] if t[0]=='dot' else None
            allv.add(nm)
            def strish(e):
                if e[0]=='str':return True
                if e[0]=='bin' and e[1]=='+':return strish(e[2]) or strish(e[3])
                return e[0]=='call' and (e[1].startswith('string') and e[1] not in('string_length','string_pos','string_width','string_height','string_count') or e[1] in('chr','ini_read_string','file_text_read_string','keyboard_string'))
            strv[nm].add('s' if strish(n[3]) else 'n')
bi={c:v for c,v in calls.items() if c not in scripts}
print('CODE units %d, parse errors %d'%(len(code),len(errs)));[print('  ERR',e) for e in errs[:40]]
print('AST nodes',sum(1 for a in code.values() for _ in gml.walk(a)));print('DND actions',dict(dnd))
print('user scripts called',len(scripts&set(calls)),'of',len(scripts),'| distinct builtins',len(bi),'calls',sum(bi.values()))
print('BUILTINS',sorted(bi.items(),key=lambda x:-x[1]))
print('assigned names',len(allv),'string-only',sum(v=={'s'} for v in strv.values()),'mixed',[k for k,v in strv.items() if len(v)==2])
print('with targets',withs.most_common(12))
# events
def chain(o):
    while o in obj:yield o;o=obj[o]['parent']
def evs(o):
    s={}
    for x in chain(o):
        for k,v in obj[x]['ev'].items():s.setdefault(k,v)
    return s
print('EVENT kinds',C(k[0] for o in obj.values() for k in o['ev']).most_common())
# reach
refs={}
def names(keys):
    out=set();st=list(keys);seen=set()
    while st:
        k=st.pop()
        if k in seen or k not in code:continue
        seen.add(k)
        for n in gml.walk(code[k]):
            if n[0] in('id','call'):
                out.add(n[1])
                if n[1] in scripts:st.append(('script',n[1],''))
    return out
for o in obj:refs[o]=names([k for v in evs(o).values() for k in v])
kids=collections.defaultdict(set)
for o in obj:
    for a in chain(o):kids[a].add(o)
def sp(names_):return {n for n in names_ if n in spr}
def mb(S):return sum(spr[s][0]*spr[s][1]*spr[s][2] for s in S)/1048576
rows=[]
for n,r in rooms.items():
    S={obj[o]['sprite'] for o in r['ins'] if o in obj}&set(spr)
    D=set(S)
    for o in set(r['ins']):
        if o in refs:D|=sp(refs[o])
    E=sum('objEnemy' in chain(o) or any('Enemy' in c or 'Dog' in c for c in chain(o)) for o in r['ins'])
    act=C()
    for o in r['ins']:
        e=evs(o) if o in obj else {}
        for k in {k[0] for k in e}:act[k]+=1
        if not any(k[0] in('step','draw','alarm','collision') for k in e):act['inert']+=1
    rows.append((n,len(r['ins']),len(r['tiles']),E,act['step'],act['draw'],act['collision'],act['inert'],mb(S),mb(D),r['w'],r['h'],r['view'][:1]))
rows.sort(key=lambda x:-x[3])
print('ROOM inst tiles enemies step draw coll inert | placed MB, placed+1-hop MB (8bpp)')
for x in rows[:26]:print('  %-24s %4d %5d %3d %4d %4d %4d %4d | %5.2f %5.2f  %dx%d %s'%x)
print('max placed MB',max(rows,key=lambda x:x[8])[:1]+(round(max(x[8] for x in rows),2),),'max 1-hop',[(x[0],round(x[9],2)) for x in sorted(rows,key=lambda x:-x[9])[:6]])
print('tile kinds',C(t[:2] for r in rooms.values() for t in r['tiles']).most_common(6),'views',C(str(r['view']) for r in rooms.values()).most_common(8))
print('sprites colkind',C(s[3] for s in spr.values()),'>512',[(n,s[:3]) for n,s in spr.items() if max(s[:2])>512],'>256',sum(max(s[:2])>256 for s in spr.values()))
json.dump({'errs':errs},open(os.path.join('/private/tmp/claude-501/s/177375724326/scratchpad','survey.json'),'w'))
