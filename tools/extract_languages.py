"""Extract the game's languages from the original Hotline Miami files.
usage: extract_languages.py [game folder or HotlineMiami_GL.wad] [out=data/lang]
Writes loc.bin (all text in UTF-8) and the international/Japanese font glyphs (_INT/_JP)
as PNG atlases + fonts.json, all derived from the licensed game the user owns.
If no path is given, $HOTLINE_WAD is tried, then the usual Steam folders."""
import sys, os, struct, glob, json, re
import xml.etree.ElementTree as ET
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FONT_BASES = ['fntCheckpoint', 'fntDate', 'fntDescription', 'fntDetails', 'fntFeats',
              'fntFeatsBig', 'fntGrading', 'fntMenu', 'fntPointShow', 'fntScore',
              'fntScoreUpdate', 'fntUnlock']
CODES = {'English': 'en', 'French': 'fr', 'Brazilian': 'pt', 'Spanish': 'es', 'Russian': 'ru',
         'German': 'de', 'Polish': 'pl', 'Italian': 'it', 'Japanese': 'ja'}
NATIVE = {'English': 'English', 'French': 'Français', 'Brazilian': 'Português', 'Spanish': 'Español',
          'Russian': 'Русский', 'German': 'Deutsch', 'Polish': 'Polski', 'Italian': 'Italiano',
          'Japanese': '日本語'}

def find_wad(arg):
    cands = []
    if arg:
        cands.append(os.path.join(arg, 'HotlineMiami_GL.wad') if os.path.isdir(arg) else arg)
    if os.environ.get('HOTLINE_WAD'):
        v = os.environ['HOTLINE_WAD']
        cands.append(os.path.join(v, 'HotlineMiami_GL.wad') if os.path.isdir(v) else v)
    home = os.path.expanduser('~')
    for p in (os.path.join(home, '.steam/steam/steamapps/common/hotline_miami/HotlineMiami_GL.wad'),
              os.path.join(home, '.local/share/Steam/steamapps/common/hotline_miami/HotlineMiami_GL.wad'),
              '/run/media/*/SteamLibrary/steamapps/common/hotline_miami/HotlineMiami_GL.wad'):
        cands += glob.glob(p)
    for p in (os.path.join(home, 'Library/Application Support/Steam/steamapps/common/hotline_miami/HotlineMiami_GL.wad'),):
        cands.append(p)
    if arg and os.path.isdir(arg):
        cands += sorted(glob.glob(os.path.join(arg, '**', 'HotlineMiami_GL.wad'), recursive=True))
    for p in cands:
        if p and os.path.isfile(p): return p
    return None

# A HotlineMiami_GL.wad: u32 tocSize, u32 count, then entries: u32 nameLen, name, u32 size, u32 offset (from 0). The TOC ends at tocSize; data after it.
def read_wad(path):
    with open(path, 'rb') as f:
        b = f.read(8); tocSize, n = struct.unpack('<2I', b)
        ents = []
        for _ in range(n):
            l, = struct.unpack('<I', f.read(4)); name = f.read(l).decode('latin1')
            size, off = struct.unpack('<2I', f.read(8)); ents.append((name, size, off))
        assert f.tell() == tocSize, (f.tell(), tocSize)
        return ents, tocSize

def wad_files(wad):
    ents, toc = read_wad(wad); f = open(wad, 'rb')
    def get(name):
        for n, s, o in ents:
            if n == name:
                f.seek(toc + o); return f.read(s)
        return None
    def names():
        return [n for n, _, _ in ents]
    return get, names

