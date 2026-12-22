"""Export rooms, sprites, fonts and tiles for the runtime.  usage: export_pack.py <gmx project> <out dir>
Writes meta.bin (tables and collision masks), rooms.bin (objects and tiles of each room) and pix.bin (RGBA, Mac build only). Derived from the game: never publish."""
import sys,os,struct,wave,glob,xml.etree.ElementTree as ET
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import project,psp_art
import numpy as np
from PIL import Image
p=project.Project(sys.argv[1]);out=sys.argv[2];os.makedirs(out,exist_ok=True);G=p.G
M=[];RM=[];seen={};I=lambda *a:M.append(struct.pack('<%di'%len(a),*[int(x) for x in a]));F=lambda *a:M.append(struct.pack('<%df'%len(a),*[float(x) for x in a]))
pix=[];npix=0;masks=[];nm=0
def add(a):
    global npix
    pix.append(a.tobytes());o=npix;npix+=a.shape[0]*a.shape[1];return o
def load(f):return np.array(Image.open(f).convert('RGBA'))
col=lambda s:int(s)&0xffffff
I(0x32504d48)
S=p.res['sprite'];I(len(S))
def sprite(n):
    r=ET.parse(p.sprite_files[n]).getroot();g=lambda k:int(r.findtext(k))
    fr=[load(G+'/sprites/'+f.text.replace('\\','/')) for f in sorted(r.iter('frame'),key=lambda f:int(f.get('index')))]
    return r,g,psp_art.sprite(n,fr)
with ThreadPoolExecutor(6) as ex:
    for n,(r,g,fr) in zip(S,ex.map(sprite,S)):
        w,h=g('width'),g('height');prec=g('colkind')==0
        I(w,h,g('xorig'),g('yorigin'),len(fr),prec,g('bbox_left'),g('bbox_top'),g('bbox_right'),g('bbox_bottom'))
        for a in fr:
            if a.shape[:2]!=(h,w):b=np.zeros((h,w,4),np.uint8);q=a[:h,:w];b[:q.shape[0],:q.shape[1]]=q;a=b
            vis=a.any(axis=2)                              # keep coloured-but-clear pixels: subtract blending uses them
            ys,xs=np.where(vis);x0,y0,x1,y1=(xs.min(),ys.min(),xs.max()+1,ys.max()+1) if len(xs) else(0,0,0,0)
            mo=-1
            if prec and len(xs):                           # one bit per pixel of the crop; identical masks are stored once
                m=np.packbits(a[y0:y1,x0:x1,3]>g('coltolerance'),axis=1).tobytes()
                if m not in seen:seen[m]=nm;masks.append(m);nm+=len(m)
                mo=seen[m]
            I(x0,y0,x1-x0,y1-y0,add(np.ascontiguousarray(a[y0:y1,x0:x1])),mo)
B=p.res['background'];I(len(B))
for n in B:a=load(G+'/background/images/'+n+'.png');I(a.shape[1],a.shape[0],add(a))
I(len(p.res['font']))
for n in p.res['font']:
    r=ET.parse(p.font_files[n]).getroot();a=load(G+'/fonts/'+r.findtext('image'));gl=[tuple(int(x.get(k)) for k in('character','x','y','w','h','shift','offset')) for x in r.iter('glyph')];a,gl=psp_art.font(n,a,gl)
    I(a.shape[1],a.shape[0],add(np.ascontiguousarray(a)),len(gl),int(r.findtext('size')))
    for x in gl:I(*x)
I(len(p.res['sound']))
for n in p.res['sound']:
    f=G+'/sound/audio/'+n+'.wav'
    try:
        with wave.open(f) as w:I(w.getnframes()*60//w.getframerate()+1)
    except Exception as e:print('sound',n,e);I(30)
oi={n:i for i,n in enumerate(p.res['object'])};bi={n:i for i,n in enumerate(B)};I(len(p.res['room']));ro=0
for n in p.res['room']:
    r=ET.parse(p.room_files[n]).getroot();t=lambda k:int(r.findtext(k))
    I(t('width'),t('height'),t('speed'),t('persistent')!=0,col(r.findtext('colour')),t('showcolour')!=0,t('enableViews')!=0,t('clearViewBackground')!=0)
    for v in list(r.find('views'))[:8]:I(v.get('visible')!='0',*[v.get(k) for k in('xview','yview','wview','hview','xport','yport','wport','hport','hborder','vborder')],oi.get(v.get('objName'),-1))
    for b in list(r.find('backgrounds'))[:8]:I(b.get('visible')!='0' and b.get('name') in bi,b.get('foreground')!='0',bi.get(b.get('name'),-1),b.get('x'),b.get('y'),b.get('htiled')!='0',b.get('vtiled')!='0',b.get('hspeed'),b.get('vspeed'),b.get('stretch')!='0')
    J=list(r.iter('instance'));Q=[x for x in r.iter('tile') if x.get('bgName') in bi];I(ro,len(J),len(Q))
    b=b''.join(struct.pack('<2i5f',oi.get(x.get('objName'),-1),col(x.get('colour')),*[float(x.get(k)) for k in('x','y','scaleX','scaleY','rotation')]) for x in J)
    b+=b''.join(struct.pack('<9i',bi[x.get('bgName')],*[int(x.get(k)) for k in('x','y','w','h','xo','yo','depth','id')]) for x in Q)
    RM.append(b);ro+=len(b)
I(nm);M.append(b''.join(masks))
open(out+'/rooms.bin','wb').write(b''.join(RM));open(out+'/meta.bin','wb').write(b''.join(M));open(out+'/pix.bin','wb').write(b''.join(pix))
print('meta %.1f MB (masks %.1f), pixels %.1f MB'%(sum(map(len,M))/1e6,nm/1e6,npix*4/1e6))
