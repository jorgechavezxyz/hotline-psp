"""sheet.py out.png a.ppm b.ppm ...: put test screenshots side by side, 2 across, at double size"""
import sys;from PIL import Image
I=[Image.open(f) for f in sys.argv[2:]];w,h=I[0].size;n=2 if len(I)>1 else 1;S=Image.new('RGB',((w*2+6)*n,(h*2+6)*((len(I)+n-1)//n)),'white')
for i,m in enumerate(I):S.paste(m.resize((w*2,h*2),0),((i%n)*(w*2+6),(i//n)*(h*2+6)))
S.save(sys.argv[1])