# GL/hotline_localization.bin: u32 strCount, u32 langCount; per language [name bytes utf16le, offset];
# block: u32 lang index, u32 first id, then [u32 byteLen, utf16le, u32 next id] until 0xdeadbeef.
def parse_loc(data):
    n, k = struct.unpack_from('<2I', data, 0); o = 8; langs = []
    for i in range(k):
        l, = struct.unpack_from('<I', data, o); o += 4
        name = data[o:o + l].decode('utf-16le'); o += l
        off, = struct.unpack_from('<I', data, o); o += 4
        langs.append((name, off))
    assert o == langs[0][1]
    out = []
    for li, (name, off) in enumerate(langs):
        end = langs[li + 1][1] if li + 1 < len(langs) else len(data)
        p = off; langidx, sid = struct.unpack_from('<2I', data, p); p += 8
        arr = {}
        while sid != 0xdeadbeef:
            l, = struct.unpack_from('<I', data, p); p += 4
            s = data[p:p + l].decode('utf-16le'); p += l
            if l: arr[sid] = s
            sid, = struct.unpack_from('<I', data, p); p += 4
        assert p == end and langidx == li, (name, p, end)
        out.append((name, arr))
    return n, out

def write_loc(path, n, langs):
    # HMLOC1\0\0: u32 strCount, u32 langCount, then per language: code, name, blob size, offsets[strCount+1], blob (utf8 NUL terminated)
    out = bytearray(b'HMLOC1\0\0'); out += struct.pack('<2I', n, len(langs))
    for name, arr in langs:
        code = CODES.get(name, name[:2].lower()).encode(); nm = NATIVE.get(name, name).encode('utf-8')
        blob = bytearray(); offs = []
        for sid in range(n):
            offs.append(len(blob))
            s = arr.get(sid, '').replace('\uff03', '#')
            blob += s.encode('utf-8') + b'\0'
        offs.append(len(blob))
        out += struct.pack('<B', len(code)) + code + struct.pack('<B', len(nm)) + nm
        out += struct.pack('<I', len(blob)) + struct.pack('<%dI' % (n + 1), *offs) + blob
    open(path, 'wb').write(out)

def load_loc(path):
    b = open(path, 'rb').read(); assert b[:8] == b'HMLOC1\0\0'
    n, k = struct.unpack_from('<2I', b, 8); o = 16; langs = []
    for _ in range(k):
        l = b[o]; o += 1; code = b[o:o + l].decode(); o += l
        l = b[o]; o += 1; name = b[o:o + l].decode(); o += l
        bsz, = struct.unpack_from('<I', b, o); o += 4
        offs = struct.unpack_from('<%dI' % (n + 1), b, o); o += 4 * (n + 1)
        blob = b[o:o + bsz]; o += bsz
        strings = []
        for i in range(n):
            a, e = offs[i], offs[i + 1]
            strings.append(blob[a:e - 1].decode('utf-8') if e > a else '')
        langs.append((code, name, strings))
    assert o == len(b)
    return n, langs

# Phyre texture used by a font: W,H from the .fnt common; the pixel bytes at the end (u32 at header 0x50);
# one byte per pixel (alpha) or four (RGBA, alpha is the last byte); rows are stored bottom-up.
def font_pixels(fnt_bytes, phyre):
    r = ET.fromstring(fnt_bytes); c = r.find('common').attrib
    W, H = int(c['scaleW']), int(c['scaleH'])
    n, = struct.unpack_from('<I', phyre, 0x50); raw = phyre[-n:]
    if n == W * H:
        a = np.frombuffer(raw, np.uint8).reshape(H, W)
    elif n == W * H * 4:
        a = np.frombuffer(raw, np.uint8).reshape(H, W, 4)[..., 3]
    else:
        raise ValueError('font texture size %d for %dx%d' % (n, W, H))
    return r, a[::-1].copy()

