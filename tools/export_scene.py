"""Export one room's art for the PSP drawing test, plus an independent reference picture.
usage: export_scene.py <gmx project> <room> <out.hds> [ref.png]     export_scene.py <gmx project> --densest
Output is game art: never publish it."""
import sys,os,re,glob,math,struct,xml.etree.ElementTree as ET
import numpy as np
from PIL import Image
G=sys.argv[1]
# order must match enum Spr in spike/src/draw.h
DYN='ELegs EWalkM16 EWalkShotgun EWalkDoubleBarrel EWalkClub Legs PWalkM16 Cursor BloodPool BloodSplat BloodSquirt1 BloodSquirt2 BloodSmoke BloodDrop EBackBlunt EBackSlashed Bullet Debris'.split()
O={}
def obj(o):
    if o not in O:
        p=G+'/objects/%s.object.gmx'%o;O[o]=ET.parse(p).getroot() if os.path.exists(p) else None
    return O[o]
def chain(o):
    while obj(o) is not None:yield o;o=obj(o).findtext('parentName')
def code(o,t):
    for n in chain(o):
        for e in obj(n).iter('event'):
            if e.get('eventtype')==t and e.get('enumb')=='0':return '\n'.join(s.text or '' for s in e.iter('string'))
    return ''
S={}
def spr(n):
    if n not in S:
        r=ET.parse(G+'/sprites/%s.sprite.gmx'%n).getroot()
        S[n]=([np.array(Image.open(G+'/sprites/'+f.text.replace('\\','/')).convert('RGBA')) for f in r.iter('frame')],int(r.findtext('xorig')),int(r.findtext('yorigin')))
    return S[n]
def isenemy(c):return any(x.startswith('objEnemy') for x in c)
SKIP={'objMaskMenu','objEffector','objSurfacer','objBackgroundColor'}
def room(n):
    r=ET.parse(G+'/rooms/%s.room.gmx'%n).getroot();W,H=int(r.findtext('width')),int(r.findtext('height'));I=[];odd=set();en=0
    for i in r.iter('instance'):
        o=i.get('objName');c=list(chain(o))
        if not c or o in SKIP or 'objPlayer' in c:continue
        if isenemy(c):en+=1;continue
        s=obj(o).findtext('spriteName')
        if s.startswith('<') or obj(o).findtext('visible')=='0':continue
        x,y=float(i.get('x')),float(i.get('y'));sp=0.
        if 'objDoorV' in c or o=='objDoorH2':
            if 'objDoorH' in c or o=='objDoorH2':y+=5
            else:x+=5
        if o=='objWindowH' and y>H/2:s='sprWindowDown'
        if o=='objWindowV' and x<W/2:s='sprWindowLeft'
        cr=code(o,'0');m=re.search(r'image_speed\s*=\s*([0-9.]+)',cr);sp=float(m[1]) if m else 1.
        d=re.sub(r'/\*.*?\*/|//[^\n]*','',code(o,'8'),flags=re.S).strip();sh=(0,0)
        if d:
            m=re.search(r'draw_sprite_ext\(sprite_index,image_index,x(?:\+(\d))?,y\+(\d),[^)]*c_black,0\.5\)',d)
            if m:sh=(int(m[1] or 0),int(m[2]))
            elif not re.search(r'draw_sprite_ext\(sprite_index,image_index,x,y,|draw_self',d):odd.add(o);continue
        if len(spr(s)[0])==1:sp=0.
        I.append((-int(obj(o).findtext('depth')),len(I),s,x,y,float(i.get('scaleX')),float(i.get('scaleY')),float(i.get('rotation')),sh,sp))
    I.sort(key=lambda t:t[:2])
    T=[(int(t.get('depth')),t.get('bgName'),*(int(float(t.get(k))) for k in('x','y','xo','yo','w','h'))) for t in r.iter('tile')]
    return W,H,I,T,en,odd
