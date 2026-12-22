"""Compare two picture folders, ignoring edges that moved by one pixel.  usage: near.py <mac dir> <psp dir>
bad = share of pixels with no similar pixel (within 24) in the 3x3 around the same place, both ways; bright = mean brightness of each"""
import sys,glob,os,numpy as np
from PIL import Image
L=lambda f:np.array(Image.open(f).convert('RGB')).astype(int)
def miss(a,b):
    p=np.pad(b,((1,1),(1,1),(0,0)),'edge');h,w=a.shape[:2];d=np.full((h,w),999)
    for y in range(3):
        for x in range(3):d=np.minimum(d,np.abs(a-p[y:y+h,x:x+w]).max(2))
    return d>24
for f in sorted(glob.glob(sys.argv[1]+'/*.ppm')):
    g=sys.argv[2]+'/'+os.path.basename(f)
    if not os.path.exists(g):print(os.path.basename(f),'missing');continue
    a,b=L(f),L(g);m=miss(a,b)|miss(b,a);ys,xs=np.nonzero(m);box=f'x {xs.min()}-{xs.max()} y {ys.min()}-{ys.max()}' if m.any() else ''
    print(f'{os.path.basename(f)}  bad {100*m.mean():6.3f}%  bright {a.mean():6.2f} / {b.mean():6.2f}  {box}')
