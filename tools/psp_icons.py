# psp_icons.py [OUTDIR]: the PSP game menu's icon (ICON0.PNG 144x80) and background (PIC1.PNG 480x272),
# from the port's own menu background and the original full title logo as shown in that menu.
# Made from the player's own copy of the game: stays on their machine and card, like the rest of data/psp.
import os
import sys
from PIL import Image, ImageEnhance

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else "data/psp"

bg = Image.open(os.path.join(ROOT, "title_bg.png")).convert("RGB")
logo = Image.open(os.path.join(ROOT, "title_logo.png")).convert("RGBA")

os.makedirs(OUT, exist_ok=True)

# PIC1: only the original menu background (gradient and palms), full 480x272, no logo and no menu entries
pic = Image.new("RGB", (480, 272))
b = bg.resize((480, 270), Image.Resampling.NEAREST)
pic.paste(b, (0, 1))
pic.paste(pic.crop((0, 1, 480, 2)), (0, 0))
pic.paste(pic.crop((0, 270, 480, 271)), (0, 271))
pic.save(os.path.join(OUT, "PIC1.PNG"))

# ICON0: the menu background and the full logo, large and clear at 144x80
icon = bg.resize((144, 80), Image.Resampling.LANCZOS)
icon = ImageEnhance.Brightness(icon).enhance(0.82).convert("RGBA")
w = 136
h = round(logo.height * w / logo.width)
lg = logo.resize((w, h), Image.Resampling.LANCZOS)
icon.paste(lg, ((144 - w) // 2, (80 - h) // 2), lg)
icon.convert("RGB").save(os.path.join(OUT, "ICON0.PNG"))