if sys.argv[2]=='--densest':
    R=[]
    for p in glob.glob(G+'/rooms/*.gmx'):
        n=os.path.basename(p)[:-9]
        try:W,H,I,T,en,odd=room(n)
        except Exception as e:continue
        if en<5:continue
        best=max((sum(cx-40<i[3]<cx+520 and cy-40<i[4]<cy+312 for i in I),cx,cy) for cx in range(0,max(1,W-300),80) for cy in range(0,max(1,H-150),60));R.append((best,n,len(I),len(T),en,W,H))
    for x in sorted(R)[::-1][:8]:print(x)
    sys.exit()
W,H,I,T,en,odd=room(sys.argv[2])
BG={}
def bg(n):
    if n not in BG:BG[n]=np.array(Image.open(G+'/background/images/%s.png'%n).convert('RGBA'))
    return BG[n]
# ---- floor (tiles behind everything) and overlay tiles
floor=np.zeros((H+512,W+512,4),np.uint8);over=[]
for d,b,x,y,xo,yo,w,h in sorted(T,key=lambda t:-t[0]):
    t=bg(b)[yo:yo+h,xo:xo+w];h,w=t.shape[:2]
    if d>=0:
        if 0<=x<W and 0<=y<H:q=floor[y:y+h,x:x+w];k=t[...,3]>0;q[k]=t[k]
    else:over.append((b,x,y,xo,yo,w,h))
