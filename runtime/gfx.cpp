// Every GameMaker drawing call, turned into textured triangles at one room pixel per screen pixel. Shared by the Mac
// and the PSP; gfx_soft.cpp (Mac, reference picture) or gfx_ge.cpp (PSP graphics chip) fills them in.
#include "gfx.h"
#include "lang.h"
#include <algorithm>
#include <unordered_map>
extern "C" float rt_sind(float, int);
void eventAll(int type, int sub, bool visibleOnly);
bool gridBlocked(float, int, int, float&, float&, float&, float&);
int gridW(float), gridH(float);
struct Mat {
  float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
}; // screen = (a*X + b*Y + x, c*X + d*Y + y)
Target* tgt;
int cx0, cy0, cx1 = CANVAS_W, cy1 = CANVAS_H, blend;
bool fog;
Px fogC;
bool paintScreen = true;
static Target* const screen = beScreen();
static std::vector<Target*>
    surf; // SURF: surface numbers start here and are never used twice, so an old number cannot mean a new surface
static Mat M, viewM;
static float alpha_ = 1;
static int halign, valign, font;
static float colour_ = 0;
static Mat ortho(float X, float Y, float W, float H, float ang, float px, float py, float pw,
                 float ph) { // room rectangle -> target rectangle, camera turned by ang
  float sx = pw / W, sy = ph / H, c = rt_sind(ang, 1), s = rt_sind(ang, 0), mx = X + W / 2, my = Y + H / 2;
  return {c * sx, s * sx, -s * sy, c * sy, px + pw / 2 - (c * mx + s * my) * sx, py + ph / 2 - (-s * mx + c * my) * sy};
}
static V vtx(float x, float y, float u, float v, float col, float al) {
  int c = (int)col;
  return {M.a * x + M.b * y + M.x, M.c * x + M.d * y + M.y, u, v, (float)(c & 255),
          (float)(c >> 8 & 255),   (float)(c >> 16 & 255),  al};
}
static const Tex none;
static bool outside(float a, float b, float c, float d, int lo, int hi) {
  return (a < lo && b < lo && c < lo && d < lo) || (a >= hi && b >= hi && c >= hi && d >= hi);
}
static std::vector<Quad>* taking; // set: remember the quads instead of drawing them
static void quad(const V& a, const V& b, const V& c, const V& d, const Tex& t) {
  if (taking) {
    taking->push_back({{a, b, c, d}, t});
    return;
  }
  if (!outside(a.x, b.x, c.x, d.x, cx0, cx1) && !outside(a.y, b.y, c.y, d.y, cy0, cy1))
    beQuad(a, b, c, d, t);
}
static void tri(const V& a, const V& b, const V& c, const Tex& t) {
  if (!outside(a.x, b.x, c.x, a.x, cx0, cx1) && !outside(a.y, b.y, c.y, a.y, cy0, cy1))
    beTri(a, b, c, t);
}
// ---- sprites and pictures
static Sprite* spr(float s) {
  return s >= 0 && s < sprites.size() && !sprites[(int)s].f.empty() ? &sprites[(int)s] : nullptr;
}
// part (u,v,w,h) of a picture placed with its (ox,oy) at (x,y), scaled, turned; four corner colours
static void picture(const Tex& t, float u, float v, float w, float h, float x, float y, float ox, float oy, float xs,
                    float ys, float ang, const float* col, float al) {
  float c = 1, s = 0;
  if (ang != 0) {
    c = rt_sind(ang, 1);
    s = rt_sind(ang, 0);
  }
  V q[4];
  const float U[4] = {0, w, w, 0}, W[4] = {0, 0, h, h};
  for (int i = 0; i < 4; i++) {
    float px = (U[i] - ox) * xs, py = (W[i] - oy) * ys;
    q[i] = vtx(x + c * px + s * py, y - s * px + c * py, u + U[i], v + W[i], col[i], al);
  }
  quad(q[0], q[1], q[2], q[3], t);
}
static const Frame* frame(Sprite* s, float img, Instance* self) {
  if (img < 0 && self)
    img = self->image_index;
  int n = (int)s->f.size(), k = (int)std::floor(img) % n;
  return &s->f[k < 0 ? k + n : k];
}
static Tex texOf(const Sprite* s, const Frame* f) {
  return bePicture(f->pix, f->w, f->h);
}
static void sprite4(Instance* self, float s, float img, float x, float y, float xs, float ys, float ang,
                    const float* col, float al) {
  Sprite* p = spr(s);
  if (!p)
    return;
  const Frame* f = frame(p, img, self);
  if (f->w)
    picture(texOf(p, f), 0, 0, (float)f->w, (float)f->h, x, y, (float)(p->ox - f->x), (float)(p->oy - f->y), xs, ys,
            ang, col, al);
}
float draw_sprite_ext(Instance* s, Instance*, float n, float img, float x, float y, float xs, float ys, float ang,
                      float col, float al) {
  float c[4] = {col, col, col, col};
  sprite4(s, n, img, x, y, xs, ys, ang, c, al);
  return 0;
}
float draw_sprite(Instance* s, Instance* o, float n, float img, float x, float y) {
  return draw_sprite_ext(s, o, n, img, x, y, 1, 1, 0, 0xffffff, alpha_);
}
float draw_self(Instance* s, Instance* o) {
  return draw_sprite_ext(s, o, s->sprite_index, s->image_index, s->x, s->y, s->image_xscale, s->image_yscale,
                         s->image_angle, s->image_blend, s->image_alpha);
}
float draw_sprite_general(Instance* self, Instance*, float n, float img, float l, float t, float w, float h, float x,
                          float y, float xs, float ys, float rot, float c1, float c2, float c3, float c4, float al) {
  Sprite* p = spr(n);
  if (!p)
    return 0;
  const Frame* f = frame(p, img, self);
  float c[4] = {c1, c2, c3, c4}, L = std::max(l, (float)f->x), T = std::max(t, (float)f->y),
        Rr = std::min(l + w, (float)f->x + f->w), B = std::min(t + h, (float)f->y + f->h);
  if (Rr > L && B > T)
    picture(texOf(p, f), L - f->x, T - f->y, Rr - L, B - T, x, y, l - L, t - T, xs, ys, rot, c, al);
  return 0;
}
float draw_sprite_tiled_ext(Instance* self, Instance* o, float n, float img, float x, float y, float xs, float ys,
                            float col, float al) {
  Sprite* p = spr(n);
  float w = p ? p->w * std::fabs(xs) : 0, h = p ? p->h * std::fabs(ys) : 0;
  if (w < 1 || h < 1)
    return 0;
  float det = M.a * M.d - M.b * M.c, lx = 1e9, ly = 1e9, hx = -1e9, hy = -1e9;
  for (int i = 0; i < 4; i++) {
    float sx = (i & 1 ? tgt->w : 0) - M.x, sy = (i & 2 ? tgt->h : 0) - M.y, X = (M.d * sx - M.b * sy) / det,
          Y = (-M.c * sx + M.a * sy) / det;
    lx = std::min(lx, X);
    hx = std::max(hx, X);
    ly = std::min(ly, Y);
    hy = std::max(hy, Y);
  }
  if (tgt == screen && xs == 1 && ys == 1 && (int)col == 0xffffff) {
    const Frame* f = frame(p, img, self);
    float X0 = x + std::floor((lx - x) / w) * w - w, Y0 = y + std::floor((ly - y) / h) * h - h,
          m[6] = {M.a, M.b, M.a * X0 + M.b * Y0 + M.x, M.c, M.d, M.c * X0 + M.d * Y0 + M.y};
    if (f->w && beTiled(texOf(p, f), f->x, f->y, p->w, p->h, (int)((hx - lx) / w) + 3, (int)((hy - ly) / h) + 3, al, m))
      return 0;
  }
  for (float Y = y + std::floor((ly - y) / h) * h - h; Y < hy + h; Y += h)
    for (float X = x + std::floor((lx - x) / w) * w - w; X < hx + w; X += w)
      draw_sprite_ext(self, o, n, img, X + p->ox * xs, Y + p->oy * ys, xs, ys, 0, col, al);
  return 0;
}
float draw_sprite_tiled(Instance* s, Instance* o, float n, float img, float x, float y) {
  return draw_sprite_tiled_ext(s, o, n, img, x, y, 1, 1, 0xffffff, alpha_);
}
float sprite_exists(float s) {
  return s >= 0 && s < sprites.size() && !sprites[(int)s].f.empty();
}
float sprite_get_number(float s) {
  return (float)spriteFrames(s);
}
float sprite_get_width(float s) {
  return sprite_exists(s) != 0 ? sprites[(int)s].w : 0;
}
float sprite_get_height(float s) {
  return sprite_exists(s) != 0 ? sprites[(int)s].h : 0;
}
static float newSprite(int pic, int w, int h, int ox, int oy) {
  if (pic == -1)
    return -1;
  rt_lookVer++;
  Sprite s{w, h, ox, oy, false, 0, 0, w - 1, h - 1, {{0, 0, (short)w, (short)h, pic, -1}}};
  sprites.push_back(s);
  return (float)sprites.size() - 1;
}
float sprite_delete(float s) {
  if (s >= N_sprite && s < sprites.size() && !sprites[(int)s].f.empty()) {
    rt_lookVer++;
    beDrop(sprites[(int)s].f[0].pix);
    sprites[(int)s].f.clear();
  }
  return 0;
}
float sprite_save(float, float, const Str&) {
  return 0;
}
static std::map<std::string, int> shots; // saved screens
static float lastShot = -1; // sprite made from the last saved screen (the pause menu's background)
static int shotSlot = -1;   // its slot in `sprites`, reused for each saved screen
void gfxDropShot() {
  if (lastShot >= 0)
    sprite_delete(lastShot);
  lastShot = -1;
}
// pictures taken from the screen are numbered -2, -3 ...; -1 means it did not work
float screen_save(const Str& n) {
  auto f = shots.find(n.c());
  if (f != shots.end())
    beDrop(f->second);
  shots[n.c()] = beGrab(screen, 0, 0, CANVAS_W, CANVAS_H);
  files["shot"] = "";
  return 0;
}
float sprite_add(const Str& n, float, float, float, float ox, float oy) {
  auto f = shots.find(n.c());
  if (f == shots.end())
    return -1;
  sprite_delete(lastShot);
  lastShot = -1;
  int p = f->second;
  shots.erase(f); // only the pause menu does this, and it forgets its picture on restart and quit
  if (p != -1) {
    rt_lookVer++;
    Sprite s{CANVAS_W, CANVAS_H, (int)ox, (int)oy, false, 0, 0, CANVAS_W - 1, CANVAS_H - 1,
            {{0, 0, (short)CANVAS_W, (short)CANVAS_H, p, -1}}};
    if (shotSlot < 0 || shotSlot >= (int)sprites.size()) {
      sprites.push_back(s);
      shotSlot = (int)sprites.size() - 1;
    } else
      sprites[shotSlot] = s;
    return lastShot = (float)shotSlot;
  }
  Sprite empty{CANVAS_W, CANVAS_H, (int)ox, (int)oy, false, 0, 0, CANVAS_W - 1, CANVAS_H - 1,
               {{0, 0, 0, 0, -1, -1}}};
  if (shotSlot < 0 || shotSlot >= (int)sprites.size()) {
    sprites.push_back(empty);
    shotSlot = (int)sprites.size() - 1;
  } else
    sprites[shotSlot] = empty;
  return (float)shotSlot;
} // no memory for the picture: an empty one, because the pause menu only lets go while it exists
// ---- shapes
static void rect4(float x1, float y1, float x2, float y2, float c1, float c2, float c3, float c4, bool outline) {
  if (x2 < x1)
    std::swap(x1, x2);
  if (y2 < y1)
    std::swap(y1, y2);
  if (outline) {
    draw_line_color(x1, y1, x2, y1, c1, c2);
    draw_line_color(x2, y1, x2, y2, c2, c3);
    draw_line_color(x2, y2, x1, y2, c3, c4);
    draw_line_color(x1, y2, x1, y1, c4, c1);
    return;
  }
  x2 += 1;
  y2 += 1;
  quad(vtx(x1, y1, 0, 0, c1, alpha_), vtx(x2, y1, 0, 0, c2, alpha_), vtx(x2, y2, 0, 0, c3, alpha_),
       vtx(x1, y2, 0, 0, c4, alpha_), none);
}
float draw_rectangle(float a, float b, float c, float d, float o) {
  rect4(a, b, c, d, colour_, colour_, colour_, colour_, T(o));
  return 0;
}
float draw_rectangle_color(float a, float b, float c, float d, float c1, float c2, float c3, float c4, float o) {
  rect4(a, b, c, d, c1, c2, c3, c4, T(o));
  return 0;
}
float draw_circle_color(float x, float y, float r, float c1, float c2, float o) {
  enum { N = 24 };
  static float C[N + 1], S[N + 1];
  if (!C[0])
    for (int i = 0; i <= N; i++) {
      C[i] = rt_sind(i * 360.0f / N, 1);
      S[i] = rt_sind(i * 360.0f / N, 0);
    }
  if (T(o)) {
    for (int i = 0; i < N; i++)
      draw_line_color(x + r * C[i], y - r * S[i], x + r * C[i + 1], y - r * S[i + 1], c2, c2);
    return 0;
  }
  V m = vtx(x, y, 0, 0, c1, alpha_), p = vtx(x + r * C[0], y - r * S[0], 0, 0, c2, alpha_), q = p, e = p;
  auto at = [&](V& v, int i) {
    float X = x + r * C[i], Y = y - r * S[i];
    v.x = M.a * X + M.b * Y + M.x;
    v.y = M.c * X + M.d * Y + M.y;
  };
  for (int i = 0; i < N; i += 2) {
    at(q, i + 1);
    at(e, i + 2);
    quad(m, p, q, e, none);
    p = e;
  }
  return 0;
}
float draw_circle(float x, float y, float r, float o) {
  return draw_circle_color(x, y, r, colour_, colour_, o);
}
float draw_triangle_color(float x1, float y1, float x2, float y2, float x3, float y3, float a, float b, float c,
                          float o) {
  if (T(o)) {
    draw_line_color(x1, y1, x2, y2, a, b);
    draw_line_color(x2, y2, x3, y3, b, c);
    draw_line_color(x3, y3, x1, y1, c, a);
  } else
    tri(vtx(x1, y1, 0, 0, a, alpha_), vtx(x2, y2, 0, 0, b, alpha_), vtx(x3, y3, 0, 0, c, alpha_), none);
  return 0;
}
float draw_line_width_color(float x1, float y1, float x2, float y2, float w, float a, float b) {
  x1 += .5f;
  y1 += .5f;
  x2 += .5f;
  y2 += .5f;
  float d = point_distance(x1, y1, x2, y2);
  if (d < .001f) {
    d = 1;
    x2 = x1 + 1;
  }
  float nx = -(y2 - y1) / d * w / 2, ny = (x2 - x1) / d * w / 2;
  quad(vtx(x1 + nx, y1 + ny, 0, 0, a, alpha_), vtx(x2 + nx, y2 + ny, 0, 0, b, alpha_),
       vtx(x2 - nx, y2 - ny, 0, 0, b, alpha_), vtx(x1 - nx, y1 - ny, 0, 0, a, alpha_), none);
  return 0;
}
float draw_line_width(float a, float b, float c, float d, float w) {
  return draw_line_width_color(a, b, c, d, w, colour_, colour_);
}
float draw_line_color(float a, float b, float c, float d, float p, float q) {
  return draw_line_width_color(a, b, c, d, 1, p, q);
}
static std::vector<V> strip;
static Tex stripT;
static Target* surface(float s) {
  int i = (int)s - SURF;
  return i >= 0 && i < (int)surf.size() ? surf[i] : nullptr;
}
static Tex texOf(Target* s) {
  return beSurface(s);
}
float surface_get_texture(float s) {
  return s;
}
float draw_primitive_begin_texture(float, float t) {
  strip.clear();
  Target* s = surface(t);
  stripT = s ? texOf(s) : none;
  return 0;
}
float draw_vertex_texture(float x, float y, float u, float v) {
  strip.push_back(vtx(x, y, u * stripT.w, v * stripT.h, colour_, alpha_));
  return 0;
}
float draw_primitive_end() {
  for (size_t i = 2; i < strip.size(); i++)
    tri(strip[i - 2], strip[i - 1], strip[i], stripT);
  strip.clear();
  return 0;
}
float mp_grid_draw(float g) {
  float x, y, w, h;
  for (int j = 0; j < gridH(g); j++)
    for (int i = 0; i < gridW(g); i++) {
      bool b = gridBlocked(g, i, j, x, y, w, h);
      rect4(x, y, x + w - 1, y + h - 1, b ? 255 : 0x8000, b ? 255 : 0x8000, b ? 255 : 0x8000, b ? 255 : 0x8000, false);
    }
  return 0;
}
// ---- state
float draw_set_alpha(float a) {
  alpha_ = a;
  return 0;
}
float draw_set_blend_mode(float b) {
  blend = (int)b;
  return 0;
}
float draw_set_color(float c) {
  colour_ = c;
  return 0;
}
float draw_set_colour(float c) {
  colour_ = c;
  return 0;
}
float draw_set_font(float f) {
  font = langFont((int)f);
  return 0;
}
float draw_set_halign(float a) {
  halign = (int)a;
  return 0;
}
float draw_set_valign(float a) {
  valign = (int)a;
  return 0;
}
float d3d_set_fog(float on, float c, float, float) {
  fog = T(on);
  fogC = (Px)(int)c;
  return 0;
}
float texture_set_interpolation(float) {
  return 0;
}
float draw_clear_alpha(float c, float a) {
  beClear(((Px)(int)c & 0xffffff) | (Px)(clamp(a, 0, 1) * 255 + .5f) << 24);
  return 0;
}
float draw_clear(float c) {
  return draw_clear_alpha(c, 1);
}
static float vpx, vpy, vpw = CANVAS_W, vph = CANVAS_H; // where the current view lands on the target
float d3d_set_projection_ortho(float x, float y, float w, float h, float a) {
  if (w && h)
    M = tgt == screen ? ortho(x, y, w, h, a, vpx, vpy, vpw, vph)
                      : ortho(x, y, w, h, a, 0, 0, (float)tgt->w, (float)tgt->h);
  return 0;
}
static float guiW, guiH;
static void guiView() {
  vpx = vpy = 0;
  vpw = CANVAS_W;
  vph = CANVAS_H;
  M = ortho(0, 0, guiW, guiH, 0, 0, 0, CANVAS_W, CANVAS_H);
}
static bool inGui;
float display_set_gui_size(float w, float h) {
  if (w > 0 && h > 0) {
    guiW = w;
    guiH = h;
    if (inGui)
      guiView();
  }
  return 0;
}
// ---- text: '#' starts a new line, "\#" is a real #
static std::vector<std::string> lines(const Str& s) {
  std::vector<std::string> l(1);
  for (const char* p = s.c(); *p; p++) {
    if (*p == '\\' && p[1] == '#') {
      l.back() += '#';
      p++;
    } else if (*p == '#' || *p == '\n')
      l.emplace_back();
    else if (*p != '\r')
      l.back() += *p;
  }
  return l;
}
static Font* fnt() {
  return font >= 0 && font < (int)fonts.size() ? &fonts[font] : &fonts[0];
}
Glyph* fontGlyph(Font* f, int ch) {
  if (!f)
    return nullptr;
  if (ch >= 0 && ch < 256)
    return f->map[ch];
  auto it = std::lower_bound(f->g.begin(), f->g.end(), ch, [](const Glyph& g, int c) {
    return g.ch < c;
  });
  return it != f->g.end() && it->ch == ch ? &*it : nullptr;
}
static int width(Font* f, const std::string& s) {
  int w = 0;
  for (const char* p = s.c_str(); *p;) {
    int cp = utf8Decode(p);
    if (Glyph* g = fontGlyph(f, cp))
      w += g->shift;
  }
  return w;
}
static int widthRange(Font* f, const char* p, const char* e) {
  int w = 0;
  while (p < e) {
    int cp = (unsigned char)*p < 0x80 ? (unsigned char)*p++ : utf8Decode(p);
    if (Glyph* g = fontGlyph(f, cp))
      w += g->shift;
  }
  return w;
}
static inline V textV(float x, float y, float u, float v, float col, float al) {
  int c = (int)col;
  return {x, y, u, v, (float)(c & 255), (float)(c >> 8 & 255), (float)(c >> 16 & 255), al};
}
static bool inFrame; // every picture starts with a clear: what is drawn on the screen between two pictures is never
                     // seen (the date of a home: 200 texts, 45 ms on a PSP)
