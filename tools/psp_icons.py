# psp_icons.py PICTURE.ppm OUTDIR: the PSP game menu's icon (ICON0.PNG 144x80) and background (PIC1.PNG 480x272), from a picture of the port's own title screen.
# Made from the player's own copy of the game: stays on their machine and card, like the rest of data/psp.
import sys
from PIL import Image, ImageFilter, ImageEnhance
src, out = sys.argv[1], sys.argv[2]
f = Image.open(src).convert('RGB')
top = f.crop((0, 20, 480, 30)).resize((1, 1), Image.BOX).getpixel((0, 0)); low = f.crop((0, 240, 480, 255)).resize((1, 1), Image.BOX).getpixel((0, 0))
bg = Image.new('RGB', (144, 80)); bg.putdata([tuple(round(a + (b - a) * y / 79) for a, b in zip(top, low)) for y in range(80) for x in range(144)])   # the title's own colours, top to bottom
logo = f.crop((52, 28, 428, 116)); logo = logo.resize((136, round(136 * logo.height / logo.width)), Image.LANCZOS)
mask = Image.new('L', logo.size); mask.putdata([min(255, 64 * min(x, y, logo.width - 1 - x, logo.height - 1 - y)) for y in range(logo.height) for x in range(logo.width)])   # soft edges
icon = bg.copy(); icon.paste(logo, (4, (80 - logo.height) // 2), mask); icon.save(out + '/ICON0.PNG')
pic = Image.new('RGB', (480, 272)); pic.paste(f, (0, 1)); pic = ImageEnhance.Brightness(pic).enhance(0.55); pic.save(out + '/PIC1.PNG')
