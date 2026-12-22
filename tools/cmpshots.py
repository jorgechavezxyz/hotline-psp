"""Compare two folders of .ppm pictures.  usage: cmpshots.py <a> <b> [tolerance]"""
import sys,glob,os,numpy as np
from PIL import Image
a,b=sys.argv[1:3];tol=int(sys.argv[3]) if len(sys.argv)>3 else 0;bad=[];n=0
for f in sorted(glob.glob(b+'/*.ppm')):
    g=a+'/'+os.path.basename(f)
    if not os.path.exists(g):continue
    x,y=(np.array(Image.open(q).convert('RGB')).astype(int) for q in(g,f));n+=1
    d=np.abs(x-y).max(2);k=(d>tol).mean()*100
    if k:bad.append((k,d.max(),os.path.basename(f)))
print(n,'compared,',len(bad),'differ');[print('  %6.2f%% of pixels, up to %d: %s'%q) for q in sorted(bad,reverse=True)[:25]]