static void text(float x, float y, const Str& s, const float* col, float al, float xs, float ys, float ang) {
  if (tgt == screen && !inFrame && !taking)
    return;
  Font* f = fnt();
  const char* first = s.c();
  bool simple = true;
  for (const char* p = first; *p; p++)
    if (*p == '#' || *p == '\\' || *p == '\n' || *p == '\r') {
      simple = false;
      break;
    }
  std::vector<std::string> multi;
  if (!simple)
    multi = lines(s);
  int nl = simple ? 1 : (int)multi.size();
  float top = valign == 1 ? -(float)(f->height * nl / 2) : valign == 2 ? -(float)(f->height * nl) : 0;
  Tex t = bePicture(f->img.pix, f->img.w, f->img.h);
  float ca = 1, sa = 0;
  if (ang != 0) {
    ca = rt_sind(ang, 1);
    sa = rt_sind(ang, 0);
  }
  const float A = M.a * ca * xs - M.b * sa * xs;
  const float B = M.a * sa * ys + M.b * ca * ys;
  const float C = M.c * ca * xs - M.d * sa * xs;
  const float D = M.c * sa * ys + M.d * ca * ys;
  const bool flat = col[0] == col[1] && col[1] == col[2] && col[2] == col[3];
  auto line = [&](const char* p, const char* e, float py) {
    int w = widthRange(f, p, e);
    float org = halign == 1 ? -(float)(w / 2) : halign == 2 ? -(float)w : 0, px = org;
    while (p < e) {
      int cp = (unsigned char)*p < 0x80 ? (unsigned char)*p++ : utf8Decode(p);
      Glyph* g = fontGlyph(f, cp);
      if (!g)
        continue;
      if (g->w && g->h) {
        float ox = px + g->offset, oy = py;
        float lx = x + ca * ox * xs + sa * oy * ys, ly = y - sa * ox * xs + ca * oy * ys;
        float X0 = M.a * lx + M.b * ly + M.x, Y0 = M.c * lx + M.d * ly + M.y;
        float gw = (float)g->w, gh = (float)g->h, X1 = X0 + A * gw, Y1 = Y0 + C * gw, X2 = X1 + B * gh,
              Y2 = Y1 + D * gh, X3 = X0 + B * gh, Y3 = Y0 + D * gh;
        float U0 = (float)g->x, V0 = (float)g->y, U1 = U0 + gw, V1 = V0 + gh;
        if (flat) {
          V q[4] = {textV(X0, Y0, U0, V0, col[0], al), textV(X1, Y1, U1, V0, col[0], al),
                    textV(X2, Y2, U1, V1, col[0], al), textV(X3, Y3, U0, V1, col[0], al)};
          quad(q[0], q[1], q[2], q[3], t);
        } else {
          float a = w ? (px - org) / w : 0, b = w ? a + (float)g->shift / w : 1,
                c4[4] = {merge_color(col[0], col[1], a), merge_color(col[0], col[1], b), merge_color(col[3], col[2], b),
                         merge_color(col[3], col[2], a)};
          V q[4] = {textV(X0, Y0, U0, V0, c4[0], al), textV(X1, Y1, U1, V0, c4[1], al),
                    textV(X2, Y2, U1, V1, c4[2], al), textV(X3, Y3, U0, V1, c4[3], al)};
          quad(q[0], q[1], q[2], q[3], t);
        }
      }
      px += g->shift;
    }
  };
  if (simple)
    line(first, first + strlen(first), top);
  else
    for (int i = 0; i < nl; i++)
      line(multi[i].c_str(), multi[i].c_str() + multi[i].size(), top + (float)i * f->height);
}
// Pixel fonts on the HUD: the line tilts and moves as asked, but every glyph stays upright on the pixel grid
static void pixelText(float x, float y, const Str& s, const float* col, float al, float ang) {
  if (tgt == screen && !inFrame && !taking)
    return;
  Font* f = fnt();
  auto l = lines(s);
  float top = valign == 1   ? -(float)(f->height * (int)l.size() / 2)
              : valign == 2 ? -(float)(f->height * (int)l.size())
                            : 0;
  Tex t = bePicture(f->img.pix, f->img.w, f->img.h);
  float c = 1, sn = 0;
  if (ang != 0) {
    c = rt_sind(ang, 1);
    sn = rt_sind(ang, 0);
  }
  for (size_t i = 0; i < l.size(); i++) {
    int w = width(f, l[i]);
    float org = halign == 1 ? -(float)(w / 2) : halign == 2 ? -(float)w : 0, px = org, py = top + (float)i * f->height;
    for (const char* q = l[i].c_str(); *q;) {
      int cp = utf8Decode(q);
      Glyph* g = fontGlyph(f, cp);
      if (!g)
        continue;
      float a = w ? (px - org) / w : 0, b = w ? a + (float)g->shift / w : 1,
            c4[4] = {merge_color(col[0], col[1], a), merge_color(col[0], col[1], b), merge_color(col[3], col[2], b),
                     merge_color(col[3], col[2], a)};
      float lx = px + g->offset, ly = py, rx = c * lx + sn * ly, ry = -sn * lx + c * ly;
      if (g->w && g->h)
        picture(t, (float)g->x, (float)g->y, (float)g->w, (float)g->h, std::floor(x + rx + .5f),
                std::floor(y + ry + .5f), 0, 0, 1, 1, 0, c4, al);
      px += g->shift;
    }
  }
}
float draw_text(float x, float y, const Str& s) {
  float c[4] = {colour_, colour_, colour_, colour_};
  text(x, y, s, c, alpha_, 1, 1, 0);
  return 0;
}
float draw_text_transformed(float x, float y, const Str& s, float xs, float ys, float a) {
  float c[4] = {colour_, colour_, colour_, colour_};
  text(x, y, s, c, alpha_, xs, ys, a);
  return 0;
}
float draw_text_pixel(float x, float y, const Str& s, float a) {
  float c[4] = {colour_, colour_, colour_, colour_};
  pixelText(x, y, s, c, alpha_, a);
  return 0;
}
float draw_text_color(float x, float y, const Str& s, float a, float b, float c, float d, float al) {
  float k[4] = {a, b, c, d};
  text(x, y, s, k, al, 1, 1, 0);
  return 0;
}
float draw_text_colour(float x, float y, const Str& s, float a, float b, float c, float d, float al) {
  return draw_text_color(x, y, s, a, b, c, d, al);
}
float string_width(const Str& s) {
  int w = 0;
  for (auto& l : lines(s))
    w = std::max(w, width(fnt(), l));
  return (float)w;
}
float string_height(const Str& s) {
  return (float)(fnt()->height * (int)lines(s).size());
}
// ---- surfaces
struct Saved {
  Target* t;
  Mat m;
  int x0, y0, x1, y1;
};
static std::vector<Saved> stack;
static void aim(Target* t) {
  beAim(t);
  tgt = t;
  cx0 = cy0 = 0;
  cx1 = t->w;
  cy1 = t->h;
}
float surface_create(float w, float h) {
  int W = (int)w, H = (int)h;
  if (W < 1 || H < 1 || W > 8192 || H > 8192)
    return -1;
  surf.push_back(beCreate(W, H));
  return (float)(SURF + (int)surf.size() - 1);
}
float surface_exists(float s) {
  return surface(s) != nullptr;
}
float surface_free(float s) {
  Target* t = surface(s);
  if (!t)
    return 0;
  for (auto& k : stack)
    if (k.t == t)
      k.t = screen;
  if (tgt == t)
    aim(screen);
  beFree(t);
  surf[(int)s - SURF] = nullptr;
  return 0;
}
void surfaceNames(
    const void* q, size_t n,
    std::vector<uint32_t>& out) { // compared as whole numbers: the memory also holds other things, and a real PSP stops
                                  // the program when a float compare meets an invalid number
  auto* p = (const uint32_t*)q;
  auto* e = p + n / 4;
  static_assert(SURF >= 1 << 22 && SURF < 1 << 23, "floats here are 0.5 apart");
  for (; p + 4 <= e; p += 4) {
    uint32_t a = p[0], b = p[1], c = p[2], d = p[3];
    if (!(a | b | c | d))
      continue;
    if (surfaceWord(a))
      out.push_back(surfaceOf(a));
    if (surfaceWord(b))
      out.push_back(surfaceOf(b));
    if (surfaceWord(c))
      out.push_back(surfaceOf(c));
    if (surfaceWord(d))
      out.push_back(surfaceOf(d));
  } // three quarters are zeros
  for (; p < e; p++)
    if (surfaceWord(*p))
      out.push_back(surfaceOf(*p));
}
int surfaceCount() {
  int n = 0;
  for (auto* t : surf)
    n += t != nullptr;
  return n;
}
// ---- the credits' light (ours, see gfx.h)
static float glowRoom = -1;
float glow_start(float text) {
  glowRoom = R.room;
  beGlowStart(surface(text));
  return 0;
}
float glow_step() {
  beGlowStep();
  return 0;
}
float glow_spot(Instance* self, Instance*, float col) {
  Sprite* p = spr(self->sprite_index);
  if (!p)
    return 0;
  const Frame* f = frame(p, self->image_index, self);
  if (f->w)
    beGlowSpot({f->pix, f->w, f->h, (float)(p->ox - f->x), (float)(p->oy - f->y), self->x, self->y, self->image_xscale,
                self->image_angle, (Px)(int)col});
  return 0;
}
float glow_draw(float col, float al) {
  const float m[6] = {M.a, M.b, M.x, M.c, M.d, M.y};
  beGlowDraw(m, (Px)(int)col, al);
  return 0;
}
void surfaceSweep(const std::vector<uint32_t>& names, const std::vector<uint32_t>& active) {
  if (glowRoom >= 0 && glowRoom != R.room)
    glowRoom = -1, beGlowStop(); // the game often makes a new surface without freeing the old one
  std::vector<bool> held(surf.size()), keep(surf.size());
  for (uint32_t k : names)
    if (k < held.size())
      held[k] = true;
  for (uint32_t k : active)
    if (k < keep.size())
      keep[k] = true;
  for (size_t i = 0; i < surf.size(); i++)
    if (surf[i] && !held[i])
      surface_free((float)(SURF + (int)i));
    else if (surf[i] && !keep[i]) {
      if (tgt == surf[i])
        aim(screen);
      beForget(surf[i]); // pixels of a persistent room we left: the game keeps the surface number, not its picture
    }
}
float surface_get_width(float s) {
  Target* t = surface(s);
  return t ? t->w : 0;
}
float surface_get_height(float s) {
  Target* t = surface(s);
  return t ? t->h : 0;
}
float surface_set_target(float s) {
  Target* t = surface(s);
  if (!t) {
    rt_warn("drawing to a missing surface");
    return 0;
  }
  stack.push_back({tgt, M, cx0, cy0, cx1, cy1});
  aim(t);
  M = Mat();
  return 1;
}
float surface_reset_target() {
  if (stack.empty())
    return 0;
  Saved s = stack.back();
  stack.pop_back();
  beAim(s.t);
  tgt = s.t;
  M = s.m;
  cx0 = s.x0;
  cy0 = s.y0;
  cx1 = s.x1;
  cy1 = s.y1;
  return 0;
}
float surface_save(float, const Str&) {
  return 0;
}
float draw_surface_part_ext(float s, float l, float t, float w, float h, float x, float y, float xs, float ys, float c,
                            float al) {
  Target* p = surface(s);
  float k[4] = {c, c, c, c};
  if (p)
    picture(texOf(p), l, t, w, h, x, y, 0, 0, xs, ys, 0, k, al);
  return 0;
}
float draw_surface_ext(float s, float x, float y, float xs, float ys, float rot, float c, float al) {
  Target* p = surface(s);
  float k[4] = {c, c, c, c};
  if (p)
    picture(texOf(p), 0, 0, (float)p->w, (float)p->h, x, y, 0, 0, xs, ys, rot, k, al);
  return 0;
}
float draw_surface(float s, float x, float y) {
  return draw_surface_ext(s, x, y, 1, 1, 0, 0xffffff, alpha_);
}
float draw_surface_stretched(float s, float x, float y, float w, float h) {
  Target* p = surface(s);
  return p ? draw_surface_ext(s, x, y, w / p->w, h / p->h, 0, 0xffffff, alpha_) : 0;
}
float sprite_create_from_surface(float s, float x, float y, float w, float h, float, float, float ox, float oy) {
  Target* p = surface(s);
  if (!p || x < 0 || y < 0 || x + w > p->w || y + h > p->h)
    return -1;
  return newSprite(beGrab(p, (int)x, (int)y, (int)w, (int)h), (int)w, (int)h, (int)ox, (int)oy);
}
// ---- a frame
static void backgrounds(bool fore) {
  for (int i = 0; i < 8; i++)
    if (T(R.background_visible[i]) && here->bg[i].fore == fore && R.background_index[i] >= 0 &&
        R.background_index[i] < images.size()) {
      Image& b = images[(int)R.background_index[i]];
      Tex t = bePicture(b.pix, b.w, b.h);
      float c = R.background_blend[i], k[4] = {c, c, c, c}, x0 = R.background_x[i], y0 = R.background_y[i];
      int nx = here->bg[i].ht ? here->w / b.w + 2 : 0, ny = here->bg[i].vt ? here->h / b.h + 2 : 0;
      for (int y = -(ny > 0); y <= ny; y++)
        for (int x = -(nx > 0); x <= nx; x++)
          picture(t, 0, 0, (float)b.w, (float)b.h, x0 + x * b.w, y0 + y * b.h, 0, 0, 1, 1, 0, k, R.background_alpha[i]);
    }
}
static bool viewOn(int i) {
  return T(R.view_enabled) ? T(R.view_visible[i]) && R.view_wview[i] > 0 && R.view_hview[i] > 0 : i == 0;
}
static void portScale(float& kx, float& ky) {
  float w = 0, h = 0;
  for (int i = 0; i < 8; i++)
    if (viewOn(i)) {
      w = std::max(w, R.view_xport[i] + R.view_wport[i]);
      h = std::max(h, R.view_yport[i] + R.view_hport[i]);
    }
  kx = w > 0 ? CANVAS_W / w : 1;
  ky = h > 0 ? CANVAS_H / h : 1;
}
// runs of walls and furniture that stand still, drawn as one piece until something about them changes
struct Wall {
  Instance* i;
  float id, img, blend, alpha;
  int moves;
  bool operator==(const Wall& o) const {
    return i == o.i && moves == o.moves && id == o.id && img == o.img && blend == o.blend && alpha == o.alpha;
  }
};
struct Run {
  std::vector<Wall> w;
  Mesh* m;
};
static std::unordered_map<int, Run> runs;
bool runsStale;
static void dropRuns() {
  runsStale = false;
  rt_lookVer++;
  for (auto& r : runs)
    beMeshFree(r.second.m);
  runs.clear();
}
static Mesh* runMesh(const std::vector<Wall>& w) {
  auto f = runs.find((int)w[0].id);
  if (f != runs.end()) {
    if (f->second.w == w)
      return f->second.m;
    beMeshFree(f->second.m);
    runs.erase(f);
  }
  if (runs.size() > 200)
    dropRuns();
  std::vector<Quad> q;
  Mat keep = M;
  M = Mat();
  taking = &q;
  for (auto& k : w)
    if (!rt_event(k.i, k.i, 8, 0))
      draw_self(k.i, k.i);
  taking = nullptr;
  M = keep;
  Mesh* m = beQuads(q);
  if (m)
    runs[(int)w[0].id] = {w, m};
  return m;
}
// The club's floor: up to 151 tiles side by side, each a picture, a frame and a light added on top (objDanceFloor's
// Draw event). Tiles side by side do not overlap, so all pictures, then all frames, then all lights look the same, with
// 3 changes of blending instead of 300. Some spots hold several tiles (up to 8): those go in layers, one after the
// other. Same random numbers in the same order. False: something is not as usual, draw one by one
static int danceObj = -1;
#ifdef __PSP__
__attribute__((noinline, section(".text.zz_dance")))
#endif
static bool danceFloor(Instance* const* t, int n, bool (*seen)(Instance*, void*), void* arg) {
  static const float LIGHT[4] = {(float)r_sprDanceFloorLight0, (float)r_sprDanceFloorLight1,
                                 (float)r_sprDanceFloorLight2, (float)r_sprDanceFloorLight3};
  struct One {
    float xy[8];
    Px c[3];
    int light, layer;
  };
  static std::vector<One> one;
  static uint8_t stack[64][64];
  int layers = 0;
  static std::vector<float> xy;
  static std::vector<Px> col;
  if (blend || taking || tgt != screen)
    return false;
  Instance* f = t[0];
  Sprite* sp[6] = {spr(f->sprite_index), spr((float)r_sprDanceFloorFrame), spr(LIGHT[0]), spr(LIGHT[1]), spr(LIGHT[2]),
                   spr(LIGHT[3])};
  const Frame* fr[6];
  for (int k = 0; k < 6; k++) {
    if (!sp[k] || sp[k]->ox || sp[k]->oy)
      return false;
    fr[k] = frame(sp[k], f->image_index, f);
    if (fr[k]->x || fr[k]->y || fr[k]->w != 32 || fr[k]->h != 32)
      return false;
  }
  for (int k = 0; k < n; k++) {
    Instance* i = t[k];
    if (i->sprite_index != f->sprite_index || i->image_index != f->image_index || i->image_xscale != 1 ||
        i->image_yscale != 1 || i->image_angle != 0 || i->image_alpha != 1)
      return false;
    float a = (i->x - f->x) / 32 + 32, b = (i->y - f->y) / 32 + 32;
    if (!(a >= 0 && a < 64 && b >= 0 && b < 64) || a != (int)a || b != (int)b)
      return false;
  }
  memset(stack, 0, sizeof stack);
  one.clear();
  for (int k = 0; k < n; k++) {
    Instance* i = t[k];
    float at = i->v_index.get(0), half = floor_(at * .5f);
    int light = -1;
    for (int q = 0; q < 4; q++)
      if (eq(half, (float)q))
        i->v_light = LIGHT[light = q];
    if (lt(at, 3.5f))
      i->v_index.fill(at + .5f);
    else
      i->v_index.fill(0.f);
    if (light < 0)
      for (int q = 0; q < 4; q++)
        if (i->v_light == LIGHT[q])
          light = q;
    float r1 = random_(.25f), r2 = random_(1.f);
    int layer = stack[(int)((i->y - f->y) / 32 + 32)][(int)((i->x - f->x) / 32 + 32)]++;
    if (light < 0 || !seen(i, arg))
      continue;
    One o;
    for (int q = 0; q < 4; q++) {
      float x = i->x + (q == 1 || q == 2 ? 32.f : 0.f), y = i->y + (q > 1 ? 32.f : 0.f);
      o.xy[q * 2] = M.a * x + M.b * y + M.x;
      o.xy[q * 2 + 1] = M.c * x + M.d * y + M.y;
    }
    if (outside(o.xy[0], o.xy[2], o.xy[4], o.xy[6], cx0, cx1) || outside(o.xy[1], o.xy[3], o.xy[5], o.xy[7], cy0, cy1))
      continue;
    float b = i->image_blend, d = i->c2().v_sdir;
    o.c[0] = (Px)(int)b;
    o.c[1] = (Px)(int)merge_color(b, 16777215.f, .5f + lengthdir_x(.5f, d * 12.f));
    o.c[2] = (Px)(int)merge_color(0, merge_color(b, merge_color(65535.f, 255.f, .25f + r1), r2),
                                  .5f + lengthdir_x(.5f, d * 30.f));
    o.light = light;
    o.layer = layer;
    layers = std::max(layers, layer + 1);
    one.push_back(o);
  }
  for (int l = 0; l < layers; l++)
    for (int k = 0; k < 6; k++) {
      xy.clear();
      col.clear();
      for (auto& o : one)
        if (o.layer == l)
          if (k < 2 || o.light == k - 2) {
            xy.insert(xy.end(), o.xy, o.xy + 8);
            col.push_back(o.c[std::min(k, 2)]);
          }
      blend = k > 1;
      if (!col.empty())
        beSame(texOf(sp[k], fr[k]), xy.data(), col.data(), (int)col.size());
    }
  blend = 0;
  return true;
}
struct Layer {
  int depth;
  std::vector<const Tile*> t;
  Mesh* mesh;
};
static std::vector<Layer> layers;
static int layersVer = -1;
static void room() {
  if (runsStale)
    dropRuns();
  if (layersVer != tilesVer) {
    layersVer = tilesVer;
    dropRuns();
    for (auto& l : layers)
      beMeshFree(l.mesh);
    layers.clear();
    std::map<int, std::vector<const Tile*>> m;
    for (auto& t : tiles)
      if (t.w > 0)
        m[t.depth].push_back(&t);
    for (auto& l : m) {
      layers.push_back({l.first, std::move(l.second), nullptr});
      layers.back().mesh = beMesh(layers.back().t);
    }
  }
  struct Seen {
    int ver = -1, kind = 0, next = 0;
    Mesh* m = nullptr;
  }; // what was found at a place of the list, true until rt_lookVer changes. 1: a run up to `next`, 2: no run begins
     // here, 3: nothing to draw
  struct Item {
    float depth;
    int order;
    Instance* i;
    int layer;
    bool operator==(const Item& o) const {
      return depth == o.depth && order == o.order && i == o.i && layer == o.layer;
    }
  };
  static std::vector<Item> list;
  static std::vector<Seen> seen;
  static int listVer = -1, tilesWere = -1;
  auto& all = rt_all();
  if (listVer != rt_listVer || tilesWere != tilesVer) {
    listVer = rt_listVer;
    tilesWere = tilesVer;
    rt_lookVer++;
    list.clear();
    for (size_t k = 0; k < all.size(); k++)
      if (!all[k]->dead && all[k]->active && T(all[k]->visible))
        list.push_back(
            {all[k]->depth, (int)k, all[k],
             0}); // same depth: oldest underneath (guns, records and the pool chair are placed after what they lie on)
    for (size_t k = 0; k < layers.size(); k++)
      if (!layerHidden.count(layers[k].depth))
        list.push_back({(float)layers[k].depth, -0x7fffffff, nullptr, (int)k});
    std::sort(list.begin(), list.end(), [](const Item& a, const Item& b) {
      return a.depth != b.depth ? a.depth > b.depth : a.order < b.order;
    });
    seen.assign(list.size(), Seen());
  } // mostly the same as last time: then so is the order
  const float k[4] = {0xffffff, 0xffffff, 0xffffff, 0xffffff};
  float det = M.a * M.d - M.b * M.c, lx = 1e9, ly = 1e9, hx = -1e9, hy = -1e9;
  for (int i = 0; i < 4; i++) {
    float sx = (i & 1 ? cx1 : cx0) - M.x, sy = (i & 2 ? cy1 : cy0) - M.y, X = (M.d * sx - M.b * sy) / det,
          Y = (-M.c * sx + M.a * sy) / det;
    lx = std::min(lx, X - 1);
    hx = std::max(hx, X + 1);
    ly = std::min(ly, Y - 1);
    hy = std::max(hy, Y + 1);
  } // what the view can see
  auto& plain = rt_plain;
  if (plain.empty()) {
    plain.assign(NOBJECTS, 0);
    void *wall = nullptr, *solid = nullptr;
    for (int o = 0; o < NOBJECTS; o++) {
      if (!strcmp(OBJECTS[o].name, "objWall"))
        wall = rt_drawOf(o);
      if (!strcmp(OBJECTS[o].name, "objSolid"))
        solid = rt_drawOf(o);
      if (!strcmp(OBJECTS[o].name, "objDanceFloor"))
        danceObj = o;
    }
    for (int o = 0; o < NOBJECTS; o++) {
      void* f = rt_drawOf(o);
      plain[o] = !f || f == wall || f == solid;
    }
  } // objects that only draw their own picture (objSolid: and its shadow, 2,3 px away)
  auto inView = [&](Instance* i) {
    Sprite* s = spr(i->sprite_index);
    if (!s)
      return false;
    float r = (s->w + std::abs(s->ox)) * std::fabs(i->image_xscale) +
              (s->h + std::abs(s->oy)) * std::fabs(i->image_yscale) + 4;
    return i->x + r >= lx && i->x - r <= hx && i->y + r >= ly && i->y - r <= hy;
  };
  static std::vector<Wall> run;
  size_t tried = 0; // one try per run: the Mac has no ready-made ones
  for (size_t at = 0; at < list.size(); at++) {
    auto& e = list[at];
    Seen& was = seen[at];
    bool same = was.ver == rt_lookVer;
    if (same && was.kind == 3)
      continue;
    auto standing = [&](Instance* i) {
      return i && plain[(int)i->object_index] && i->still && !rt_young && !i->dead && i->active && T(i->visible) &&
             (i->image_speed == 0 || spriteFrames(i->sprite_index) < 2);
    };
    auto nothing = [&](Instance* i) {
      return i && plain[(int)i->object_index] && !spr(i->sprite_index);
    };
    if (!same && nothing(e.i)) {
      if (e.i->still)
        was = {rt_lookVer, 3};
      continue;
    } // helpers without a picture
    const float k6[6] = {M.a, M.b, M.x, M.c, M.d, M.y};
    if (!fog && same && was.kind == 1) {
      beMeshDraw(was.m, k6, lx, ly, hx, hy);
      at = was.next - 1;
      continue;
    }
    if (!fog && !same && at >= tried && standing(e.i)) {
      int ver = rt_lookVer;
      run.clear();
      size_t n = at;
      for (; n < list.size() && (nothing(list[n].i) || standing(list[n].i)); n++) {
        Instance* i = list[n].i;
        if (nothing(i))
          continue;
        run.push_back({i, i->id, i->image_index, i->image_blend, i->image_alpha, i->moves});
      }
      if (run.size() > 3)
        if (Mesh* m = runMesh(run)) {
          was = {ver, 1, (int)n, m};
          beMeshDraw(m, k6, lx, ly, hx, hy);
          at = n - 1;
          continue;
        }
      tried = n;
      for (size_t k = at; k < n; k++)
        if (!nothing(list[k].i))
          seen[k] = {ver, 2};
    }
    if (!e.i) {
      Layer& l = layers[e.layer];
      if (l.mesh) {
        const float m[6] = {M.a, M.b, M.x, M.c, M.d, M.y};
        beMeshDraw(l.mesh, m, lx, ly, hx, hy);
        continue;
      }
      for (auto* t : l.t) {
        if (t->x > hx || t->y > hy || t->x + t->w < lx || t->y + t->h < ly)
          continue;
        Image& b = images[t->bg];
        Tex x = bePicture(b.pix, b.w, b.h);
        picture(x, (float)t->u, (float)t->v, (float)t->w, (float)t->h, (float)t->x, (float)t->y, 0, 0, 1, 1, 0, k, 1);
      }
      continue;
    }
    if (e.i->object_index == danceObj && !fog) {
      static std::vector<Instance*> group;
      group.clear();
      size_t n = at;
      for (; n < list.size() && list[n].i && list[n].i->object_index == danceObj; n++)
        group.push_back(list[n].i);
      auto see = [](Instance* i, void* f) {
        return (*(decltype(inView)*)f)(i);
      };
      if (danceFloor(group.data(), (int)group.size(), see, &inView)) {
        at = n - 1;
        continue;
      }
    }
    Instance* i = e.i;
    if (i->dead || !i->active || !T(i->visible))
      continue;
    if (plain[(int)i->object_index] && !inView(i))
      continue;
    if (!rt_event(i, i, 8, 0))
      draw_self(i, i);
  }
}
void gfxPresentSkip() {
  bePresentSkip();
}
void gfxWarmFont(int font) {
  int i = langFont(font);
  if (i >= 0 && i < (int)fonts.size())
    beWarmPicture(fonts[i].img.pix);
}
void gfxWarmPauseFonts() {
  beClearPinned();
  gfxWarmFont(r_fntUnlock);
  gfxWarmFont(r_fntMenu);
}
// ---- runtime screens (achievements): the same picture state, set up for 480x270 screen coordinates
struct AchGfxSaved {
  Mat m;
  int blend, fog, halign, valign, font, cx0, cy0, cx1, cy1;
  Px fogC;
  float alpha, colour, vpx, vpy, vpw, vph;
};
static AchGfxSaved ags;
void gfxAchBegin() {
  ags = {M, blend, fog, halign, valign, font, cx0, cy0, cx1, cy1, fogC, alpha_, colour_, vpx, vpy, vpw, vph};
  aim(screen);
  M = Mat();
  blend = 0;
  fog = false;
  alpha_ = 1;
  colour_ = 0xffffff;
  font = 0;
  halign = valign = 0;
  vpx = vpy = 0;
  vpw = CANVAS_W;
  vph = CANVAS_H;
}
void gfxAchEnd() {
  M = ags.m;
  blend = ags.blend;
  fog = ags.fog;
  halign = ags.halign;
  valign = ags.valign;
  font = ags.font;
  cx0 = ags.cx0;
  cy0 = ags.cy0;
  cx1 = ags.cx1;
  cy1 = ags.cy1;
  fogC = ags.fogC;
  alpha_ = ags.alpha;
  colour_ = ags.colour;
  vpx = ags.vpx;
  vpy = ags.vpy;
  vpw = ags.vpw;
  vph = ags.vph;
}
void gfxDrawIcon(int fontIdx, float x, float y, float w, float h, int tint, float alpha) {
  if (fontIdx < 0 || fontIdx >= (int)fonts.size())
    return;
  Font& f = fonts[fontIdx];
  if (f.img.w <= 0 || f.img.h <= 0)
    return;
  Tex t = bePicture(f.img.pix, f.img.w, f.img.h);
  // picture() takes packed colours in the game's 0xBBGGRR order, as draw_set_color does
  float c[4] = {(float)tint, (float)tint, (float)tint, (float)tint};
  picture(t, 0, 0, (float)f.img.w, (float)f.img.h, x, y, 0, 0, w / f.img.w, h / f.img.h, 0, c, alpha);
}
float gfxTextWidth(int fontId, const char* s) {
  int id = langFont(fontId);
  Font* f = id >= 0 && id < (int)fonts.size() ? &fonts[id] : (fonts.empty() ? nullptr : &fonts[0]);
  return f && s ? (float)width(f, std::string(s)) : 0;
}
void drawFrame() {
  inFrame = true;
  beBegin();
  aim(screen);
  stack.clear();
  M = Mat();
  blend = 0;
  fog = false;
  vpx = vpy = 0;
  vpw = CANVAS_W;
  vph = CANVAS_H;
  draw_clear(T(R.background_showcolor) ? R.background_color : 0.0f);
  eventAll(8, 76, true);
  float kx, ky;
  portScale(kx, ky);
  for (int v = 0; v < 8; v++)
    if (viewOn(v)) {
      R.view_current = (float)v;
      bool on = T(R.view_enabled);
      aim(screen);
      stack.clear();
      vpx = on ? R.view_xport[v] * kx : 0;
      vpy = on ? R.view_yport[v] * ky : 0;
      vpw = on ? R.view_wport[v] * kx : CANVAS_W;
      vph = on ? R.view_hport[v] * ky : CANVAS_H;
      cx0 = std::max(0, iround(vpx));
      cy0 = std::max(0, iround(vpy));
      cx1 = std::min(CANVAS_W, iround(vpx + vpw));
      cy1 = std::min(CANVAS_H, iround(vpy + vph));
      M = on ? ortho(R.view_xview[v], R.view_yview[v], R.view_wview[v], R.view_hview[v], R.view_angle[v], vpx, vpy, vpw,
                     vph)
             : ortho(0, 0, (float)here->w, (float)here->h, 0, 0, 0, CANVAS_W, CANVAS_H);
      viewM = M;
      backgrounds(false);
      eventAll(8, 72, true);
      room();
      backgrounds(true);
      eventAll(8, 73, true);
      blend = 0;
      fog = false;
    }
  R.view_current = 0;
  aim(screen);
  stack.clear();
  inGui = true;
  if (!guiW) {
    guiW = R.view_wport[0] > 0 ? R.view_wport[0] : CANVAS_W;
    guiH = R.view_hport[0] > 0 ? R.view_hport[0] : CANVAS_H;
  }
  guiView();
  eventAll(8, 74, true);
  guiView();
  eventAll(8, 64, true);
  guiView();
  eventAll(8, 75, true);
  inGui = false;
  blend = 0;
  fog = false;
  achDraw();
  beEnd();
  inFrame = false;
}
void gfxMouse() { // display -> room, through view 0
  if (!input)
    return;
  float X = input->mx * CANVAS_W / DISPLAY_W, Y = input->my * CANVAS_H / DISPLAY_H;
  if (!T(R.view_enabled) || !(R.view_wview[0] > 0)) {
    R.mouse_x = X * R.room_width / CANVAS_W;
    R.mouse_y = Y * R.room_height / CANVAS_H;
    return;
  }
  float kx, ky;
  portScale(kx, ky);
  Mat m = ortho(R.view_xview[0], R.view_yview[0], R.view_wview[0], R.view_hview[0], R.view_angle[0],
                R.view_xport[0] * kx, R.view_yport[0] * ky, R.view_wport[0] * kx, R.view_hport[0] * ky);
  float d = m.a * m.d - m.b * m.c;
  X -= m.x;
  Y -= m.y;
  R.mouse_x = (m.d * X - m.b * Y) / d;
  R.mouse_y = (-m.c * X + m.a * Y) / d;
}