CW,CH=(W+255)//256,(H+255)//256;fl=floor[:CH*256,:CW*256].copy();fl[H:]=0;fl[:,W:]=0;fl[fl[...,3]==0]=0
def pack32(a):return a[...,0].astype(np.uint32)|a[...,1].astype(np.uint32)<<8|a[...,2].astype(np.uint32)<<16|a[...,3].astype(np.uint32)<<24
fp,fi=np.unique(pack32(fl),return_inverse=True);assert len(fp)<=256,'floor has %d colours'%len(fp)
if fp[0]!=0:fp=np.insert(fp,0,0);fi=fi+1;assert len(fp)<=256
fi=fi.reshape(CH*256,CW*256).astype(np.uint8)
def swz(a):h,w=a.shape;return a.reshape(h//8,8,w//16,16).transpose(0,2,1,3).tobytes()
# ---- sprite atlas: one palette for everything, transparent texels are 0
names=['spr'+s for s in DYN]
for i in I:
    if i[2] not in names:names.append(i[2])
frames=[];first={}
for n in names:
    fr,ox,oy=spr(n);first[n]=(len(frames),len(fr))
    for a in fr:
        ys,xs=np.where(a[...,3]>0)
        if len(ys)==0:frames.append([np.zeros((1,1,4),np.uint8),-ox,-oy]);continue
        t,l=ys.min(),xs.min();frames.append([a[t:ys.max()+1,l:xs.max()+1],l-ox,t-oy])
of={}
for b,x,y,xo,yo,w,h in over:
    k=(b,xo,yo,w,h)
    if k not in of:of[k]=len(frames);frames.append([bg(b)[yo:yo+h,xo:xo+w],0,0])
cols=sorted({int(c) for f in frames for c in np.unique(pack32(f[0])) if c>>24});assert all(c>>24==255 for c in cols)
NG=30;assert len(cols)+NG+1<=256,len(cols);pal=np.zeros(256,np.uint32);pal[1:1+len(cols)]=cols
g0=1+len(cols)
for k in range(NG):v=k+1;pal[g0+k]=v|v<<8|v<<16|1<<24    # grey with alpha 1/255 = light in premultiplied blending; 0 would fail the alpha test
idx=[np.where(f[0][...,3]>0,np.searchsorted(np.array(cols,np.uint32),pack32(f[0]))+1,0).astype(np.uint8) for f in frames]
yy,xx=np.mgrid[0:108,0:108];rr=np.hypot(xx-53.5,yy-53.5)/54;lv=np.clip(np.rint(30*(1-rr)),0,30).astype(int)
GLOW=len(frames);frames.append([None,-54,-54]);idx.append(np.where(lv>0,g0+lv-1,0).astype(np.uint8))
order=sorted(range(len(idx)),key=lambda i:(-idx[i].shape[0],-idx[i].shape[1]));P=[];place={};seen={}
for i in order:
    a=idx[i];h,w=a.shape;k=(w,h,a.tobytes())
    if k in seen:place[i]=seen[k];continue
    for pi,p in enumerate(P):
        for s in p['s']:
            if h<=s[1] and s[2]+w+1<=512:break
        else:
            if p['y']+h+1>512:continue
            s=[p['y'],h,0];p['s'].append(s);p['y']+=h+1
        break
    else:p=dict(y=h+1,s=[[0,h,0]],a=np.zeros((512,512),np.uint8));P.append(p);pi=len(P)-1;s=p['s'][0]
    p['a'][s[0]:s[0]+h,s[2]:s[2]+w]=a;place[i]=seen[k]=(pi,s[2],s[0]);s[2]+=w+1
front=sum(1 for i in I if i[0]<=0)
b=bytearray(struct.pack('<4s12H',b'HDS1',W,H,CW,CH,len(P),len(frames),len(names),len(I),front,len(over),GLOW,0))
b+=bytes(64-len(b));b+=np.append(fp,np.zeros(256-len(fp),np.uint32)).astype('<u4').tobytes()+pal.astype('<u4').tobytes()
for cy in range(CH):
    for cx in range(CW):b+=swz(fi[cy*256:cy*256+256,cx*256:cx*256+256])
for p in P:b+=swz(p['a'])
for i,f in enumerate(frames):
    pi,u,v=place[i];h,w=idx[i].shape;b+=struct.pack('<HHHHhhHH',pi,u,v,0,f[1],f[2],w,h)
for n in names:b+=struct.pack('<HH',*first[n])
for z,_,s,x,y,sx,sy,a,sh,sp in I:b+=struct.pack('<HHbbh6f',*first[s],*sh,max(-32000,min(32000,-z)),x,y,sx,sy,a,sp)
for bn,x,y,xo,yo,w,h in over:b+=struct.pack('<Hhh',of[(bn,xo,yo,w,h)],x,y)
open(sys.argv[3],'wb').write(b)
print(sys.argv[2],'%dx%d'%(W,H),'floor colours',len(fp),'sprite colours',len(cols),'atlas pages',len(P),'frames',len(frames),'things',len(I),'(%d behind characters)'%front,'corner tiles',len(over),'bytes',len(b),'not drawn:',sorted(odd))
if len(sys.argv)>4:                                       # reference: straight from the project files, no atlas, no palette
    M=64;c=np.zeros((H+2*M,W+2*M,3),float);c[M:M+H,M:M+W]=fl[:H,:W,:3]
    def blit(a,ox,oy,x,y,sx,sy,ang,black):
        h,w=a.shape[:2];t=math.radians(ang);co,si=math.cos(t),math.sin(t);R=math.hypot(max(ox,w-ox)*sx,max(oy,h-oy)*sy)+2
        X,Y=np.meshgrid(np.arange(math.floor(x-R),math.ceil(x+R)),np.arange(math.floor(y-R),math.ceil(y+R)));k=(X>=-M)&(Y>=-M)&(X<W+M)&(Y<H+M);X,Y=X[k],Y[k]
        dx,dy=X+.5-x,Y+.5-y;u=np.floor((dx*co-dy*si)/sx+ox+1e-6).astype(int);v=np.floor((dx*si+dy*co)/sy+oy+1e-6).astype(int);k=(u>=0)&(v>=0)&(u<w)&(v<h);X,Y,u,v=X[k],Y[k],u[k],v[k]
        k=a[v,u,3]>0;X,Y,p=X[k]+M,Y[k]+M,a[v[k],u[k],:3];c[Y,X]=c[Y,X]*.5 if black else p
    for z,_,s,x,y,sx,sy,a,sh,sp in I:
        fr,ox,oy=spr(s)
        if sh!=(0,0):blit(fr[0],ox,oy,x+sh[0],y+sh[1],sx,sy,a,1)
        blit(fr[0],ox,oy,x,y,sx,sy,a,0)
    for bn,x,y,xo,yo,w,h in over:blit(bg(bn)[yo:yo+h,xo:xo+w],0,0,x,y,1,1,0,0)
    Image.fromarray(np.rint(c[M:M+H,M:M+W]).astype(np.uint8)).save(sys.argv[4])
