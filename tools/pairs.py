"""Side by side: Mac | PSP | difference x4.  usage: pairs.py <a dir> <b dir> <out.png> name..."""
import sys,numpy as np
from PIL import Image
r=[]
for n in sys.argv[4:]:
    a,b=(np.array(Image.open(d+'/'+n+'.ppm').convert('RGB')).astype(int) for d in sys.argv[1:3]);r.append(np.hstack([a,b,np.clip(np.abs(a-b)*4,0,255)]))
Image.fromarray(np.vstack(r).astype(np.uint8)).save(sys.argv[3])
