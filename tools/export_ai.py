"""Export each room's collision shapes, path grid and enemies for the AI spike.
usage: export_ai.py <gmx project> <out dir>   (output is derived from game data: never publish it)"""
import sys,os,glob,math,struct,xml.etree.ElementTree as ET
import numpy as np
from PIL import Image
G,OUT=sys.argv[1:3];os.makedirs(OUT,exist_ok=True)
FIXED,SOFT,GLASS,FURN,ISOLID,ISHOOT,ISOFTH=1,2,4,8,16,32,64
O={}
for p in glob.glob(G+'/objects/*.gmx'):
    r=ET.parse(p).getroot();O[os.path.basename(p)[:-11]]=(r.findtext('spriteName'),r.findtext('parentName'),r.findtext('maskName'),r.findtext('solid')!='0')
def chain(o):
    while o in O:yield o;o=O[o][1]
S={}
def sprite(n):
    if n not in S:
        r=ET.parse(G+'/sprites/%s.sprite.gmx'%n).getroot();g=lambda k:int(r.findtext(k))
        fr=[f.text.replace('\\','/') for f in r.iter('frame')];w,h=g('width'),g('height');m=np.zeros((h,w),bool)
        l,rr,t,b=g('bbox_left'),g('bbox_right'),g('bbox_top'),g('bbox_bottom')
        if g('colkind')==0:
            ims=fr if r.findtext('sepmasks')=='0' else fr[:1]
            for f in ims:m|=np.array(Image.open(G+'/sprites/'+f).convert('RGBA'))[:h,:w,3]>g('coltolerance')
            k=np.zeros_like(m);k[t:b+1,l:rr+1]=1;m&=k
        else:m[t:b+1,l:rr+1]=1
        S[n]=(m,g('xorig'),g('yorigin'))
    return S[n]
def raster(n,sx,sy,ang):
    """mask pixels relative to the instance origin -> (left, top, bool array), or None"""
    m,ox,oy=sprite(n);h,w=m.shape;a=math.radians(ang);c,s=math.cos(a),math.sin(a)
    P=[((x-ox)*sx,(y-oy)*sy) for x in(0,w) for y in(0,h)];Q=[(x*c+y*s,-x*s+y*c) for x,y in P]
    L,T=math.floor(min(q[0] for q in Q)+1e-6),math.floor(min(q[1] for q in Q)+1e-6);R,B=math.ceil(max(q[0] for q in Q)-1e-6),math.ceil(max(q[1] for q in Q)-1e-6)
    X,Y=np.meshgrid(np.arange(L,R)+.5,np.arange(T,B)+.5);u=np.floor((X*c-Y*s)/sx+ox+1e-9).astype(int);v=np.floor((X*s+Y*c)/sy+oy+1e-9).astype(int)
    ok=(u>=0)&(v>=0)&(u<w)&(v<h);o=np.zeros(ok.shape,bool);o[ok]=m[v[ok],u[ok]]
    ys,xs=np.where(o)
    if not len(ys):return None
    return L+xs.min(),T+ys.min(),o[ys.min():ys.max()+1,xs.min():xs.max()+1]
GRIDOBJ='objWallBrickH objWallBrickV objWallHospitalH objWallHospitalV objWallHeavyH objWallHeavyV objWallSoftH objWallSoftV objEuroPodV objEuroPodH objEuroPillar objTruck objWindowH objWindowV objFurniture objHighballCurtain objGlassPanelH objGlassPanelV'.split()
stats=[]
for p in sorted(glob.glob(G+'/rooms/*.gmx')):
    n=os.path.basename(p)[:-9];r=ET.parse(p).getroot();W,H=int(r.findtext('width')),int(r.findtext('height'));gw,gh=W//16,H//16
    blob=bytearray();cache={};cols=[];doors=[];en=[];grid=np.zeros((gh,gw),np.uint8);skip=0
    def put(m):
        k=m.tobytes()+bytes(str(m.shape),'ascii')
        if k not in cache:cache[k]=len(blob);blob.extend(m.astype(np.uint8).tobytes())
        return cache[k]
    for i in r.iter('instance'):
        o=i.get('objName');c=list(chain(o))
        if not c:continue
        x,y=float(i.get('x')),float(i.get('y'));sx,sy,a=float(i.get('scaleX')),float(i.get('scaleY')),float(i.get('rotation'))
        if 'objEnemy' in c or 'objEnemyIdle' in c:en.append((x,y));continue
        sp=O[o][2] if O[o][2] in('',None)or not O[o][2].startswith('<') else O[o][0]
        if not sp or sp.startswith('<'):skip+=1;continue
        if 'objDoorV' in c:
            if 'objDoorH' in c:y+=5
            else:x+=5
            v=[raster(sp,sx,sy,a+t) for t in(0,45,90,-60)]
            if all(v):doors.append([(int(x)+l,int(y)+t,m.shape[1],m.shape[0],0,int(m.all()),put(m)) for l,t,m in v])
            continue
        b=0
        if 'objFurniture' in c:b|=FURN
        elif 'objWallSoftH' in c or 'objWallSoftV' in c:b|=SOFT
        elif any(g in c for g in('objGlassPanelH','objGlassPanelV','objGlassPanelHBroken','objGlassPanelVBroken')):b|=GLASS
        elif O[o][3] and not any(g in c for g in('objFatmanEating','objFatmanTelephone')):b|=FIXED
        if 'objSolid' in c:b|=ISOLID
        if 'objShootThrough' in c:b|=ISHOOT
        if 'objWallSoftH' in c:b|=ISOFTH
        if not b:continue
        q=raster(sp,sx,sy,a)
        if not q:skip+=1;continue
        l,t,m=q;l+=int(x);t+=int(y);cols.append((l,t,m.shape[1],m.shape[0],b,int(m.all()),put(m)))
        if any(g in c for g in GRIDOBJ):grid[max(t,0)//16:(t+m.shape[0]-1)//16+1,max(l,0)//16:(l+m.shape[1]-1)//16+1]=1
    while len(blob)%4:blob.append(0)
    d=struct.pack('<4s8H',b'HAI1',W,H,gw,gh,len(cols),len(doors),len(en),0)+struct.pack('<I',len(blob))
    pk=lambda q:struct.pack('<hhHHBBHI',q[0],q[1],q[2],q[3],q[4],q[5],0,q[6])
    d+=b''.join(map(pk,cols))+b''.join(pk(q) for z in doors for q in z)+b''.join(struct.pack('<ff',*e) for e in en)+bytes(blob)+grid.tobytes()
    open(os.path.join(OUT,n+'.hai'),'wb').write(d);stats.append((n,len(cols),len(doors),len(en),sum(1-q[5] for q in cols),skip))
m,ox,oy=sprite('sprMask');b=sprite('sprBodyMask');print('sprMask',m.shape,ox,oy,m.all(),'sprBodyMask',b[0].shape,b[1:],b[0].all(),b[0].sum())
print(len(stats),'rooms; colliders',sum(s[1] for s in stats),'non-rectangular',sum(s[4] for s in stats),'doors',sum(s[2] for s in stats),'enemies',sum(s[3] for s in stats),'no sprite',sum(s[5] for s in stats))
print([s for s in stats if s[0]=='rmHighballer'])