def pack_glyphs(font_root, alpha, pick, pad=1):
    glyphs = []
    for ch in font_root.iter('char'):
        cp = int(ch.get('id'))
        if not pick(cp): continue
        x, y, w, h = (int(ch.get(k)) for k in ('x', 'y', 'width', 'height'))
        xo, yo, xa = int(ch.get('xoffset')), int(ch.get('yoffset')), int(ch.get('xadvance'))
        if w <= 0 or h <= 0: continue
        bmp = alpha[y:y + h, x:x + w]
        top = max(0, yo); gh = top + h
        g = np.zeros((gh, w), np.uint8)
        src0 = max(0, -yo); dst0 = top - (min(0, yo))
        if dst0 < gh and src0 < h: g[dst0:dst0 + min(h - src0, gh - dst0)] = bmp[src0:src0 + min(h - src0, gh - dst0)]
        glyphs.append((cp, g, int(ch.get('xadvance')), xo))
    if not glyphs: return None
    glyphs.sort(key=lambda g:g[0])                    # fontGlyph() finds codepoints by binary search
    W = 512
    order = sorted(range(len(glyphs)), key=lambda i: (-glyphs[i][1].shape[0], -glyphs[i][1].shape[1], glyphs[i][0]))
    pos = {}; x = y = rowH = pad
    for i in order:
        g = glyphs[i][1]; h, w = g.shape
        if w > W - 2 * pad: raise ValueError('glyph too wide')
        if x + w + pad > W: x = pad; y += rowH + pad; rowH = 0
        pos[i] = (x, y); x += w + pad; rowH = max(rowH, h)
    H = y + rowH + pad
    # trim H to a multiple of 8? no need, but keeps PSP sheets tidy
    H = (H + 7) & ~7
    atlas = np.zeros((H, W), np.uint8)
    out = []
    for i, (cp, g, shift, off) in enumerate(glyphs):
        gx, gy = pos[i]; h, w = g.shape
        atlas[gy:gy + h, gx:gx + w] = g
        out.append((cp, gx, gy, w, h, shift, off))
    rgba = np.empty((H, W, 4), np.uint8); rgba[..., :3] = 255; rgba[..., 3] = atlas
    return rgba, out

def write_fonts(get, names, outdir):
    os.makedirs(outdir, exist_ok=True)
    variants = []
    have = set(names())
    for base in FONT_BASES:
        for suffix in ('_INT', '_JP'):
            fn = 'Fonts/%s%s.fnt' % (base, suffix)
            fnt = get(fn)
            if not fnt: continue
            r = ET.fromstring(fnt)
            page = r.find('pages/page').attrib['file']
            ph = get('GL/Fonts/' + page + '.phyre')
            if not ph: print('missing texture for', fn); continue
            root, alpha = font_pixels(fnt, ph)
            if suffix == '_INT':
                # all Latin/Cyrillic characters used by the game, plus basic ASCII
                pick = lambda cp: (32 <= cp < 0x3000)
            else:
                pick = lambda cp: cp >= 32
            # one blank texel around every glyph so scaled or turned text cannot sample its neighbours.
            # fntMenu's huge Japanese atlas would spill into a second 512px PSP sheet and move every later sheet;
            # it stays tightly packed so the PSP texture sheet layout (and tools/art_hints.txt) stays fixed.
            res = pack_glyphs(root, alpha, pick, 0 if (base == 'fntMenu' and suffix == '_JP') else 1)
            if not res: continue
            rgba, gl = res
            img = '%s%s.png' % (base, suffix)
            Image.fromarray(rgba, 'RGBA').save(os.path.join(outdir, img), optimize=False)
            variants.append({'base': base, 'suffix': suffix, 'image': img, 'glyphs': gl})
            print('font %-18s %3d glyphs %dx%d' % (base + suffix, len(gl), rgba.shape[1], rgba.shape[0]))
    json.dump({'variants': variants}, open(os.path.join(outdir, 'fonts.json'), 'w'), separators=(',', ':'))

def main():
    arg = sys.argv[1] if len(sys.argv) > 1 else None
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'data', 'lang')
    wad = find_wad(arg)
    if not wad:
        print('HotlineMiami_GL.wad not found. Give the game folder or the .wad file, or set HOTLINE_WAD.')
        return 1
    print('reading', wad)
    get, names = wad_files(wad)
    locdata = get('GL/hotline_localization.bin')
    if not locdata:
        print('localization data not found in the wad'); return 2
    n, langs = parse_loc(locdata)
    os.makedirs(out, exist_ok=True)
    write_loc(os.path.join(out, 'loc.bin'), n, langs)
    print('languages:', ', '.join('%s (%d strings)' % (name, len(arr)) for name, arr in langs))
    write_fonts(get, names, out)
    print('written to', out)
    return 0

if __name__ == '__main__':
    sys.exit(main())
