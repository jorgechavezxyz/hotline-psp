// Fills triangles in plain software (Mac build). Exact and repeatable, so it is the reference picture for the PSP
// version.
#ifndef __PSP__
#include "gfx.h"
#include <algorithm>
#include <cmath>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
struct Soft : Target {
  std::vector<Px> px;
  Soft(int W, int H) : px(W * H) {
    w = W;
    h = H;
  }
};
static Soft screen(CANVAS_W, CANVAS_H);
static const Px* pixels;
static std::vector<std::vector<Px>*> made; // pictures made while playing: pix = -2, -3, ...
static int keepMade(std::vector<Px>* v) {
  for (size_t i = 0; i < made.size(); i++)
    if (!made[i]) {
      made[i] = v;
      return -2 - (int)i;
    }
  made.push_back(v);
  return -1 - (int)made.size();
}
bool gfxLoad(const std::string& dir) {     // only the pictures actually drawn get read from disk
  int fd = open((dir + "/pix.bin").c_str(), O_RDONLY);
  struct stat st;
  if (fd < 0 || fstat(fd, &st) || !st.st_size)
    return false;
  void* p = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (p == MAP_FAILED)
    return false;
  pixels = (const Px*)p;
  return true;
}
const uint32_t* canvas() {
  return screen.px.data();
}
Target* beScreen() {
  return &screen;
}
Target* beCreate(int w, int h) {
  return new Soft(w, h);
}
void beFree(Target* t) {
  delete (Soft*)t;
}
void beForget(Target* t) {
  Soft* s = (Soft*)t;
  if (!s || s == &screen)
    return;
  std::fill(s->px.begin(), s->px.end(), s->clear);
}
int gfxGiveBack() {
  return 0;
}
void beAim(Target*) {
}
void beClear(Px c) {
  tgt->clear = c;
  auto& p = ((Soft*)tgt)->px;
  std::fill(p.begin(), p.end(), c);
}
Tex bePicture(int pix, int w, int h) {
  Tex t;
  t.w = w;
  t.h = h;
  t.p = pix < 0 ? made[-2 - pix]->data() : pixels + pix;
  return t;
}
Tex beSurface(Target* s) {
  Tex t;
  t.w = s->w;
  t.h = s->h;
  t.p = ((Soft*)s)->px.data();
  return t;
}
int beGrab(Target* s, int x, int y, int w, int h) {
  auto* v = new std::vector<Px>;
  for (int j = 0; j < h; j++) {
    const Px* p = &((Soft*)s)->px[(y + j) * s->w + x];
    v->insert(v->end(), p, p + w);
  }
  return keepMade(v);
}
void beDrop(int pix) {
  if (pix > -2)
    return;
  size_t k = (size_t)(-2 - pix);
  if (k >= made.size())
    return;
  auto& m = made[k];
  delete m;
  m = nullptr;
}
Mesh* beQuads(const std::vector<Quad>&) {
  return nullptr;
}
bool beTiled(const Tex&, int, int, int, int, int, int, float, const float*) {
  return false;
}
Mesh* beMesh(const std::vector<const Tile*>&) {
  return nullptr;
}
void beMeshFree(Mesh*) {
}
void beMeshDraw(Mesh*, const float*, float, float, float, float) {
}
void beBegin() {
}
void beEnd() {
  if (paintScreen)
    for (auto& p : screen.px)
      p |= 0xff000000u;
}
void bePresentSkip() {
}
void beClearPinned() {
}
void beWarmPicture(int) {
}
static inline void put(Px& d, float r, float g, float b, float a) {
  float dr = d & 255, dg = d >> 8 & 255, db = d >> 16 & 255, da = d >> 24;
  a = a < 0 ? 0 : a > 1 ? 1 : a;
  float A = a * 255;
  auto q = [](float v) {
    return (Px)(v >= 255 ? 255 : v <= 0 ? 0 : (int)(v + .5f));
  };
  switch (blend) {
  case 1:
    r = r * a + dr;
    g = g * a + dg;
    b = b * a + db;
    A = A * a + da;
    break;
  case 2:
    r = r * a + dr * (1 - r / 255);
    g = g * a + dg * (1 - g / 255);
    b = b * a + db * (1 - b / 255);
    A = A * a + da * (1 - a);
    break;
  case 3:
    r = dr * (1 - r / 255);
    g = dg * (1 - g / 255);
    b = db * (1 - b / 255);
    A = da * (1 - a);
    break;
  default:
    r = r * a + dr * (1 - a);
    g = g * a + dg * (1 - a);
    b = b * a + db * (1 - a);
    A = A * a + da * (1 - a);
  }
  d = q(r) | q(g) << 8 | q(b) << 16 | q(A) << 24;
}
void beTri(const V& a, const V& b, const V& c, const Tex& t) {
  if (!paintScreen && tgt == &screen)
    return;
  if (!(std::fabs(a.x) + std::fabs(a.y) + std::fabs(b.x) + std::fabs(b.y) + std::fabs(c.x) + std::fabs(c.y) < 1e6f))
    return;
  int64_t x[3] = {(int64_t)std::lrint(a.x * 256), (int64_t)std::lrint(b.x * 256), (int64_t)std::lrint(c.x * 256)},
          y[3] = {(int64_t)std::lrint(a.y * 256), (int64_t)std::lrint(b.y * 256), (int64_t)std::lrint(c.y * 256)};
  int64_t area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
  if (!area)
    return;
  const V* v[3] = {&a, &b, &c};
  if (area < 0) {
    std::swap(x[1], x[2]);
    std::swap(y[1], y[2]);
    std::swap(v[1], v[2]);
    area = -area;
  }
  int X0 = std::max<int64_t>(cx0, std::min({x[0], x[1], x[2]}) >> 8),
      X1 = std::min<int64_t>(cx1 - 1, std::max({x[0], x[1], x[2]}) >> 8),
      Y0 = std::max<int64_t>(cy0, std::min({y[0], y[1], y[2]}) >> 8),
      Y1 = std::min<int64_t>(cy1 - 1, std::max({y[0], y[1], y[2]}) >> 8);
  int64_t ex[3], ey[3], w0[3];
  for (int i = 0; i < 3; i++) {
    int p = (i + 1) % 3, q = (i + 2) % 3;
    ex[i] = -(y[q] - y[p]);
    ey[i] = x[q] - x[p];
    bool tl = ex[i] > 0 || (ex[i] == 0 && ey[i] > 0);
    w0[i] = ex[i] * ((X0 << 8) + 128 - x[p]) + ey[i] * (((int64_t)Y0 << 8) + 128 - y[p]) - (tl ? 0 : 1);
  }
  float inv = 1.0f / area;
  bool flat = v[0]->r == v[1]->r && v[1]->r == v[2]->r && v[0]->g == v[1]->g && v[1]->g == v[2]->g &&
              v[0]->b == v[1]->b && v[1]->b == v[2]->b && v[0]->a == v[1]->a && v[1]->a == v[2]->a;
  for (int Y = Y0; Y <= Y1; Y++) {
    int64_t w[3] = {w0[0], w0[1], w0[2]};
    Px* row = &((Soft*)tgt)->px[Y * tgt->w];
    for (int X = X0; X <= X1; X++) {
      if ((w[0] | w[1] | w[2]) >= 0) {
        float p = w[0] * inv, q = w[1] * inv, s = 1 - p - q;
        float r = v[0]->r, g = v[0]->g, bl = v[0]->b, al = v[0]->a;
        if (!flat) {
          r = r * p + v[1]->r * q + v[2]->r * s;
          g = g * p + v[1]->g * q + v[2]->g * s;
          bl = bl * p + v[1]->b * q + v[2]->b * s;
          al = al * p + v[1]->a * q + v[2]->a * s;
        }
        bool skip = false;
        if (t.p) {
          int U = (int)std::floor(v[0]->u * p + v[1]->u * q + v[2]->u * s + 1e-3f),
              W = (int)std::floor(v[0]->v * p + v[1]->v * q + v[2]->v * s + 1e-3f);
          U = U < 0 ? 0 : U >= t.w ? t.w - 1 : U;
          W = W < 0 ? 0 : W >= t.h ? t.h - 1 : W;
          Px k = ((const Px*)t.p)[W * t.w + U];
          if (!(k >> 24) && blend != 3)
            skip = true;
          r *= (k & 255) / 255.0f;
          g *= (k >> 8 & 255) / 255.0f;
          bl *= (k >> 16 & 255) / 255.0f;
          al *= (k >> 24) / 255.0f;
        }
        if (!skip) {
          if (fog) {
            r = fogC & 255;
            g = fogC >> 8 & 255;
            bl = fogC >> 16 & 255;
          }
          put(row[X], r, g, bl, al);
        }
      }
      w[0] += ex[0] * 256;
      w[1] += ex[1] * 256;
      w[2] += ex[2] * 256;
    }
    w0[0] += ey[0] * 256;
    w0[1] += ey[1] * 256;
    w0[2] += ey[2] * 256;
  }
}
void beQuad(const V&, const V&, const V&, const V&, const Tex&);
void beSame(const Tex& t, const float* xy, const Px* c, int n) {
  for (; n--; xy += 8, c++) {
    V v[4];
    for (int i = 0; i < 4; i++)
      v[i] = {xy[i * 2],         xy[i * 2 + 1],          i == 1 || i == 2 ? (float)t.w : 0, i > 1 ? (float)t.h : 0,
              (float)(*c & 255), (float)(*c >> 8 & 255), (float)(*c >> 16 & 255),           1};
    beQuad(v[0], v[1], v[2], v[3], t);
  }
}
void beQuad(const V& a, const V& b, const V& c, const V& d, const Tex& t) {
  beTri(a, b, c, t);
  beTri(a, c, d, t);
}
// ---- the credits' light, as the game does it: three times the room's size, smooth scaling, whole numbers. Worked out
// when a picture is wanted. Steps older than 300 have left the picture (2% larger every step)
enum { GW = CANVAS_W * 3, GH = CANVAS_H * 3 };
static std::vector<std::vector<Spot>> glow;
static std::vector<uint8_t> big, old_;
void beGlowStart(Target*) {
  glow.clear();
  big.assign(GW * GH * 4, 0);
  old_ = big;
}
void beGlowStop() {
  glow.clear();
  big = {};
  old_ = {};
}
void beGlowStep() {
  if (glow.size() >= 300)
    glow.erase(glow.begin());
  glow.emplace_back();
}
void beGlowSpot(const Spot& s) {
  if (!glow.empty())
    glow.back().push_back(s);
}
static inline uint8_t whole(float v) {
  return v >= 255 ? 255 : v <= 0 ? 0 : (uint8_t)(v + .5f);
}
static void glowStep(const std::vector<Spot>& l) {
  for (size_t i = 0; i < big.size(); i += 4) {
    float k = big[i + 3] / 255.0f * .998f;
    for (int j = 0; j < 4; j++)
      old_[i + j] = whole((j < 3 ? big[i + j] : k * 255) * k + old_[i + j] * (1 - k));
    big[i] = big[i + 1] = big[i + 2] = 0;
    big[i + 3] = 26;
  }
  for (auto& s : l) {
    const Px* p = (const Px*)bePicture(s.pix, s.w, s.h).p;
    float cs = std::cos(s.angle * (float)M_PI / 180), sn = std::sin(s.angle * (float)M_PI / 180), z = s.scale * 3,
          X = s.x * 3, Y = s.y * 3, R = (float)(s.w + s.h) * z;
    if (z <= 0)
      continue;
    auto at = [&](int x, int y) {
      return x < 0 || y < 0 || x >= s.w || y >= s.h ? 0.0f : (float)(p[y * s.w + x] >> 24);
    };
    float c[3] = {(float)(s.c & 255), (float)(s.c >> 8 & 255), (float)(s.c >> 16 & 255)};
    for (int y = std::max(0, (int)(Y - R)); y < std::min((float)GH, Y + R); y++)
      for (int x = std::max(0, (int)(X - R)); x < std::min((float)GW, X + R); x++) {
        float dx = x + .5f - X, dy = y + .5f - Y, u = (dx * cs - dy * sn) / z + s.ox - .5f,
              v = (dx * sn + dy * cs) / z + s.oy - .5f;
        if (u < -1 || v < -1 || u >= s.w || v >= s.h)
          continue;
        int U = (int)std::floor(u), W = (int)std::floor(v);
        float f = u - U, g = v - W,
              a = ((at(U, W) * (1 - f) + at(U + 1, W) * f) * (1 - g) +
                   (at(U, W + 1) * (1 - f) + at(U + 1, W + 1) * f) * g) /
                  255;
        if (a <= 0)
          continue;
        uint8_t* d = &big[(y * GW + x) * 4];
        for (int j = 0; j < 4; j++)
          d[j] = whole((j < 3 ? c[j] : a * 255) * a + d[j] * (1 - a));
      }
  }
  static std::vector<int> ux(GW);
  static std::vector<float> fx(GW);
  for (int x = 0; x < GW; x++) {
    float u = (x + .5f + 12) / 1.02f - .5f;
    ux[x] = std::max(0, (int)std::floor(u));
    fx[x] = std::max(0.0f, u - ux[x]);
  }
  for (int y = 0; y < GH; y++) {
    float v = (y + .5f + 7.68f) / 1.02f - .5f;
    int W = (int)std::floor(v);
    float g = v - W;
    const uint8_t *r0 = &old_[W * GW * 4], *r1 = r0 + GW * 4;
    uint8_t* d = &big[y * GW * 4];
    for (int x = 0; x < GW; x++, d += 4) {
      int U = ux[x] * 4;
      float f = fx[x], o[4];
      for (int j = 0; j < 4; j++)
        o[j] = (r0[U + j] * (1 - f) + r0[U + 4 + j] * f) * (1 - g) + (r1[U + j] * (1 - f) + r1[U + 4 + j] * f) * g;
      float a = o[3] / 255;
      for (int j = 0; j < 4; j++)
        d[j] = whole(o[j] * a + d[j]);
    }
  }
}
void beGlowDraw(const float* m, Px tint, float al) {
  if (!paintScreen || big.empty())
    return;
  for (auto& l : glow)
    glowStep(l);
  glow.clear();
  float det = m[0] * m[4] - m[1] * m[3],
        t[3] = {(tint & 255) / 255.0f, (tint >> 8 & 255) / 255.0f, (tint >> 16 & 255) / 255.0f};
  for (int y = cy0; y < cy1; y++)
    for (int x = cx0; x < cx1; x++) {
      float X = x + .5f - m[2], Y = y + .5f - m[5], u = (m[4] * X - m[1] * Y) / det * 3,
            v = (-m[3] * X + m[0] * Y) / det * 3;
      if (u < 0 || v < 0 || u >= GW || v >= GH)
        continue;
      const uint8_t* p = &big[((int)v * GW + (int)u) * 4];
      Px& d = ((Soft*)tgt)->px[y * tgt->w + x];
      float a = p[3] / 255.0f * al, o[3];
      for (int j = 0; j < 3; j++)
        o[j] = p[j] * t[j] * a + (d >> 8 * j & 255);
      d = whole(o[0]) | whole(o[1]) << 8 | whole(o[2]) << 16 | (d & 0xff000000u);
    }
}
#endif
