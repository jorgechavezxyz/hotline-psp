// Rooms, events in GameMaker's order, movement, collision, paths, input, files, checkpoints.
#include "engine.h"
#include "lang.h"
#include "sound.h"
#include <algorithm>
#include <memory>
#include <type_traits>
#include <cstdio>
#include <cstdlib>
extern "C" float rt_sind(float, int);
void gfxPresentSkip();
extern void rt_clear_lists();
static void sweepPaths();
static void sweepGrids();
static void dropSaves();
static void releaseInstancePaths(Instance* i);
class Kept;
static void copyInst(const std::vector<Instance*>& from, Kept& to);
template <class T, class = void> struct HasMyPath : std::false_type {};
template <class T> struct HasMyPath<T, std::void_t<decltype(std::declval<T&>().v_my_path)>> : std::true_type {};
std::vector<Sprite> sprites;
std::vector<Image> images;
std::vector<Font> fonts;
std::vector<int> soundLen;
std::vector<Room> rooms;
std::vector<uint8_t> masks;
static std::string packDir;
bool smallMemory;
int (*rt_free)(); // smallMemory: PSP-1000; rt_free: bytes still free, if known
// collision masks: the PSP's pack keeps each one compressed (2.0 -> 0.3 MB) and unpacks it at its first use; a chapter
// uses less than 0.2 MB of them
static bool masksPacked;
static std::vector<Frame*> maskOpen;
static int maskBytes;
static const uint8_t* unpackMask(Frame& f) {
  const uint8_t* p = &masks[f.mask];
  int n = ((f.w + 7) >> 3) * f.h, z = p[0] | p[1] << 8;
  if (!z)
    return f.bits = p + 2;
  uint8_t* b = (uint8_t*)malloc(n);
  if (!b || !unpackRaw(p + 2, z, b, n)) {
    rt_warn("a collision mask cannot be unpacked");
    if (!b)
      return masks.data();
    memset(b, 0, n);
  }
  maskOpen.push_back(&f);
  maskBytes += n;
  return f.bits = b;
}
static void closeMasks() {
  if (maskBytes < 384 << 10)
    return;
  for (auto* f : maskOpen) {
    free((void*)f->bits);
    f->bits = nullptr;
  }
  maskOpen.clear();
  maskBytes = 0;
} // on entering a room, when nobody holds one
std::vector<Tile> tiles;
int tilesVer;
std::map<int, bool> layerHidden;
Room* here;
int frameNo;
std::map<std::string, std::string> files;
int filesVer;
const Input* input;
Input before;
static Input held;
// ---- asset pack
bool loadPack(const char* dir) {
  size_t size = 0;
  uint8_t* m = loadFile(std::string(dir) + "/meta", size);
  if (!m)
    return false;
  const uint8_t* p = m;
  auto I = [&] {
    int v;
    memcpy(&v, p, 4);
    p += 4;
    return v;
  };
  auto F = [&] {
    float v;
    memcpy(&v, p, 4);
    p += 4;
    return v;
  };
  if (size < 8 || I() != 0x32504d48) {
    free(m);
    return false;
  }
  {
    int n = I();
    sprites.reserve(n + 64);
    sprites.resize(n);
  }
  for (auto& s : sprites) {
    s.w = I();
    s.h = I();
    s.ox = I();
    s.oy = I();
    s.f.resize(I());
    s.prec = I();
    s.l = I();
    s.t = I();
    s.r = I();
    s.b = I();
    for (auto& f : s.f) {
      f.x = I();
      f.y = I();
      f.w = I();
      f.h = I();
      f.pix = I();
      f.mask = I();
      f.bits = nullptr;
    }
  }
  images.resize(I());
  for (auto& b : images) {
    b.w = I();
    b.h = I();
    b.pix = I();
  }
  fonts.resize(I());
  for (auto& f : fonts) {
    f.img.w = I();
    f.img.h = I();
    f.img.pix = I();
    f.g.resize(I());
    I();
    f.height = 0;
    for (auto& g : f.g) {
      g.ch = I();
      g.x = I();
      g.y = I();
      g.w = I();
      g.h = I();
      g.shift = I();
      g.offset = I();
      g.inkTop = I();
      g.inkBot = I();
      f.height = std::max(f.height, g.h);
    }
    std::stable_sort(f.g.begin(), f.g.end(), [](const Glyph& a, const Glyph& b) {
      return a.ch < b.ch;
    });
    memset(f.map, 0, sizeof f.map);
    for (auto& g : f.g)
      if (g.ch >= 0 && g.ch < 256)
        f.map[g.ch] = &g;
  }
  soundLen.resize(I());
  for (auto& n : soundLen)
    n = I();
  rooms.resize(I());
  for (auto& r : rooms) {
    r.w = I();
    r.h = I();
    r.speed = I();
    r.persistent = I();
    r.colour = I();
    r.showcolour = I();
    r.views = I();
    r.clear = I();
    for (auto& v : r.view) {
      v.visible = I();
      v.x = I();
      v.y = I();
      v.w = I();
      v.h = I();
      v.px = I();
      v.py = I();
      v.pw = I();
      v.ph = I();
      v.hb = I();
      v.vb = I();
      v.obj = I();
    }
    for (auto& b : r.bg) {
      b.visible = I();
      b.fore = I();
      b.idx = I();
      b.x = I();
      b.y = I();
      b.ht = I();
      b.vt = I();
      b.hs = I();
      b.vs = I();
      b.stretch = I();
    }
    r.at = I();
    r.ninst = I();
    r.ntile = I();
  }
  int n = I();
  masksPacked = n < 0;
  if (masksPacked)
    n = I();
  masks.assign(p, p + n);
  if (masks.empty())
    masks.resize(1);
  for (auto& s : sprites)
    for (auto& f : s.f)
      if (f.mask < 0)
        f.bits = masks.data();
      else if (!masksPacked)
        f.bits = &masks[f.mask];
  free(m);
  packDir = dir;
  langLoad(dir);
  extern bool roomsWhole(const std::string&);
  if (!roomsWhole(dir)) {
    rt_warn("rooms.z is missing or cut short");
    return false;
  }
  bool ok = gfxLoad(dir);
  if (ok)
    achLoadPack(dir);
  return ok;
}
int pauseRoomId() {
  static const int k = [] {
    int k = 0;
    while (k < N_room && strcmp(NAMES_room[k], "rmPause"))
      k++;
    return k;
  }();
  return k;
}
static void readRoom(Room& r) {
  static Room kept;
  static bool have;
  const bool pause = &r == &rooms[pauseRoomId()];
  if (pause && have) {
    r.inst = kept.inst;
    r.tile = kept.tile;
    return;
  } // the pause menu's room stays in memory: reading it from the card held the game up for some 40 ms at every pause
  static_assert(sizeof(InstDef) == 28 && sizeof(Tile) == 36, "rooms.bin layout");
  r.inst.resize(r.ninst);
  r.tile.resize(r.ntile);
  size_t a = 28 * r.ninst, b = 36 * r.ntile;
  std::vector<uint8_t> d(a + b);
  if (!readRoomData(packDir, (int)(&r - rooms.data()), r.at, d.data(), a + b)) {
    r.inst.clear();
    r.tile.clear();
    rt_warn("room data is missing or damaged");
    return;
  }
  if (a)
    memcpy(r.inst.data(), d.data(), a);
  if (b)
    memcpy(r.tile.data(), d.data() + a, b);
  if (pause)
    kept = r, have = true;
}
// ---- collision, in Studio 1.4's whole-pixel mode
static Sprite* spr(float s) {
  return s >= 0 && s < sprites.size() ? &sprites[(int)s] : nullptr;
}
int spriteFrames(float s) {
  Sprite* p = spr(s);
  return p ? (int)p->f.size() : 0;
}
struct Box {
  int l, t, r, b;
}; // inclusive
bool rt_countTouch;
int touchN, touchLen;
uint32_t touchT; // tests: how many collision questions a step asks and what they cost
struct Shape {
  Sprite* s;
  const Frame* f;
  const uint8_t* mask;
  Box b;
  float x, y, ix, iy, c, n;
  bool turned;
};
#ifdef __PSP__
static inline int down(float v) {
  float r;
  int i;
  asm("floor.w.s %0, %2\n\tmfc1 %1, %0" : "=&f"(r), "=r"(i) : "f"(v));
  return i;
} // one instruction instead of a library call
#else
static int down(float v) {
  return (int)std::floor(v);
}
#endif
static void shape(const Instance* i, Shape& o) {
  Sprite* s = spr(i->mask_index >= 0 ? i->mask_index : i->sprite_index);
  o.s = s;
  o.mask = nullptr;
  if (!s || s->f.empty()) {
    o.s = nullptr;
    o.b = {iround(i->x), iround(i->y), iround(i->x), iround(i->y)};
    return;
  }
  float xs = i->image_xscale, ys = i->image_yscale;
  o.turned = i->image_angle != 0;
  o.c = 1;
  o.n = 0;
  if (!o.turned) {
    int l = iround(i->x + xs * (s->l - s->ox)), r = iround(l + xs * (s->r + 1 - s->l)),
        t = iround(i->y + ys * (s->t - s->oy)), b = iround(t + ys * (s->b + 1 - s->t));
    if (l > r)
      std::swap(l, r);
    if (t > b)
      std::swap(t, b);
    o.b = {l, t, r - 1, b - 1};
  } else {
    float x0 = xs * (s->l - s->ox), x1 = xs * (s->r - s->ox + 1), y0 = ys * (s->t - s->oy),
          y1 = ys * (s->b - s->oy + 1), c = o.c = rt_sind(i->image_angle, 1), n = o.n = rt_sind(i->image_angle, 0);
    auto ord = [](float a, float b, float& lo, float& hi) {
      lo = std::min(a, b);
      hi = std::max(a, b);
    };
    float cx, CX, ny, NY, cy, CY, nx, NX;
    ord(c * x0, c * x1, cx, CX);
    ord(n * y0, n * y1, ny, NY);
    ord(c * y0, c * y1, cy, CY);
    ord(n * x0, n * x1, nx, NX);
    o.b = {down(i->x + cx + ny + .5f), down(i->y + cy - NX + .5f), down(i->x + CX + NY - .5f),
           down(i->y + CY - nx - .5f)};
  }
  o.x = (float)iround(i->x);
  o.y = (float)iround(i->y);
  o.ix = xs ? 1 / xs : 0;
  o.iy = ys ? 1 / ys : 0;
  int n = (int)s->f.size(), k = down(i->image_index) % n;
  if (k < 0)
    k += n;
  if (s->prec) {
    o.f = &s->f[k];
    o.mask = o.f->bits ? o.f->bits : unpackMask(s->f[k]);
  }
}
static const Box* boxOf(Instance* i) { // the box shape() gives, remembered until something moves; null: no picture
  auto& c = i->box;
  if (!(c.set && c.x == i->x && c.y == i->y && c.spr == i->sprite_index && c.mask == i->mask_index &&
        c.xs == i->image_xscale && c.ys == i->image_yscale && c.ang == i->image_angle)) {
    Shape o;
    shape(i, o);
    c.x = i->x;
    c.y = i->y;
    c.xs = i->image_xscale;
    c.ys = i->image_yscale;
    c.ang = i->image_angle;
    c.spr = i->sprite_index;
    c.mask = i->mask_index;
    c.l = o.b.l;
    c.t = o.b.t;
    c.r = o.b.r;
    c.b = o.b.b;
    c.none = !o.s;
    c.set = true;
  }
  return c.none ? nullptr : (const Box*)&c.l;
}
static bool solidAt(const Shape& o, int px, int py) {
  float dx = px + .5f - o.x, dy = py + .5f - o.y, u = dx, v = dy;
  if (o.turned) {
    u = o.c * dx - o.n * dy;
    v = o.n * dx + o.c * dy;
  }
  int a = down(u * o.ix + o.s->ox), b = down(v * o.iy + o.s->oy);
  if (a < o.s->l || a > o.s->r || b < o.s->t || b > o.s->b)
    return false;
  if (!o.mask)
    return true;
  a -= o.f->x;
  b -= o.f->y;
  return a >= 0 && b >= 0 && a < o.f->w && b < o.f->h &&
         o.mask[b * ((o.f->w + 7) >> 3) + (a >> 3)] >> (7 - (a & 7)) & 1;
}
static bool overlap(const Box& a, const Box& b) {
  return a.l <= b.r && b.l <= a.r && a.t <= b.b && b.t <= a.b;
}
static bool simple(const Shape& o) {
  return !o.mask && !o.turned;
}
static bool hitEach(const Shape& a, const Shape& b, int l, int r, int t, int d) {
  for (int y = t; y <= d; y++)
    for (int x = l; x <= r; x++)
      if (solidAt(a, x, y) && solidAt(b, x, y))
        return true;
  return false;
}
// solidAt for a whole rectangle, the same sums with what is common to a row or column done once
struct Scan {
  const Shape& o;
  bool turned;
  int l;
  float cx[256], nx[256];
  short col[256];
  float cy, ny;
  int row;
  Scan(const Shape& s, int l, int r) : o(s), turned(s.turned), l(l) {
    for (int x = l; x <= r; x++) {
      float dx = x + .5f - o.x;
      if (turned)
        cx[x - l] = o.c * dx, nx[x - l] = o.n * dx;
      else {
        int a = down(dx * o.ix + o.s->ox);
        if (a < o.s->l || a > o.s->r)
          a = -1;
        else if (o.mask) {
          a -= o.f->x;
          if (a < 0 || a >= o.f->w)
            a = -1;
        } else
          a = 0;
        col[x - l] = (short)a;
      }
    }
  }
  bool setRow(int y) { // false: nothing solid in this row
    float dy = y + .5f - o.y;
    if (turned) {
      ny = o.n * dy;
      cy = o.c * dy;
      return true;
    }
    row = down(dy * o.iy + o.s->oy);
    if (row < o.s->t || row > o.s->b)
      return false;
    if (!o.mask)
      return true;
    row -= o.f->y;
    if (row < 0 || row >= o.f->h)
      return false;
    row *= (o.f->w + 7) >> 3;
    return true;
  }
  bool at(int k) const {
    if (!turned) {
      int a = col[k];
      return a >= 0 && (!o.mask || o.mask[row + (a >> 3)] >> (7 - (a & 7)) & 1);
    }
    int a = down((cx[k] - ny) * o.ix + o.s->ox);
    if (a < o.s->l || a > o.s->r)
      return false;
    int b = down((nx[k] + cy) * o.iy + o.s->oy);
    if (b < o.s->t || b > o.s->b)
      return false;
    if (!o.mask)
      return true;
    a -= o.f->x;
    b -= o.f->y;
    return a >= 0 && b >= 0 && a < o.f->w && b < o.f->h &&
           o.mask[b * ((o.f->w + 7) >> 3) + (a >> 3)] >> (7 - (a & 7)) & 1;
  }
};
#ifdef CHECK_NEAR
long hitChecks, hitWrong;
#endif
static bool hit(const Shape& a, const Shape& b) {
  if (!a.s || !b.s || !overlap(a.b, b.b))
    return false;
  if (simple(a) && simple(b))
    return true;
  int l = std::max(a.b.l, b.b.l), r = std::min(a.b.r, b.b.r), t = std::max(a.b.t, b.b.t), d = std::min(a.b.b, b.b.b);
  if (r - l >= 256)
    return hitEach(a, b, l, r, t, d);
  const Shape &p = a.turned ? b : a, &q = a.turned ? a : b;
  Scan u(p, l, r), v(q, l, r);
  bool got = false;
  int n = r - l; // the unturned one first: cheaper
  for (int y = t; y <= d && !got; y++)
    if (u.setRow(y) && v.setRow(y))
      for (int k = 0; k <= n; k++)
        if (u.at(k) && v.at(k)) {
          got = true;
          break;
        }
#ifdef CHECK_NEAR
  hitChecks++;
  hitWrong += got != hitEach(a, b, l, r, t, d);
#endif
  return got;
}
static bool rectHit(const Shape& a, Box b, bool prec) {
  if (!overlap(a.b, b))
    return false;
  if (!prec || !a.s || simple(a))
    return true;
  int l = std::max(a.b.l, b.l), r = std::min(a.b.r, b.r), t = std::max(a.b.t, b.t), d = std::min(a.b.b, b.b);
  if (solidAt(a, (l + r) >> 1, (t + d) >> 1))
    return true; // most hits are there: no table needed
  if (r - l < 256) {
    Scan u(a, l, r);
    for (int y = t; y <= d; y++)
      if (u.setRow(y))
        for (int k = 0; k <= r - l; k++)
          if (u.at(k))
            return true;
    return false;
  }
  for (int y = std::max(a.b.t, b.t); y <= std::min(a.b.b, b.b); y++)
    for (int x = std::max(a.b.l, b.l); x <= std::min(a.b.r, b.r); x++)
      if (solidAt(a, x, y))
        return true;
  return false;
}
static bool usable(const Instance* i) {
  return !i->dead && i->active;
}
#ifdef CHECK_NEAR
extern long hitChecks, hitWrong;
long nearChecks, nearWrong;
static struct Tell {
  ~Tell() {
    printf("collision questions asked both ways: %ld, answers that differ: %ld\n", nearChecks, nearWrong);
    printf("pixel tests both ways: %ld, that differ: %ld\n", hitChecks, hitWrong);
  }
} tell;
#endif
// ---- a map of everything that stands still, in 64 px cells, so a collision check looks only at what is near. An
// instance is on it (still) or in `loose`, never both.
static std::vector<std::vector<Instance*>> cells;
int rt_young;
static int cellW = 1, cellH = 1, stamp, calmNeed = 5;
static std::vector<Instance*>
    loose; // calmNeed: steps without moving before something goes on the map; 1 in the first step after a room change
           // or a restart, when every question would look at all the hundreds of `loose`
struct Span {
  int x0, y0, x1, y1;
};
static Span span(const Box& b) {
  auto k = [](int v, int n) {
    return v < 0 ? 0 : std::min(v >> 6, n - 1);
  };
  return {k(b.l, cellW), k(b.t, cellH), k(b.r, cellW), k(b.b, cellH)};
} // what lies outside the room belongs to the edge cells
static Box boxNow(const Instance* i) {
  return {i->box.l, i->box.t, i->box.r, i->box.b};
}
void stillReset() {
  cellW = here ? std::max(1, std::min(64, (here->w >> 6) + 1)) : 1;
  cellH = here ? std::max(1, std::min(64, (here->h >> 6) + 1)) : 1;
  for (auto& c : cells)
    c.clear();
  cells.resize(cellW * cellH);
  loose.clear();
  calmNeed = 1;
  rt_young = 6;
}
void stillNew(Instance* i) {
  i->still = false;
  i->box.calm = 0;
  loose.push_back(i);
}
static void stillLayout() {
  stillReset();
  for (auto* i : rt_all())
    stillNew(i);
} // the room, and so the size of the map, changed
static void out(std::vector<Instance*>& v, Instance* i) {
  auto f = std::find(v.begin(), v.end(), i);
  if (f != v.end()) {
    *f = v.back();
    v.pop_back();
  }
}
void stillDrop(Instance* i, bool gone) {
  if (gone)
    releaseInstancePaths(i);
  if (!i->still) {
    if (gone)
      out(loose, i);
    return;
  }
  i->still = false;
  i->box.calm = -60;
  i->moves++;
  rt_looks(i);
  if (!i->box.none) {
    Span s = span(boxNow(i));
    for (int y = s.y0; y <= s.y1; y++)
      for (int x = s.x0; x <= s.x1; x++)
        out(cells[y * cellW + x], i);
  }
  if (!gone)
    loose.push_back(i);
}
static void settle() { // what has not moved for a while goes on the map
  for (size_t k = 0; k < loose.size();) {
    Instance* i = loose[k];
    if (!usable(i) || i->x != i->xprevious || i->y != i->yprevious || i->hspeed != 0 || i->vspeed != 0 ||
        i->path_index >= 0) {
      if (i->box.calm > 0)
        i->box.calm = 0;
      k++;
      continue;
    }
    if (++i->box.calm < calmNeed) {
      k++;
      continue;
    }
    if (boxOf(i)) {
      Span s = span(boxNow(i));
      if ((s.x1 - s.x0 + 1) * (s.y1 - s.y0 + 1) > 16) {
        i->box.calm = -100;
        k++;
        continue;
      }
      for (int y = s.y0; y <= s.y1; y++)
        for (int x = s.x0; x <= s.x1; x++)
          cells[y * cellW + x].push_back(i);
    }
    i->still = true;
    rt_looks(i);
    loose[k] = loose.back();
    loose.pop_back();
  }
}
static void settleDown() {
  settle();
  calmNeed = 5;
  if (rt_young && !--rt_young)
    rt_lookVer++;
} // start of a step
static std::vector<uint16_t> kindIn, kindEnd; // objects numbered so that an object and its descendants are one run
static void kinds() {
  kindIn.resize(NOBJECTS);
  kindEnd.resize(NOBJECTS);
  std::vector<std::vector<int>> kids(NOBJECTS);
  int n = 0;
  for (int k = 0; k < NOBJECTS; k++)
    if (OBJECTS[k].parent >= 0)
      kids[OBJECTS[k].parent].push_back(k);
  struct W {
    static void go(int k, std::vector<std::vector<int>>& kids, int& n) {
      kindIn[k] = (uint16_t)n++;
      for (int c : kids[k])
        go(c, kids, n);
      kindEnd[k] = (uint16_t)n;
    }
  };
  for (int k = 0; k < NOBJECTS; k++)
    if (OBJECTS[k].parent < 0)
      W::go(k, kids, n);
}
struct Kind {
  const uint16_t* in;
  unsigned lo = 0, len = 65536;
  explicit Kind(int t) {
    if (kindIn.empty())
      kinds();
    in = kindIn.data();
    if (t != -3)
      lo = in[t], len = kindEnd[t] - lo;
  }
  bool has(const Instance* i) const {
    return (unsigned)in[(int)i->object_index] - lo < len;
  }
}; // is it the object t or a descendant (t -3: anything)
template <class F>
static bool
near(const Box& b, int t,
     F f) { // f(instance, its box) for every instance of t whose box touches b, in no fixed order, until f says true
  Span s = span(b);
  stamp++;
  const Kind kind(t);
  for (int y = s.y0; y <= s.y1; y++)
    for (int x = s.x0; x <= s.x1; x++)
      for (auto* i : cells[y * cellW + x]) {
        const Box& q = (const Box&)i->box.l;
        if (i->mark == stamp || !overlap(b, q) || !kind.has(i))
          continue;
        i->mark = stamp;
        if (usable(i) && f(i))
          return true;
      }
  for (auto* i : loose)
    if (kind.has(i) && usable(i)) {
      const Box* q = boxOf(i);
      if (q && overlap(b, *q) && f(i))
        return true;
    }
  return false;
}
// sweep_begin..sweep_end: checks along a straight line while nothing moves and nothing changes its solidity. What the
// asker's box can touch on the way is gathered once, solid things apart
struct Swept {
  Box b;
  Instance* i;
};
static Instance* sweepOwner;
static std::vector<Swept> sweepSolid, sweepOther;
static Box sweepBox;
static float sweepX, sweepY, sweepNX, sweepNY;
static bool inside(const Box& a, const Box& b) {
  return a.l >= b.l && a.t >= b.t && a.r <= b.r && a.b <= b.b;
}
static bool onSweep(float x, float y) {
  return std::fabs((x - sweepX) * sweepNX + (y - sweepY) * sweepNY) <= 1;
}
float sweep_begin(Instance* s, Instance*, float x1, float y1, float x2, float y2) {
  sweepOwner = nullptr;
  float ox = s->x, oy = s->y;
  Shape a, c;
  s->x = x1;
  s->y = y1;
  shape(s, a);
  s->x = x2;
  s->y = y2;
  shape(s, c);
  s->x = ox;
  s->y = oy;
  if (!a.s || !c.s)
    return 0;
  sweepBox = {std::min(a.b.l, c.b.l) - 2, std::min(a.b.t, c.b.t) - 2, std::max(a.b.r, c.b.r) + 2,
              std::max(a.b.b, c.b.b) + 2};
  sweepSolid.clear();
  sweepOther.clear();
  float dx = x2 - x1, dy = y2 - y1, len = sqrtf(dx * dx + dy * dy);
  sweepX = x1;
  sweepY = y1;
  sweepNX = len > 0 ? -dy / len : 0;
  sweepNY = len > 0 ? dx / len : 0;
  float nx = std::fabs(sweepNX), ny = std::fabs(sweepNY);
  near(sweepBox, -3, [&](Instance* i) { // twice the distance of the two boxes' middles across the line, against both
                                        // sizes and 5 px to spare (rounding, and onSweep's 1)
    Box q = boxNow(i);
    float off = std::fabs((q.l + q.r - a.b.l - a.b.r) * sweepNX + (q.t + q.b - a.b.t - a.b.b) * sweepNY),
          size = (q.r - q.l + a.b.r - a.b.l + 2) * nx + (q.b - q.t + a.b.b - a.b.t + 2) * ny;
    if (i != s && off <= size + 10)
      (T(i->solid) ? sweepSolid : sweepOther).push_back({q, i});
    return false;
  });
  sweepOwner = s;
  return 0;
}
float sweep_end() {
  sweepOwner = nullptr;
  return 0;
}
static Instance* touching2(Instance* s, float target, float x, float y, bool solidOnly);
static Instance* touching(Instance* s, float target, float x, float y, bool solidOnly) {
  if (!rt_countTouch)
    return touching2(s, target, x, y, solidOnly);
  uint32_t t0 = rt_clock();
  Instance* r = touching2(s, target, x, y, solidOnly);
  touchT += rt_clock() - t0;
  touchN++;
  return r;
}
static Instance* touching2(Instance* s, float target, float x, float y, bool solidOnly) {
  float ox = s->x, oy = s->y;
  s->x = x;
  s->y = y;
  Shape a, b;
  shape(s, a);
  s->x = ox;
  s->y = oy;
  if (!a.s)
    return nullptr;
  int t = (int)target;
  auto& g = rt_group(target);
  if (s == sweepOwner && t < 100000 && (t >= 0 || t == -3) && inside(a.b, sweepBox) && onSweep(x, y)) {
    const Kind kind(t);
    Instance* got = nullptr;
    auto look = [&](std::vector<Swept>& v) {
      if (rt_countTouch)
        touchLen += (int)v.size();
      for (auto& w : v)
        if (overlap(a.b, w.b) && kind.has(w.i) && usable(w.i)) {
          shape(w.i, b);
          if (hit(a, b)) {
            got = w.i;
            return;
          }
        }
    };
    look(sweepSolid);
    if (!got && !solidOnly)
      look(sweepOther);
#ifdef CHECK_NEAR
    extern long nearChecks, nearWrong;
    bool slow = false;
    for (auto* i : g)
      if (i != s && usable(i) && (!solidOnly || T(i->solid))) {
        Shape c;
        shape(i, c);
        if (hit(a, c))
          slow = true;
      }
    nearChecks++;
    nearWrong += slow != (got != nullptr);
#endif
    return got;
  }
#ifdef CHECK_NEAR
  extern long nearChecks, nearWrong;
  bool slow = false, fast = false;
  for (auto* i : g)
    if (i != s && usable(i) && (!solidOnly || T(i->solid))) {
      Shape c;
      shape(i, c);
      if (hit(a, c))
        slow = true;
    }
  near(a.b, t < 100000 ? t : -3, [&](Instance* i) {
    if (i == s || solidOnly && !T(i->solid) || t >= 100000 && (int)i->id != t)
      return false;
    shape(i, b);
    if (hit(a, b))
      fast = true;
    return fast;
  });
  nearChecks++;
  nearWrong += slow != fast && !(t < 0 && t != -3);
#endif
  if (t < 100000 && g.size() > 8) {
    Instance* got = nullptr;
    near(a.b, t, [&](Instance* i) {
      if (i == s || solidOnly && !T(i->solid))
        return false;
      shape(i, b);
      if (!hit(a, b))
        return false;
      got = i;
      return true;
    });
    return got;
  }
  for (auto* i : g)
    if (i != s && usable(i) && (!solidOnly || T(i->solid))) {
      const Box* q = boxOf(i);
      if (!q || !overlap(a.b, *q))
        continue;
      shape(i, b);
      if (hit(a, b))
        return i;
    }
  return nullptr;
}
static float who(float t, Instance* s, Instance* o) {
  return t == -1 ? s->id : t == -2 ? o->id : t;
}
float place_meeting(Instance* s, Instance* o, float x, float y, float t) {
  return touching(s, who(t, s, o), x, y, false) != nullptr;
}
static bool freeAt(Instance* s, float x, float y, bool all) {
  return !touching(s, -3, x, y, !all);
}
float place_free(Instance* s, Instance*, float x, float y) {
  return freeAt(s, x, y, false);
}
float collision_line(Instance* s, Instance* o, float x1, float y1, float x2, float y2, float t, float prec,
                     float notme) {
  Box b = {iround(std::min(x1, x2)), iround(std::min(y1, y2)), iround(std::max(x1, x2)), iround(std::max(y1, y2))};
  auto crosses = [&](Instance* i) {
    Shape a;
    shape(i, a);
    float dx = x2 - x1, dy = y2 - y1;
    int n = std::max(1, (int)std::ceil(std::max(std::fabs(dx), std::fabs(dy))));
    for (int k = 0; k <= n; k++) {
      int x = iround(x1 + dx * k / n), y = iround(y1 + dy * k / n);
      if (x >= a.b.l && x <= a.b.r && y >= a.b.t && y <= a.b.b && (!T(prec) || solidAt(a, x, y)))
        return true;
    }
    return false;
  };
  t = who(t, s, o);
  auto& g = rt_group(t);
#ifdef CHECK_NEAR
  {
    extern long nearChecks, nearWrong;
    float slow = -4, best = -4;
    for (auto* i : g)
      if (usable(i) && !(T(notme) && i == s)) {
        const Box* q = boxOf(i);
        if (q && overlap(*q, b) && crosses(i)) {
          slow = i->id;
          break;
        }
      }
    if (t >= 0 && t < 100000 || t == -3) {
      near(b, (int)t, [&](Instance* i) {
        if (!(T(notme) && i == s) && (best < 0 || i->id < best) && crosses(i))
          best = i->id;
        return false;
      });
      nearChecks++;
      nearWrong += slow != best;
    }
  }
#endif
  if (t < 100000 && g.size() > 8) {
    float best = -4;
    near(b, (int)t, [&](Instance* i) {
      if (!(T(notme) && i == s) && (best < 0 || i->id < best) && crosses(i))
        best = i->id;
      return false;
    });
    return best;
  } // the oldest one, as the list below gives
  for (auto* i : g)
    if (usable(i) && !(T(notme) && i == s)) {
      const Box* q = boxOf(i);
      if (q && overlap(*q, b) && crosses(i))
        return i->id;
    }
  return -4;
}
static int steps(float d) {
  return d <= 0 ? 1000 : iround(d);
}
static float contact(Instance* s, float d, float m, bool all) {
  if (!freeAt(s, s->x, s->y, all))
    return 0;
  float dx = rt_sind(d, 1), dy = -rt_sind(d, 0);
  for (int n = steps(m); n-- && freeAt(s, s->x + dx, s->y + dy, all);)
    s->put(s->x + dx, s->y + dy);
  return 0;
}
float move_contact_solid(Instance* s, Instance*, float d, float m) {
  return contact(s, d, m, false);
}
float move_contact_all(Instance* s, Instance*, float d, float m) {
  return contact(s, d, m, true);
}
float move_outside_solid(Instance* s, Instance*, float d, float m) {
  float dx = rt_sind(d, 1), dy = -rt_sind(d, 0);
  for (int n = steps(m); n-- && !freeAt(s, s->x, s->y, false);)
    s->put(s->x + dx, s->y + dy);
  return 0;
}
static float bounce(Instance* s, bool adv, bool all) {
  bool did = false;
  if (!freeAt(s, s->x, s->y, all)) {
    s->put(s->xprevious, s->yprevious);
    did = true;
  }
  if (!adv) {
    bool h = freeAt(s, s->x + s->hspeed, s->y, all), v = freeAt(s, s->x, s->y + s->vspeed, all),
         a = freeAt(s, s->x + s->hspeed, s->y + s->vspeed, all);
    if ((!h && !v) || (h && v && !a)) {
      s->hspeed = -s->hspeed;
      s->set_vspeed(-s->vspeed);
    } else if (!h)
      s->set_hspeed(-s->hspeed);
    else if (!v)
      s->set_vspeed(-s->vspeed);
  } else {
    float dir = 10 * std::nearbyint(s->direction / 10), l = dir, r = dir;
    auto blocked = [&](float d) {
      return !freeAt(s, s->x + lengthdir_x(s->speed, d), s->y + lengthdir_y(s->speed, d), all);
    };
    for (int n = 0; n < 35 && blocked(l); n++)
      l -= 10, did = true;
    for (int n = 0; n < 35 && blocked(r); n++)
      r += 10, did = true;
    if (did)
      s->set_direction(180 + l + r - dir);
  }
  return 0;
}
float move_bounce_solid(Instance* s, Instance*, float adv) {
  return bounce(s, T(adv), false);
}
float move_bounce_all(Instance* s, Instance*, float adv) {
  return bounce(s, T(adv), true);
}
float InstanceBase::bbox_left() {
  boxOf((Instance*)this);
  return (float)box.l;
}
float InstanceBase::bbox_right() {
  boxOf((Instance*)this);
  return (float)box.r;
}
float InstanceBase::bbox_top() {
  boxOf((Instance*)this);
  return (float)box.t;
}
float InstanceBase::bbox_bottom() {
  boxOf((Instance*)this);
  return (float)box.b;
}
float InstanceBase::sprite_width() {
  Sprite* s = spr(sprite_index);
  return s ? s->w * image_xscale : 0;
}
float InstanceBase::sprite_height() {
  Sprite* s = spr(sprite_index);
  return s ? s->h * image_yscale : 0;
}
float InstanceBase::sprite_xoffset() {
  Sprite* s = spr(sprite_index);
  return s ? s->ox * image_xscale : 0;
}
float InstanceBase::sprite_yoffset() {
  Sprite* s = spr(sprite_index);
  return s ? s->oy * image_yscale : 0;
}
float InstanceBase::image_number() {
  return (float)spriteFrames(sprite_index);
}
// ---- path grids and paths
struct Grid {
  float x = 0, y = 0, cw = 0, ch = 0;
  int w = 0, h = 0;
  std::vector<uint8_t> c;
  bool live = false;
};
struct Path {
  bool live = false, pinned = false, closed = false;
  int kind = 0, prec = 4;
  std::vector<float> px, py, qx, qy, len;
  float total = 0;
};
static std::vector<Grid> grids(1);
static std::vector<Path> paths(1);
float mp_grid_create(float x, float y, float w, float h, float cw, float ch) {
  sweepGrids();
  size_t k = 1;
  while (k < grids.size() && grids[k].live)
    k++;
  if (k == grids.size())
    grids.emplace_back();
  Grid& g = grids[k];
  g = Grid{};
  g.x = x, g.y = y, g.cw = cw, g.ch = ch;
  g.w = std::max(1, (int)w), g.h = std::max(1, (int)h);
  g.live = true;
  g.c.assign(g.w * g.h, 0);
  return (float)k;
}
static Grid* grid(float g) {
  return g >= 1 && g < (int)grids.size() && grids[(int)g].live ? &grids[(int)g] : nullptr;
}
float mp_grid_add_instances(float n, float t, float prec) {
  Grid* g = grid(n);
  if (!g)
    return 0;
  for (auto* i : rt_group(t))
    if (usable(i)) {
      Shape a;
      shape(i, a);
      int x0 = std::max(0, down((a.b.l - g->x) / g->cw)), x1 = std::min(g->w - 1, down((a.b.r - g->x) / g->cw)),
          y0 = std::max(0, down((a.b.t - g->y) / g->ch)), y1 = std::min(g->h - 1, down((a.b.b - g->y) / g->ch));
      for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
          int l = iround(g->x + x * g->cw), u = iround(g->y + y * g->ch);
          if (rectHit(a, {l, u, l + (int)g->cw - 1, u + (int)g->ch - 1}, T(prec)))
            g->c[y * g->w + x] = 1;
        }
    }
  return 0;
}
static void smooth(Path& p, int d, float x1, float y1, float x2, float y2, float x3, float y3) {
  if (d <= 0)
    return;
  float mx = (x1 + 2 * x2 + x3) / 4, my = (y1 + 2 * y2 + y3) / 4;
  if (sqr(x2 - x1) + sqr(y2 - y1) > 16)
    smooth(p, d - 1, x1, y1, (x1 + x2) / 2, (y1 + y2) / 2, mx, my);
  p.qx.push_back(mx);
  p.qy.push_back(my);
  if (sqr(x2 - x3) + sqr(y2 - y3) > 16)
    smooth(p, d - 1, mx, my, (x3 + x2) / 2, (y3 + y2) / 2, x3, y3);
}
static void settle(Path& p) {
  p.qx.clear();
  p.qy.clear();
  int n = (int)p.px.size();
  auto X = [&](int i) {
    return p.px[i % n];
  };
  auto Y = [&](int i) {
    return p.py[i % n];
  };
  if (p.kind == 0 || n < 3) {
    p.qx = p.px;
    p.qy = p.py;
    if (p.closed && n) {
      p.qx.push_back(p.px[0]);
      p.qy.push_back(p.py[0]);
    }
  } else {
    if (!p.closed) {
      p.qx.push_back(X(0));
      p.qy.push_back(Y(0));
    }
    for (int i = 0, e = p.closed ? n : n - 2; i < e; i++)
      smooth(p, p.prec, (X(i) + X(i + 1)) / 2, (Y(i) + Y(i + 1)) / 2, X(i + 1), Y(i + 1), (X(i + 1) + X(i + 2)) / 2,
             (Y(i + 1) + Y(i + 2)) / 2);
    if (!p.closed) {
      p.qx.push_back(X(n - 1));
      p.qy.push_back(Y(n - 1));
    } else {
      p.qx.push_back(p.qx[0]);
      p.qy.push_back(p.qy[0]);
    }
  }
  p.len.assign(p.qx.size(), 0);
  p.total = 0;
  for (size_t i = 1; i < p.qx.size(); i++)
    p.len[i] = p.total += point_distance(p.qx[i - 1], p.qy[i - 1], p.qx[i], p.qy[i]);
}
static Path* path(float n) {
  return n >= 1 && n < (int)paths.size() && paths[(int)n].live ? &paths[(int)n] : nullptr;
}
float path_add() {
  size_t k = 1;
  while (k < paths.size() && (paths[k].live || paths[k].pinned))
    k++;
  if (k == paths.size())
    paths.emplace_back();
  Path& p = paths[k];
  p = Path{};
  p.live = true;
  return (float)k;
}
float path_exists(float n) {
  return path(n) != nullptr;
}
float path_get_length(float n) {
  Path* p = path(n);
  return p ? p->total : 0;
}
float path_set_closed(float n, float v) {
  if (Path* p = path(n)) {
    p->closed = T(v);
    settle(*p);
  }
  return 0;
}
float path_set_kind(float n, float v) {
  if (Path* p = path(n)) {
    p->kind = T(v);
    settle(*p);
  }
  return 0;
}
float path_set_precision(float n, float v) {
  if (Path* p = path(n)) {
    p->prec = (int)clamp(v, 0, 8);
    settle(*p);
  }
  return 0;
}
float mp_grid_path(float gn, float pn, float sx, float sy, float ex, float ey,
                   float diag) { // breadth-first wave, then trace back
  Grid* g = grid(gn);
  Path* p = path(pn);
  if (!g || !p)
    return 0;
  int x0 = down((sx - g->x) / g->cw), y0 = down((sy - g->y) / g->ch), x1 = down((ex - g->x) / g->cw),
      y1 = down((ey - g->y) / g->ch), W = g->w, H = g->h;
  auto open = [&](int x, int y) {
    return x >= 0 && y >= 0 && x < W && y < H && !g->c[y * W + x];
  };
  if (!open(x0, y0) || !open(x1, y1))
    return 0;
  static std::vector<int> dist, q;
  dist.assign(W * H, 0);
  q.clear();
  q.push_back(y0 * W + x0);
  dist[q[0]] = 1;
  static const int DX[8] = {-1, 1, 0, 0, -1, 1, -1, 1}, DY[8] = {0, 0, -1, 1, 1, 1, -1, -1};
  // as Studio does it: a slanted step needs both cells beside it free and not reached yet (seen before any neighbour of
  // this cell is marked); on the way back only the marks count
  auto free_ = [&](int x, int y) {
    return open(x, y) && !dist[y * W + x];
  };
  int dirs = T(diag) ? 8 : 4;
  static const int WAVE[8] = {0, 1, 2, 3, 4, 6, 5, 7};
  for (size_t h = 0; h < q.size() && !dist[y1 * W + x1]; h++) {
    int x = q[h] % W, y = q[h] / W;
    bool f[8];
    for (int k = 0; k < dirs; k++)
      f[k] = free_(x + DX[k], y + DY[k]);
    for (int n = 0; n < dirs; n++) {
      int k = WAVE[n];
      if (f[k] && (k < 4 || f[DX[k] > 0] && f[DY[k] > 0 ? 3 : 2])) {
        int c = (y + DY[k]) * W + x + DX[k];
        dist[c] = dist[q[h]] + 1;
        q.push_back(c);
      }
    }
  }
  if (!dist[y1 * W + x1])
    return 0;
  std::vector<int> back;
  for (int x = x1, y = y1; dist[y * W + x] > 1;) {
    back.push_back(y * W + x);
    for (int k = 0; k < dirs; k++)
      if (open(x + DX[k], y + DY[k]) && dist[(y + DY[k]) * W + x + DX[k]] == dist[y * W + x] - 1) {
        x += DX[k];
        y += DY[k];
        break;
      }
  }
  p->px = {sx};
  p->py = {sy};
  for (size_t i = back.size(); i-- > 1;) {
    p->px.push_back(g->x + (back[i] % W + .5f) * g->cw);
    p->py.push_back(g->y + (back[i] / W + .5f) * g->ch);
  }
  p->px.push_back(ex);
  p->py.push_back(ey);
  p->kind = 0;
  p->closed = false;
  settle(*p);
  return 1;
}
bool gridBlocked(float n, int x, int y, float& X, float& Y, float& w, float& h) {
  Grid* g = grid(n);
  if (!g || y >= g->h)
    return false;
  X = g->x + x * g->cw;
  Y = g->y + y * g->ch;
  w = g->cw;
  h = g->ch;
  return x < g->w && g->c[y * g->w + x];
}
int gridW(float n) {
  Grid* g = grid(n);
  return g ? g->w : 0;
}
int gridH(float n) {
  Grid* g = grid(n);
  return g ? g->h : 0;
}
static void onPath(Path& p, float t, float& x, float& y) {
  if (p.qx.empty()) {
    x = y = 0;
    return;
  }
  if (t <= 0 || p.total == 0) {
    x = p.qx[0];
    y = p.qy[0];
    return;
  }
  if (t >= 1) {
    x = p.qx.back();
    y = p.qy.back();
    return;
  }
  float L = p.total * t;
  size_t i = 1;
  while (i + 1 < p.len.size() && p.len[i] < L)
    i++;
  float d = p.len[i] - p.len[i - 1], f = d ? (L - p.len[i - 1]) / d : 0;
  x = p.qx[i - 1] + (p.qx[i] - p.qx[i - 1]) * f;
  y = p.qy[i - 1] + (p.qy[i] - p.qy[i - 1]) * f;
}
struct PathOrigin {
  float x, y, before;
};
static std::map<int, PathOrigin> pathAt; // offset for relative paths and the position before this step, by instance id
float path_start(Instance* s, Instance*, float n, float sp, float end, float absolute) {
  Path* p = path(n);
  s->path_index = -1;
  if (!p || p->total <= 0)
    return 0;
  s->path_index = n;
  s->path_speed = sp;
  s->path_endaction = end;
  s->path_position = sp >= 0 ? 0 : 1;
  s->path_scale = 1;
  s->path_orientation = 0;
  float x, y;
  onPath(*p, s->path_position, x, y);
  pathAt[(int)s->id] =
      T(absolute) ? PathOrigin{0, 0, s->path_position} : PathOrigin{s->x - x, s->y - y, s->path_position};
  if (T(absolute))
    s->put(x, y);
  return 0;
}
float path_end(Instance* s, Instance*) {
  s->path_index = -1;
  return 0;
}
static bool follow(Instance* i) { // true when the end of the path was reached
  Path* p = path(i->path_index);
  if (!p || p->total <= 0)
    return false;
  bool end = false;
  PathOrigin& o = pathAt[(int)i->id];
  o.before = i->path_position;
  i->path_position += i->path_speed / p->total;
  if (i->path_position >= 1 && i->path_speed > 0 || i->path_position <= 0 && i->path_speed < 0) {
    end = true;
    bool fwd = i->path_speed > 0;
    switch ((int)i->path_endaction) {
    case 1:
      i->path_position -= fwd ? 1 : -1;
      break;
    case 3:
      i->path_speed = -i->path_speed;
      i->path_position = fwd ? 1 : 0;
      break;
    default:
      i->path_position = fwd ? 1 : 0;
      i->path_index = -1;
    }
  }
  float x, y;
  onPath(*p, i->path_position, x, y);
  x += o.x;
  y += o.y;
  if (x != i->x || y != i->y) {
    i->direction = point_direction(i->x, i->y, x, y);
    i->put(x, y);
  }
  i->set_speed(0);
  return end; // on a path the normal speed is set to 0, only the direction follows. With a speed left from charging, an
              // enemy shook and turned round every step
}
void replayAct(int r) {
  if (r == -4) {
    G.v_done = 1;
    return;
  }
  if (r >= 0)
    gotoRoom(r);
  else if (r == -2 || r == -3) {
    for (int o = 0; o < NOBJECTS; o++)
      for (auto* n : {"objEnemy", "objEnemyIdle", "objKnockedOut", "objECrawl", "objMiscEnemy", "objEHideM16",
                      "objFatmanEating", "objFatmanTelephone", r == -3 ? "objBoss" : "", r == -3 ? "objBossgun" : "",
                      r == -3 ? "objFiles" : "", r == -3 ? "objCeoTable" : ""})
        if (!strcmp(OBJECTS[o].name, n)) {
          std::vector<Instance*> all = rt_group((float)o);
          for (auto* i : all)
            if (!i->dead)
              instance_destroy(i, i);
        }
  } else if (r <= -10) {
    size_t n = -10 - r;
    auto& all = rt_all();
    Instance* p = nullptr;
    for (int o = 0; o < NOBJECTS && !p; o++)
      if (!strcmp(OBJECTS[o].name, "objPlayer"))
        for (auto* i : rt_group((float)o))
          if (!i->dead) {
            p = i;
            break;
          }
    if (p && n < all.size() && boxOf(all[n])) {
      const Box b = *boxOf(all[n]);
      p->put((b.l + b.r) / 2, (b.t + b.b) / 2);
    }
  }
}
void botGrid(float gn, Instance* p) {
  static float glass[2] = {-1, -1};
  if (glass[0] < 0)
    for (int o = 0; o < NOBJECTS; o++) {
      if (!strcmp(OBJECTS[o].name, "objGlassPanelH"))
        glass[0] = o;
      if (!strcmp(OBJECTS[o].name, "objGlassPanelV"))
        glass[1] = o;
    }
  Grid* g = grid(gn);
  for (int j = 0; j < g->h; j++)
    for (int i = 0; i < g->w; i++) {
      float x = g->x + (i + .5f) * g->cw, y = g->y + (j + .5f) * g->ch;
      g->c[j * g->w + i] =
          !freeAt(p, x, y, false) || touching(p, glass[0], x, y, false) || touching(p, glass[1], x, y, false);
    }
} // glass stops the player without being solid   // tests: where can the player stand
bool botStep(float gn, float x, float y, float gx, float gy, float& tx, float& ty) { // tests: next point to walk to
  Grid* g = grid(gn);
  if (!g)
    return false;
  gx = std::min(std::max(gx, g->x), g->x + g->w * g->cw - 1);
  gy = std::min(std::max(gy, g->y), g->y + g->h * g->ch - 1);
  Grid keep = *g;
  auto clear = [&](float X, float Y, int r) {
    int a = down((X - g->x) / g->cw), b = down((Y - g->y) / g->ch);
    for (int j = -r; j <= r; j++)
      for (int i = -r; i <= r; i++)
        if (a + i >= 0 && b + j >= 0 && a + i < g->w && b + j < g->h)
          g->c[(b + j) * g->w + a + i] = 0;
  };
  clear(x, y, 0);
  clear(gx, gy, 1);
  static float p = path_add();
  paths[(int)p].pinned = true;
  bool ok = mp_grid_path(gn, p, x, y, gx, gy, 0) != 0;
  *g = keep;
  if (!ok)
    return false;
  auto& q = paths[(int)p];
  size_t n = 1;
  while (n + 1 < q.px.size() && point_distance(x, y, q.px[n], q.py[n]) < 5)
    n++;
  tx = q.px[n];
  ty = q.py[n];
  return true;
}
// ---- files: kept in memory; names lose the working folder
static std::string key(const Str& s) {
  std::string k = s.c();
  for (auto& c : k)
    if (c == '\\')
      c = '/';
  size_t a = k.find_first_not_of('/');
  return a == std::string::npos ? "" : k.substr(a);
}
struct Open {
  std::string name, data;
  size_t at;
  bool write, live;
};
static std::vector<Open> open_;
static float slot(Open o) {
  for (size_t i = 0; i < open_.size(); i++)
    if (!open_[i].live) {
      open_[i] = o;
      return (float)i;
    }
  open_.push_back(o);
  return (float)open_.size() - 1;
}
static Open* F_(float f) {
  return f >= 0 && f < open_.size() && open_[(int)f].live ? &open_[(int)f] : nullptr;
}
float file_exists(const Str& n) {
  return files.count(key(n)) != 0;
}
float file_delete(const Str& n) {
  files.erase(key(n));
  return 0;
}
float file_text_open_read(const Str& n) {
  auto f = files.find(key(n));
  if (f == files.end())
    return -1;
  return slot({f->first, f->second, 0, false, true});
}
float file_text_open_write(const Str& n) {
  files[key(n)] = "";
  return slot({key(n), "", 0, true, true});
}
float file_text_close(float f) {
  if (Open* o = F_(f)) {
    if (o->write)
      files[o->name] = o->data, filesVer++;
    o->live = false;
    o->data.clear();
  }
  return 0;
}
float file_text_eof(float f) {
  Open* o = F_(f);
  return !o || o->at >= o->data.size();
}
Str file_text_read_string(float f) {
  Open* o = F_(f);
  if (!o)
    return Str();
  size_t e = o->data.find('\n', o->at);
  if (e == std::string::npos)
    e = o->data.size();
  Str r = Str::copy(o->data.data() + o->at, e - o->at);
  o->at = e;
  return r;
}
float file_text_read_real(float f) {
  Open* o = F_(f);
  if (!o)
    return 0;
  const char* b = o->data.c_str() + o->at;
  char* e;
  float v = strtof(b, &e);
  o->at += e - b;
  return v;
}
float file_text_readln(float f) {
  if (Open* o = F_(f)) {
    size_t e = o->data.find('\n', o->at);
    o->at = e == std::string::npos ? o->data.size() : e + 1;
  }
  return 0;
}
float file_text_write_string(float f, const Str& s) {
  if (Open* o = F_(f))
    o->data += s.c();
  return 0;
}
float file_text_writeln(float f) {
  if (Open* o = F_(f))
    o->data += '\n';
  return 0;
}
// ---- input
static int code(float k) {
  return k >= 0 && k < 256 ? (int)k : 0;
}
static bool any(const Input& i) {
  for (int k = 2; k < 256; k++)
    if (i.key[k])
      return true;
  return false;
}
static bool down_(const Input& i, int k) {
  return k == 1 ? any(i) : k == 0 ? !any(i) : i.key[k];
}
float keyboard_check(float k) {
  return down_(*input, code(k));
}
float keyboard_check_direct(float k) {
  return down_(*input, code(k));
}
float keyboard_check_pressed(float k) {
  return down_(*input, code(k)) && !down_(before, code(k));
}
float mouse_check_button(float b) {
  return b >= 1 && b <= 3 && held.button[(int)b];
}
float mouse_check_button_pressed(float b) {
  return b >= 1 && b <= 3 && held.button[(int)b] && !before.button[(int)b];
}
float mouse_clear(float b) {
  if (b >= 1 && b <= 3)
    held.button[(int)b] = false;
  return 0;
}
float display_mouse_get_x() {
  return input->mx;
}
float display_mouse_get_y() {
  return input->my;
}
float display_get_width() {
  return DISPLAY_W;
}
float display_get_height() {
  return DISPLAY_H;
}
float window_handle() {
  return 0;
}
float show_message(const Str& s) {
  fprintf(stderr, "[message] %s\n", s.c());
  return 0;
}
// ---- sound: what the game can ask (is it still playing?) is counted in steps, so replays do not depend on the sound
// hardware; mixer.cpp makes it audible
struct Playing {
  int sound, until;
};
static std::vector<Playing> playing;
static int playBase = 100000; // finished sounds are dropped from the front now and then, so the list stays short
// songs: numbers from STREAM up; every opened stream is new, so closing the last one never stops the new one. One song
// plays at a time, so stop and volume mean that one
constexpr int STREAM = 4000000;
static int streams, songNow;
static bool isSong(float s) {
  return s >= STREAM;
}
float audio_play_sound(float s, float, float loop) {
  if (isSong(s)) {
    songNow = (int)s;
    musPlay(((int)s - STREAM) % 64 - 1);
    return s;
  }
  if (s < 0 || s >= soundLen.size())
    return -1;
  if (playing.size() >= 64) {
    size_t k = 0;
    while (k < playing.size() && playing[k].until <= frameNo)
      k++;
    playing.erase(playing.begin(), playing.begin() + k);
    playBase += (int)k;
  }
  playing.push_back({(int)s, T(loop) ? 0x7fffffff : frameNo + soundLen[(int)s]});
  sndPlay(playBase + (int)playing.size() - 1, (int)s, T(loop));
  return (float)(playBase + (int)playing.size() - 1);
}
float sound_play(float s) {
  return audio_play_sound(s, 0, 0);
}
static Playing* handle(float h) {
  int k = (int)h - playBase;
  return k >= 0 && k < (int)playing.size() ? &playing[k] : nullptr;
}
float audio_is_playing(float s) {
  if (s >= playBase) {
    auto* p = handle(s);
    return p && p->until > frameNo;
  }
  for (auto& p : playing)
    if (p.sound == (int)s && p.until > frameNo)
      return 1;
  return 0;
}
float audio_stop_sound(float s) {
  if (isSong(s)) {
    musStop();
    return 0;
  }
  if (s >= playBase)
    sndStop((int)s);
  else
    sndStopKind((int)s);
  if (auto* p = handle(s))
    p->until = 0;
  else
    for (auto& q : playing)
      if (q.sound == (int)s)
        q.until = 0;
  return 0;
}
float audio_sound_gain(float s, float g, float) {
  if (isSong(s))
    musVolume(g);
  return 0;
}
float audio_create_stream(const Str& f) {
  streams = (streams + 1) % 150000;
  return (float)(STREAM + streams * 64 + songFind(f.c()) + 1);
}
float audio_destroy_stream(float s) {
  if (isSong(s) && (int)s == songNow)
    musStop();
  return 0;
}
float sound_exists(float s) {
  return s >= 0 && s < soundLen.size();
}
// ---- tiles
static bool inTile(const Tile& t, int d, float x, float y) {
  return t.depth == d && x >= t.x && y >= t.y && x < t.x + t.w && y < t.y + t.h;
}
float tile_layer_find(float d, float x, float y) {
  for (auto& t : tiles)
    if (inTile(t, (int)d, x, y))
      return (float)(&t - tiles.data());
  return -1;
} // our own number: real ids do not fit a float
float tile_exists(float n) {
  return n >= 0 && n < tiles.size() && tiles[(int)n].w > 0;
}
float tile_delete(float n) {
  if (tile_exists(n) != 0)
    tiles[(int)n].w = 0, tilesVer++;
  return 0;
}
float tile_layer_hide(float d) {
  if (!layerHidden[(int)d])
    layerHidden[(int)d] = true, rt_listVer++, rt_lookVer++;
  return 0;
}
float tile_layer_show(float d) {
  if (layerHidden.erase((int)d))
    rt_listVer++, rt_lookVer++;
  return 0;
}
// ---- rooms
enum { NONE, GOTO, RESTART_GAME, LOAD, END };
static int pend;
static int pendRoom;
static std::string pendFile;
static bool started;
// Instances of a checkpoint: three quarters of their memory is zeros, so only the other words are kept, with one bit
// per word that says which. All their fields may be moved as plain memory (rt.h: Str, Var, Arr)
class Kept {
  typedef uint32_t __attribute__((may_alias)) Word;
  std::vector<uint32_t> w;
  std::vector<int> at;
  static std::vector<uint32_t>* named;
  static inline uint32_t* one(uint32_t* w, uint32_t v) {
    if (surfaceWord(v))
      named->push_back(surfaceOf(v));
    *w = v;
    return w + 1;
  }
  static uint32_t* put(uint32_t* w, const void* p, size_t n) {
    const Word* a = (const Word*)p;
    n /= 4;
    for (size_t i = 0; i < n; i += 32) {
      uint32_t *m = w++, b = 0;
      size_t k = i, e = std::min(n, i + 32);
      for (; k + 4 <= e; k += 4) {
        uint32_t p = a[k], q = a[k + 1], r = a[k + 2], s = a[k + 3];
        if (!(p | q | r | s))
          continue;
        uint32_t t = 1u << (k - i);
        if (p)
          b |= t, w = one(w, p);
        if (q)
          b |= t << 1, w = one(w, q);
        if (r)
          b |= t << 2, w = one(w, r);
        if (s)
          b |= t << 3, w = one(w, s);
      }
      for (; k < e; k++)
        if (uint32_t v = a[k])
          b |= 1u << (k - i), w = one(w, v);
      *m = b;
    }
    return w;
  }
  static const uint32_t* get(const uint32_t* w, void* p, size_t n) {
    Word* a = (Word*)p;
    for (size_t i = 0; i < n / 4; i += 32) {
      uint32_t b = *w++;
      for (size_t k = i, e = std::min(n / 4, i + 32); k < e; k++, b >>= 1)
        a[k] = b & 1 ? *w++ : 0;
    }
    return w;
  }
  static Instance* room() {
    alignas(64) static unsigned char b[sizeof(Instance)];
    return (Instance*)b;
  }

public:
  std::vector<uint32_t> names;    // the surfaces named in it, noted while packing
  std::vector<int> ids, pathRefs; // instance ids and the paths their fields name, noted while packing
  Kept() {
  }
  Kept(const Kept&) = delete;
  ~Kept() {
    int all = 1 << 30;
    free(all);
  }
  bool free(int& n) {
    for (; n > 0 && !at.empty(); n--) {
      if (!(at.back() & 1)) {
        at.pop_back();
        n++;
        continue;
      }
      Instance* o = look(at.size() - 1);
      at.pop_back();
      o->slots([](auto*& p) {
        if (p) {
          typedef std::remove_reference_t<decltype(*p)> C;
          p->~C();
          p = nullptr;
        }
      });
      o->~Instance();
    }
    return at.empty();
  } // up to n instances, from the end; true: none left
  size_t size() const {
    return at.size();
  }
  void add(const Instance& i) {
    named = &names;
    ids.push_back((int)i.id);
    auto note = [&](float v) {
      int k = (int)v;
      if (v == (float)k && k > 0)
        pathRefs.push_back(k);
    };
    note(i.v_path);
    note((float)i.path_index);
    static_assert(sizeof(Instance) % 4 == 0);
    static uint32_t out[(sizeof(Instance) + 2 * sizeof(Globals)) / 4 + 4096];
    bool deep = i.owns();
    uint32_t* e; // most own no memory: then there is nothing to copy first, and later nothing to free
    if (deep) {
      Instance* c = room();
      memcpy((void*)c, &i, sizeof i);
      c->own(i);
      e = put(out, c, sizeof *c);
    } else
      e = put(out, &i, sizeof i);
    const_cast<Instance&>(i).slots([&](auto*& p) {
      if (p) {
        typedef std::remove_reference_t<decltype(*p)> C;
        static_assert(sizeof(C) % 4 == 0);
        if (e + sizeof(C) / 4 + sizeof(C) / 128 + 1 > out + sizeof out / 4)
          rt_warn("a checkpoint object is too big"), abort();
        if constexpr (HasMyPath<C>::value)
          note(p->v_my_path);
        if (!p->owns()) {
          e = put(e, p, sizeof(C));
          return;
        }
        deep = true;
        alignas(64) static unsigned char b[sizeof(C)];
        C* q = (C*)b;
        memcpy((void*)q, p, sizeof(C));
        q->own(*p);
        e = put(e, q, sizeof(C));
      }
    });
    at.push_back((int)w.size() * 2 + deep);
    w.insert(w.end(), out, e);
  }
  void expect(size_t n) {
    at.reserve(n);
    w.reserve(n * 96);
  }
  void done() {
    if (smallMemory || w.capacity() > w.size() + w.size() / 4 + 64)
      w.shrink_to_fit(), at.shrink_to_fit();
    if (smallMemory || ids.capacity() > ids.size() + ids.size() / 4 + 16)
      ids.shrink_to_fit(), pathRefs.shrink_to_fit();
  }
  Instance* look(size_t k) const { // to read or copy it, until the next look
    Instance* o = room();
    const uint32_t* p = get(&w[at[k] >> 1], o, sizeof *o);
    o->slots([&](auto*& q) {
      if (q) {
        typedef std::remove_reference_t<decltype(*q)> C;
        alignas(64) static unsigned char b[sizeof(C)];
        q = (C*)b;
        p = get(p, q, sizeof(C));
      }
    });
    return o;
  }
};
std::vector<uint32_t>* Kept::named;
// A persistent room we left. Nothing touches it until we come back, so all checkpoints made meanwhile share one packed
// copy
struct Left {
  std::vector<Tile> tiles;
  std::map<int, bool> hidden;
  EngineVars vars;
  Kept inst;
};
struct Stash {
  std::shared_ptr<Left> left;
};
static std::map<int, Stash> stash;
// The room the pause menu was opened from: its objects stay as they are until we go back, instead of being packed
// and built again (a busy room took the pause step some 20 ms on the PSP). Only persistent objects stay live while
// the pause menu runs, as before.
struct Suspended {
  bool valid = false;
  int room = -1;
  EngineVars vars;
  std::vector<Tile> tiles;
  std::map<int, bool> hidden;
  std::vector<Instance*> inst;
};
static Suspended suspended;
static std::vector<Instance*> old; // objects to free a few per step
static void dropSuspended() {
  if (!suspended.valid)
    return;
  suspended.valid = false;
  old.insert(old.end(), suspended.inst.begin(), suspended.inst.end());
  suspended.inst.clear();
  suspended.tiles.clear();
  suspended.hidden.clear();
  suspended.room = -1;
}
struct Save {
  Kept inst;
  Globals g;
  EngineVars r;
  std::vector<Tile> tiles;
  std::map<int, bool> hidden;
  int room, next, song;
  std::map<int, std::shared_ptr<Left>> stash;
  std::vector<uint32_t> names;
}; // names: the surfaces in g
static std::vector<Save*> gone; // replaced checkpoints, freed a few instances per step
static bool freeSaves(int n) {
  while (!gone.empty()) {
    Save* s = gone.back();
    if (!s->inst.free(n))
      return false;
    while (!s->stash.empty()) {
      auto l = s->stash.begin();
      if (l->second.use_count() == 1 && !l->second->inst.free(n))
        return false;
      s->stash.erase(l);
    }
    delete s;
    gone.pop_back();
  }
  return true;
}
static std::map<std::string, Save*> saves;
static Globals fresh;
static void keepPathRef(std::vector<uint8_t>& keep, float v) {
  int k = (int)v;
  if (v == (float)k && k > 0 && k < (int)keep.size())
    keep[k] = 1;
}
static void keepInstancePaths(const Instance& i, std::vector<uint8_t>& keep) {
  keepPathRef(keep, i.v_path);
  keepPathRef(keep, (float)i.path_index);
  const_cast<Instance&>(i).slots([&](auto*& p) {
    if (p) {
      typedef std::remove_reference_t<decltype(*p)> C;
      if constexpr (HasMyPath<C>::value)
        keepPathRef(keep, p->v_my_path);
    }
  });
}
static void keepKeptPaths(const Kept& k, std::vector<uint8_t>& keep) {
  for (int p : k.pathRefs)
    if (p > 0 && p < (int)keep.size())
      keep[p] = 1;
}
static bool instanceUsesPath(const Instance& i, int id) {
  if ((int)i.v_path == id || (int)i.path_index == id)
    return true;
  bool hit = false;
  const_cast<Instance&>(i).slots([&](auto*& p) {
    if (p) {
      typedef std::remove_reference_t<decltype(*p)> C;
      if constexpr (HasMyPath<C>::value)
        hit = hit || (int)p->v_my_path == id;
    }
  });
  return hit;
}
static void sweepPaths() {
  std::vector<uint8_t> keep(paths.size(), 0);
  for (size_t i = 1; i < paths.size(); i++)
    if (paths[i].pinned)
      keep[i] = 1;
  std::vector<int> ids;
  for (auto* i : rt_all()) {
    ids.push_back((int)i->id);
    keepInstancePaths(*i, keep);
  }
  for (auto* i : suspended.inst) {
    ids.push_back((int)i->id);
    keepInstancePaths(*i, keep);
  }
  for (auto& k : stash) {
    if (!k.second.left)
      continue;
    const Kept& p = k.second.left->inst;
    ids.insert(ids.end(), p.ids.begin(), p.ids.end());
    keepKeptPaths(p, keep);
  }
  for (auto& k : saves)
    if (Save* s = k.second) {
      ids.insert(ids.end(), s->inst.ids.begin(), s->inst.ids.end());
      keepKeptPaths(s->inst, keep);
      for (auto& q : s->stash) {
        ids.insert(ids.end(), q.second->inst.ids.begin(), q.second->inst.ids.end());
        keepKeptPaths(q.second->inst, keep);
      }
    }
  std::sort(ids.begin(), ids.end());
  ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  for (auto it = pathAt.begin(); it != pathAt.end();)
    if (!std::binary_search(ids.begin(), ids.end(), it->first))
      it = pathAt.erase(it);
    else
      ++it;
  for (size_t i = 1; i < paths.size(); i++)
    if (paths[i].live && !keep[i])
      paths[i] = Path();
}
static bool keptPath(int id) {
  auto has = [&](const Kept& k) {
    return std::find(k.pathRefs.begin(), k.pathRefs.end(), id) != k.pathRefs.end();
  };
  for (auto* i : suspended.inst)
    if (instanceUsesPath(*i, id))
      return true;
  for (auto& k : stash)
    if (k.second.left && has(k.second.left->inst))
      return true;
  for (auto& k : saves)
    if (Save* s = k.second) {
      if (has(s->inst))
        return true;
      for (auto& q : s->stash)
        if (has(q.second->inst))
          return true;
    }
  return false;
}
static void releaseInstancePaths(Instance* i) {
  pathAt.erase((int)i->id);
  int refs[3] = {(int)i->v_path, (int)i->path_index, 0};
  const_cast<Instance&>(*i).slots([&](auto*& p) {
    if (p) {
      typedef std::remove_reference_t<decltype(*p)> C;
      if constexpr (HasMyPath<C>::value)
        refs[2] = (int)p->v_my_path;
    }
  });
  for (int id : refs)
    if (id > 0 && id < (int)paths.size() && paths[id].live && !paths[id].pinned && !keptPath(id))
      paths[id] = Path();
}
static void sweepGrids() {
  std::vector<bool> held(grids.size());
  auto hold = [&](float g) {
    if (g >= 1 && g < (int)grids.size())
      held[(int)g] = true;
  };
  hold(G.v_grid);
  for (auto& k : saves)
    if (k.second)
      hold(k.second->g.v_grid);
  for (size_t i = 1; i < grids.size(); i++)
    if (grids[i].live && !held[i]) {
      std::vector<uint8_t>().swap(grids[i].c);
      grids[i].w = grids[i].h = 0;
      grids[i].live = false;
    }
}
void gotoRoom(int r) {
  if (r >= 0 && r < (int)rooms.size()) {
    pend = GOTO;
    pendRoom = r;
  }
}
void EngineVars::set_room(float r) {
  gotoRoom((int)r);
}
float room_goto(float r) {
  gotoRoom((int)r);
  return 0;
}
float room_goto_next() {
  gotoRoom((int)R.room + 1);
  return 0;
}
float room_next(float r) {
  return r + 1 < rooms.size() ? r + 1 : -1;
}
float room_previous(float r) {
  return r - 1;
}
float room_restart() {
  stash.erase((int)R.room);
  R.room_persistent = 0;
  gotoRoom((int)R.room);
  return 0;
}
float room_set_persistent(float r, float v) {
  if (room_exists(r) != 0)
    rooms[(int)r].persistent = T(v);
  return 0;
}
float room_set_view(float r, float n, float vis, float x, float y, float w, float h, float px, float py, float pw,
                    float ph, float hb, float vb, float, float, float obj) {
  if (room_exists(r) != 0 && n >= 0 && n < 8)
    rooms[(int)r].view[(int)n] = {T(vis),  (int)x,  (int)y,  (int)w,  (int)h,  (int)px,
                                  (int)py, (int)pw, (int)ph, (int)hb, (int)vb, (int)obj};
  return 0;
}
float game_restart() {
  pend = RESTART_GAME;
  return 0;
}
float game_end() {
  pend = END;
  return 0;
}
// run an event for every instance: by object number, then age, as GameMaker's lists are kept
static std::map<int, std::vector<int>> objsWith;
static std::vector<std::vector<uint16_t>> collides;
static std::vector<int> hasCollide;
static void index() {
  if (!objsWith.empty())
    return;
  collides.resize(NOBJECTS);
  for (int e = 0; e < NEVENTS; e++) {
    objsWith[EVENTS[e].type << 16 | (EVENTS[e].type == 4 ? 0 : EVENTS[e].sub)].push_back(EVENTS[e].obj);
  }
  for (auto& v : objsWith) {
    std::sort(v.second.begin(), v.second.end());
    v.second.erase(std::unique(v.second.begin(), v.second.end()), v.second.end());
  }
  hasCollide = objsWith[4 << 16];
  std::map<int, std::map<int, bool>> want;
  for (int e = 0; e < NEVENTS; e++)
    if (EVENTS[e].type == 4)
      want[EVENTS[e].obj][EVENTS[e].sub] = true;
  for (int a : hasCollide) {
    auto& w = want[a];
    collides[a].assign(NOBJECTS, 0);
    for (int b = 0; b < NOBJECTS; b++)
      for (int k = b; k >= 0; k = OBJECTS[k].parent)
        if (w.count(k)) {
          collides[a][b] = (uint16_t)(k + 1);
          break;
        }
  }
}
// a snapshot of one object's instances on a shared stack, so nothing is allocated; events may nest and create or
// destroy
static std::vector<Instance*> pool;
struct Only {
  size_t from, end;
  Only(int obj) : from(pool.size()) {
    for (auto* i : rt_own(obj))
      if (usable(i))
        pool.push_back(i);
    end = pool.size();
  }
  ~Only() {
    pool.resize(from);
  }
};
template <class F> static void each(int obj, F f) {
  if (rt_own(obj).empty())
    return;
  Only l(obj);
  for (size_t k = l.from; k < l.end && !pend; k++)
    f(pool[k]);
} // once an event asked for another room (or a load, restart, end), no other instance gets its turn, as in Studio: the
  // lift started its fade again and threw the player back
static void all(int type, int sub, bool visibleOnly = false) {
  auto f = objsWith.find(type << 16 | sub);
  if (f == objsWith.end())
    return;
  const int born = rt_next_id(); // an object made during this event waits for the next one: a bullet fired in a step
                                 // begins to move in the step after
  for (int o : f->second)
    each(o, [&](Instance* i) {
      if (usable(i) && (int)i->id < born && (!visibleOnly || T(i->visible)))
        rt_event(i, i, type, sub);
    });
}
void eventAll(int type, int sub, bool visibleOnly) {
  all(type, sub, visibleOnly);
}
static const CodeDef* codeFor(int room, int inst) {
  static std::map<std::pair<int, int>, const CodeDef*> m;
  if (m.empty())
    for (const CodeDef* c = ROOMCODE; c->fn; c++)
      m[{c->room, c->inst}] = c;
  auto f = m.find({room, inst});
  return f == m.end() ? nullptr : f->second;
}
static Instance* nobody() {
  static Instance* n = new Instance();
  *n = Instance();
  n->id = -4;
  return n;
}
static void enter(int r) {
  const int PAUSE = pauseRoomId();
  if (started && (int)R.room == PAUSE)
    gfxDropShot();
  closeMasks();
  bool first = !started;
  if (started)
    all(7, 5);
  const bool suspending = started && r == PAUSE && (int)R.room != PAUSE;
  const bool resuming = started && suspended.valid && (int)R.room == PAUSE && r == suspended.room;
  if (suspending) {
    if (suspended.valid)
      dropSuspended();
    suspended.valid = true;
    suspended.room = (int)R.room;
    suspended.vars = R;
    suspended.tiles = std::move(tiles);
    suspended.hidden = std::move(layerHidden);
    suspended.inst.clear();
    std::vector<Instance*> keep;
    keep.reserve(rt_all().size());
    for (auto* i : rt_all()) {
      if (i->dead)
        old.push_back(i);
      else if (T(i->persistent))
        keep.push_back(i);
      else
        suspended.inst.push_back(i);
    }
    rt_set_live(keep, 0);
  } else if (started) { // leave: keep persistent instances, stash or drop the rest
    if (!resuming)
      dropSuspended();
    std::vector<Instance*> keep, rest;
    for (auto* i : rt_all())
      (i->dead ? rest : T(i->persistent) ? keep : rest).push_back(i);
    if (T(R.room_persistent)) {
      auto& s = stash[(int)R.room];
      s.left = std::make_shared<Left>();
      s.left->tiles = std::move(tiles);
      s.left->hidden = std::move(layerHidden);
      s.left->vars = R;
      std::vector<Instance*> alive;
      for (auto* i : rest)
        if (!i->dead)
          alive.push_back(i);
      copyInst(alive, s.left->inst);
      for (auto* i : rest)
        delete i;
    } else
      for (auto* i : rest)
        delete i;
    rt_set_live(keep, 0);
  }
  static const std::vector<int> FRESH = [] {
    std::vector<int> v;
    for (int k = 0; k < N_room; k++)
      for (auto* n : {"rmScore", "rmChapter", "rmMCChapter"})
        if (!strcmp(NAMES_room[k], n))
          v.push_back(k);
    return v;
  }();
  if (std::count(FRESH.begin(), FRESH.end(), r)) {
    dropSaves();
    stash.clear();
  } // a level or a home is over: nothing leads back to its rooms, and kept with every checkpoint they would fill the
    // PSP's memory within one long session
  sweepPaths();
  sweepGrids();
  started = true;
  here = &rooms[r];
  R.room = (float)r;
  R.room_width = (float)here->w;
  R.room_height = (float)here->h;
  R.room_speed = (float)here->speed;
  R.room_persistent = (float)here->persistent;
  R.view_enabled = (float)here->views;
  R.background_color = (float)here->colour;
  R.background_showcolor = (float)here->showcolour;
  R.view_current = 0;
  for (int i = 0; i < 8; i++) {
    auto& v = here->view[i];
    R.view_visible[i] = v.visible;
    R.view_xview[i] = v.x;
    R.view_yview[i] = v.y;
    R.view_wview[i] = v.w;
    R.view_hview[i] = v.h;
    R.view_xport[i] = v.px;
    R.view_yport[i] = v.py;
    R.view_wport[i] = v.pw;
    R.view_hport[i] = v.ph;
    R.view_angle[i] = 0;
    R.view_object[i] = v.obj;
    R.view_hborder[i] = v.hb;
    R.view_vborder[i] = v.vb;
    auto& b = here->bg[i];
    R.background_visible[i] = b.visible;
    R.background_index[i] = b.idx;
    R.background_x[i] = b.x;
    R.background_y[i] = b.y;
    R.background_xscale[i] = R.background_yscale[i] = R.background_alpha[i] = 1;
    R.background_blend[i] = 0xffffff;
  }
  stillLayout();
  gfxMouse();
  auto f = stash.find(r);
  if (resuming) { // back from the pause menu: the room's own objects were kept as they were
    auto l = rt_all();
    l.insert(l.end(), suspended.inst.begin(), suspended.inst.end());
    std::stable_sort(l.begin(), l.end(), [](Instance* a, Instance* b) {
      return a->id < b->id;
    });
    rt_set_live(l, 0);
    tilesVer++;
    tiles = std::move(suspended.tiles);
    layerHidden = std::move(suspended.hidden);
    memcpy(R.view_xview, suspended.vars.view_xview, sizeof(float) * 8 * 13);
    suspended.valid = false;
    suspended.inst.clear();
    suspended.tiles.clear();
    suspended.hidden.clear();
    suspended.room = -1;
  } else if (f != stash.end()) { // back in a persistent room: it carries on as it was
    auto l = rt_all();
    const Kept& k = f->second.left->inst;
    for (size_t i = 0; i < k.size(); i++)
      l.push_back(new Instance(*k.look(i)));
    std::stable_sort(l.begin(), l.end(), [](Instance* a, Instance* b) {
      return a->id < b->id;
    });
    rt_set_live(l, 0);
    tilesVer++;
    if (f->second.left.use_count() == 1) {
      tiles = std::move(f->second.left->tiles);
      layerHidden = std::move(f->second.left->hidden);
    } else {
      tiles = f->second.left->tiles;
      layerHidden = f->second.left->hidden;
    }
    EngineVars& o = f->second.left->vars;
    memcpy(R.view_xview, o.view_xview, sizeof(float) * 8 * 13);
    stash.erase(f);
  } else {
    readRoom(*here);
    tilesVer++;
    tiles = here->tile;
    layerHidden.clear();
    std::vector<std::pair<Instance*, int>> made;
    for (size_t k = 0; k < here->inst.size(); k++) {
      auto& d = here->inst[k];
      if (d.obj < 0)
        continue;
      Instance* i = rt_new(d.obj, d.x, d.y);
      i->image_xscale = d.sx;
      i->image_yscale = d.sy;
      i->image_angle = d.rot;
      i->image_blend = (float)d.colour;
      made.push_back({i, (int)k});
    }
    settle(); // the create events ask hundreds of collision questions
    for (auto& m : made)
      if (!m.first->dead) {
        rt_event(m.first, m.first, 0, 0);
        if (auto* c = codeFor(r, m.second))
          if (!m.first->dead)
            c->fn(m.first, m.first);
      }
    if (first)
      all(7, 2);
    if (auto* c = codeFor(r, -1)) {
      Instance* n = nobody();
      c->fn(n, n);
    }
    std::vector<InstDef>().swap(here->inst);
    std::vector<Tile>().swap(here->tile); // "= {}" would keep the memory: 4.3 MB after a visit to all rooms
  }
  all(7, 4);
  rt_sweep();
}
static void copyInst(const std::vector<Instance*>& from, Kept& to) {
  to.expect(from.size());
  for (auto* i : from)
    if (!i->dead)
      to.add(*i);
  to.done();
}
static std::string pendSave;
// A restart used to copy some 500 instances and free as many in one step (30 to 48 ms on a PSP). A checkpoint never
// changes, so the copy for the next restart is made ahead, a few instances per step, and the old ones are freed the
// same way.
static struct {
  const Save* of = nullptr;
  std::vector<std::pair<const Kept*, int>> from;
  std::vector<Instance*> inst;
  bool wait = false;
} ready; // from: the room's instances, then those of the stored rooms
static Instance* fresh_(size_t k) {
  return new Instance(*ready.from[k].first->look(ready.from[k].second));
}
static void readyFor(const Save* s) {
  ready.of = s;
  ready.from.clear();
  auto add = [](const Kept& k) {
    for (size_t i = 0; i < k.size(); i++)
      ready.from.push_back({&k, (int)i});
  };
  add(s->inst);
  ready.inst.reserve(ready.from.size());
  ready.wait = smallMemory && rt_free && rt_free() < (int)(ready.from.size() * 1100) + (1 << 20);
} // wait: memory is too short for a spare copy, the restart will make it
static void readyDrop() {
  old.insert(old.end(), ready.inst.begin(), ready.inst.end());
  ready.inst.clear();
  ready.of = nullptr;
}
static void dropSaves() {
  if (ready.of)
    readyDrop();
  for (auto& k : saves)
    if (Save* s = k.second)
      gone.push_back(s);
  saves.clear();
  files.erase("tempsave.sav");
  files.erase("restart.dat");
  filesVer++;
}
static void readyStep() {
  if (!gone.empty())
    freeSaves(15);
  for (int k = 0; k < 40 && !old.empty(); k++) {
    delete old.back();
    old.pop_back();
  }
  if (ready.of && !ready.wait && old.empty())
    for (int k = 0; k < 10 && ready.inst.size() < ready.from.size(); k++)
      ready.inst.push_back(fresh_(ready.inst.size()));
}
float game_save(const Str& n) {
  Save*& s = saves[key(n)];
  if (ready.of)
    readyDrop();
  if (s) {
    gone.push_back(s);
    if (smallMemory && rt_free && rt_free() < 2 << 20)
      freeSaves(1 << 30);
  }
  s = new Save;
  copyInst(rt_all(), s->inst);
  s->g = G;
  surfaceNames(&s->g, sizeof(Globals), s->names);
  s->r = R;
  s->tiles = tiles;
  s->hidden = layerHidden;
  s->room = (int)R.room;
  s->song = musSong;
  s->next = rt_next_id();
  for (auto& k : stash)
    s->stash[k.first] = k.second.left;
  if (suspended.valid) {
    auto l = std::make_shared<Left>();
    l->tiles = suspended.tiles;
    l->hidden = suspended.hidden;
    l->vars = suspended.vars;
    copyInst(suspended.inst, l->inst);
    s->stash[suspended.room] = l;
  }
  readyFor(s);
  files[key(n)] = "checkpoint";
  sweepPaths();
  sweepGrids();
  return 0;
}
static void sweepSurfaces(
    bool loaded = false) { // everything that can still name a surface: globals, live and stored instances, checkpoints
  if (!surfaceCount())
    return;
  std::vector<uint32_t> m, active;
  auto add = [&](const void* p, size_t n) {
    surfaceNames(p, n, m);
  };
  auto addActive = [&](const void* p, size_t n) {
    surfaceNames(p, n, m);
    surfaceNames(p, n, active);
  };
  auto known = [&](const std::vector<uint32_t>& v) {
    m.insert(m.end(), v.begin(), v.end());
  };
  (void)loaded; // the restored room's instances are the live ones: scan them as usual
  addActive(&G, sizeof G);
  for (auto* i : rt_all())
    i->blocks(addActive);
  for (auto& k : stash)
    if (k.second.left)
      known(k.second.left->inst.names);
  for (auto& k : saves)
    if (Save* s = k.second) {
      known(s->names);
      known(s->inst.names);
      for (auto& q : s->stash)
        known(q.second->inst.names);
    }
  surfaceSweep(m, active);
}
float game_load(const Str& n) {
  if (saves.count(key(n))) {
    pend = LOAD;
    pendFile = key(n);
  } else
    rt_warn("game_load: no such save");
  return 0;
}
static void load(const Save& s) {
  if (ready.of != &s)
    readyDrop();
  dropSuspended();
  old.insert(old.end(), rt_all().begin(), rt_all().end());
  stash.clear();
  if (!ready.of)
    readyFor(&s);
  if (ready.wait) {
    for (auto* i : old)
      delete i;
    old.clear();
  } // memory is short: no second set of objects beside the old one
  std::vector<Instance*> all_;
  all_.swap(ready.inst);
  for (size_t k = all_.size(); k < ready.from.size(); k++)
    all_.push_back(fresh_(k));
  ready.inst.reserve(ready.from.size());
  std::vector<Instance*> l(all_.begin(), all_.begin() + s.inst.size());
  rt_set_live(l, s.next);
  float t = R.current_time;
  G = s.g;
  R = s.r;
  R.current_time = t;
  runsStale = true;
  if (!(tiles == s.tiles)) {
    tilesVer++;
    tiles = s.tiles;
  }
  layerHidden = s.hidden;
  here = &rooms[s.room];
  stillLayout();
  for (auto& k : s.stash)
    stash[k.first].left = k.second;
  sweepPaths();
  sweepGrids();
}
void gameStart() {
  index();
  static Input none;
  input = &none;
  gfxMouse();
  G = fresh;
  achLoadState();
  if (pauseRoomId() < N_room)
    readRoom(rooms[pauseRoomId()]);
  enter(0);
}
int stashed() {
  int n = 0;
  for (auto& s : stash)
    if (s.second.left)
      n += (int)s.second.left->inst.size();
  return n;
} // tests
static void settlePending() {
  for (int n = 0; pend && pend != END && n < 20; n++) {
    int p = pend;
    pend = NONE;
    auto note = [&](const char* w) {
      if (rt_log) {
        char b[80];
        snprintf(b, sizeof b, "%s %s", w, NAMES_room[(int)R.room]);
        rt_log(b);
      }
    };
    note("leaving");
    const int PAUSE = pauseRoomId();
    if (p == GOTO) {
      const bool quick =
          pendRoom == PAUSE ||
          ((int)R.room == PAUSE && (stash.count(pendRoom) || suspended.valid && pendRoom == suspended.room));
      enter(pendRoom);
      if (!quick)
        sweepSurfaces(), rt_free&& rt_free() < 4 << 20 && gfxGiveBack();
    } // into the pause menu and back without the search for unused surfaces: 5 ms, and it held up the menu. The next
      // real change of rooms does it
    else if (p == LOAD) {
      load(*saves[pendFile]), sweepSurfaces(true);
      if (pendFile == key("restart.dat") && musSong != saves[pendFile]->song) {
        if (saves[pendFile]->song < 0)
          musStop();
        else
          audio_play_sound(G.v_currentsong, 100, 1);
      } // Restart from a home, a shop or a boss: its song went on in the chapter's first room
    } else {
      for (size_t k = 0; k < playing.size(); k++)
        if (playing[k].until == 0x7fffffff) {
          sndStop(playBase + (int)k);
          playing[k].until = 0;
        } // the police siren went on in the menu
      for (auto* i : rt_all())
        delete i;
      dropSuspended();
      stash.clear();
      dropSaves();
      rt_clear_lists();
      G.v_listsready = G.v_bonuslist = G.v_roomlist = G.v_showlist = 0;
      rt_set_live({}, 0);
      surfaceSweep({}, {});
      gfxDropShot();
      started = false;
      enter(0);
    }
    note("now in");
  }
}
// ---- one step
static bool animate(Instance* i) { // true: an event ran
  int n = spriteFrames(i->sprite_index);
  i->image_index += i->image_speed;
  if (!n)
    return false;
  if (i->image_index >= n)
    i->image_index = i->image_index < 2 * n ? i->image_index - n : std::fmod(i->image_index, (float)n);
  else if (i->image_index < 0)
    i->image_index += n;
  else
    return false; // below 2n the difference is exact: what fmod gives
  return rt_event(i, i, 7, 7);
}
static void advance(Instance* i) {
  if (i->friction != 0 && i->speed != 0) {
    float s = i->speed > 0 ? i->speed - i->friction : i->speed + i->friction;
    if ((i->speed > 0) != (s > 0))
      s = 0;
    i->set_speed(s);
  }
  if (i->gravity != 0) {
    i->hspeed += lengthdir_x(i->gravity, i->gravity_direction);
    i->set_vspeed(i->vspeed + lengthdir_y(i->gravity, i->gravity_direction));
  }
  if (i->path_index >= 0 && follow(i))
    rt_event(i, i, 7, 8);
  i->put(i->x + i->hspeed, i->y + i->vspeed);
  i->runs = i->hspeed != 0 || i->vspeed != 0 || i->speed != 0 || i->gravity != 0;
}
extern int rt_order;
static void collisions() {
  Shape a, b;
  for (int o : hasCollide)
    each(o, [&](Instance* i) {
      auto& c = collides[o];
      size_t n = rt_all().size(); // events only add at the end; the destroyed stay until the sweep
      struct Who {
        std::vector<uint16_t> k;
        int order = -1;
        size_t upto = 0;
      };
      static std::vector<Who> list(NOBJECTS);
      Who& w = list[o]; // places of the instances this object has an event for: few of the hundreds
      if (w.order != rt_order)
        w.order = rt_order, w.k.clear(), w.upto = 0;
      for (auto& objs = rt_objs(); w.upto < n; w.upto++)
        if (c[objs[w.upto]])
          w.k.push_back((uint16_t)w.upto);
      for (size_t m = 0, end = w.k.size(); m < end; m++) {
        size_t k = w.k[m];
        int t = c[rt_objs()[k]];
        if (pend || !usable(i))
          break;
        Instance* j = rt_all()[k];
        if (j == i || !usable(j))
          continue;
        const Box *p = boxOf(i), *q = boxOf(j);
        if (!p || !q || !overlap(*p, *q))
          continue;
        shape(i, a);
        shape(j, b);
        if (!hit(a, b))
          continue;
        bool solid = T(i->solid) || T(j->solid);
        auto back = [](Instance* k) {
          k->put(k->xprevious, k->yprevious);
          if (k->path_index >= 0)
            k->path_position = pathAt[(int)k->id].before;
        };
        auto on = [](Instance* k) {
          if (k->path_index >= 0)
            follow(k);
          k->put(k->x + k->hspeed, k->y + k->vspeed);
        }; // who follows a path goes back and on along it
        if (solid)
          back(i), back(j);
        rt_event(i, j, 4, t - 1);
        if (solid && usable(i) && usable(j)) {
          on(i);
          on(j);
          shape(i, a);
          shape(j, b);
          if (hit(a, b))
            back(i), back(j);
        }
      }
    });
}
uint32_t (*rt_clock)();
uint32_t tLogic, tDraw;
bool gameStep(const Input& raw) {
  uint32_t t0 = rt_clock ? rt_clock() : 0;
  frameNo++;
  Input in = raw;
  if (achStep(raw)) {
    memset(in.key, 0, sizeof in.key);
    memset(in.button, 0, sizeof in.button);
    in.interact = in.attackOnly = in.pickOnly = false;
    in.wheel = 0;
  }
  held = in;
  input = &held;
  R.current_time = frameNo * (1000.0f / 60);
  gfxMouse();
  for (int i = 0; i < 8; i++)
    if (auto& b = here->bg[i]; b.hs || b.vs) {
      R.background_x[i] += b.hs;
      R.background_y[i] += b.vs;
      if (b.idx >= 0) {
        if (b.ht)
          R.background_x[i] = std::fmod(R.background_x[i], (float)images[b.idx].w);
        if (b.vt)
          R.background_y[i] = std::fmod(R.background_y[i], (float)images[b.idx].h);
      }
    } // the road in the ending
  // one walk instead of three: hundreds of instances do not fit the PSP's 16 KB cache. What stands still has xprevious
  // == x already; what has no moving picture needs no animate()
  static std::vector<Instance*> snap;
  static std::vector<int> anim;
  settleDown();
  snap = rt_all();
  anim.clear();
  for (int k = 0, n = (int)snap.size(); k < n; k++) {
    Instance* i = snap[k];
    if (!usable(i))
      continue;
    if (!i->still) {
      i->xprevious = i->x;
      i->yprevious = i->y;
    }
    if (i->image_speed != 0 || i->image_index != 0)
      anim.push_back(k);
  }
  for (int k : anim)
    if (Instance* i = snap[k]; usable(i) && !pend && animate(i)) {
      for (size_t m = k + 1; m < snap.size() && !pend; m++)
        if (i = snap[m]; usable(i) && (i->image_speed != 0 || i->image_index != 0))
          animate(i);
      break;
    } // an event may have changed any of the others: look at all that follow
  all(3, 1);
  for (int a = 0; a < 12; a++) {
    auto f = objsWith.find(2 << 16 | a);
    if (f == objsWith.end())
      continue;
    for (int o : f->second)
      each(o, [&](Instance* i) {
        if (usable(i)) {
          int v = (int)i->alarm[a];
          if (v > 0) {
            if (--v == 0) {
              i->alarm[a] = -1;
              rt_event(i, i, 2, a);
            } else
              i->alarm[a] = (float)v;
          }
        }
      });
  }
  for (int k = 0; k < 256; k++) {
    bool d = down_(held, k), w = down_(before, k);
    if (d && !w && k > 1)
      R.keyboard_lastkey = R.keyboard_key = (float)k;
    if (d)
      all(5, k);
    if (d && !w)
      all(9, k);
    if (!d && w)
      all(10, k);
  }
  for (int b = 1; b <= 3; b++) {
    bool pressed = held.button[b] && !before.button[b], down = held.button[b],
         released = !in.button[b] && before.button[b];
    if (pressed) {
      if (b == 1 && in.attackOnly) {
      } else if (b == 2 && in.pickOnly) {
      } else
        all(6, 52 + b);
    }
    if (down) {
      if (b == 1 && in.attackOnly) {
        static bool built;
        static std::vector<int> attackObjs;
        if (!built) {
          built = true;
          for (auto* n :
               {"objPlayerMouse", "objPlayerPig", "objPlayerBiker", "objPlayerBikerHouse", "objPlayerShieldMouse"})
            for (int o = 0; o < NOBJECTS; o++)
              if (!strcmp(OBJECTS[o].name, n)) {
                attackObjs.push_back(o);
                break;
              }
        }
        for (int o : attackObjs)
          each(o, [&](Instance* i) {
            if (usable(i))
              rt_event(i, i, 6, 50);
          });
      } else if (b == 2 && in.pickOnly) {
        static bool built;
        static std::vector<int> pickObjs;
        if (!built) {
          built = true;
          for (auto* n : {"objPlayerMouse", "objPlayerPig", "objPlayerBiker", "objPlayerBikerHouse",
                          "objPhoneConversation", "objTutorialLight", "objLightingEngine"})
            for (int o = 0; o < NOBJECTS; o++)
              if (!strcmp(OBJECTS[o].name, n)) {
                pickObjs.push_back(o);
                break;
              }
        }
        for (int o : pickObjs)
          each(o, [&](Instance* i) {
            if (usable(i))
              rt_event(i, i, 6, 51);
          });
      } else
        all(6, 49 + b);
    }
    if (released) {
      if (b == 1 && in.attackOnly) {
      } else if (b == 2 && in.pickOnly) {
        static bool built;
        static std::vector<int> pickRel;
        if (!built) {
          built = true;
          for (auto* n : {"objPlayerMouse", "objPlayerPig", "objPlayerBiker", "objPlayerBikerHouse",
                          "objPhoneConversation", "objTutorialLight", "objLightingEngine", "objGolfBag"})
            for (int o = 0; o < NOBJECTS; o++)
              if (!strcmp(OBJECTS[o].name, n)) {
                pickRel.push_back(o);
                break;
              }
        }
        for (int o : pickRel)
          each(o, [&](Instance* i) {
            if (usable(i))
              rt_event(i, i, 6, 57);
          });
      } else
        all(6, 55 + b);
    }
  }
  if (held.interact && !before.interact) { // the demo preset's Cross (execution/interact) uses the old
                                           // mouse-interaction events without making L or R interact
    const int born = rt_next_id();
    all(6, 54);
    static bool built;
    static std::vector<int> only53, held51, held50;
    if (!built) {
      built = true;
      auto has = [&](int o, int sub) {
        auto f = objsWith.find(6 << 16 | sub);
        return f != objsWith.end() && std::binary_search(f->second.begin(), f->second.end(), o);
      };
      for (int o = 0; o < NOBJECTS; o++)
        if (has(o, 53) && !has(o, 54))
          only53.push_back(o);
      auto add = [&](std::vector<int>& v, const char* n) {
        for (int i = 0; i < NOBJECTS; i++)
          if (!strcmp(OBJECTS[i].name, n)) {
            v.push_back(i);
            return;
          }
      };
      for (auto* n : {"objBedClip", "objInvestigationFileSpread", "objKitchenCounterClip1", "objKitchenCounterClip2",
                      "objKitchenCounterClip3", "objKitchenShelfClip", "objLivingRoomClip1", "objLivingRoomClip2",
                      "objMCForm", "objPlayerForm", "objTableClip"})
        add(held51, n);
      for (auto* n : {"objDumpster", "objJanitorComputer"})
        add(held50, n);
    }
    if (!pend)
      for (int o : only53)
        each(o, [&](Instance* i) {
          if ((int)i->id < born && usable(i))
            rt_event(i, i, 6, 53);
        });
    if (!pend)
      for (int o : held51)
        each(o, [&](Instance* i) {
          if ((int)i->id < born && usable(i))
            rt_event(i, i, 6, 51);
        });
    if (!pend)
      for (int o : held50)
        each(o, [&](Instance* i) {
          if ((int)i->id < born && usable(i))
            rt_event(i, i, 6, 50);
        });
  }
  if (in.wheel > 0)
    all(6, 60);
  if (in.wheel < 0)
    all(6, 61);
  all(3, 0);
  snap = rt_all();
  for (auto* i : snap)
    if ((i->runs || i->path_index >= 0) && usable(i) && !pend)
      advance(i);
  {
    auto f = objsWith.find(7 << 16);
    if (f != objsWith.end())
      for (int o : f->second)
        each(o, [&](Instance* i) {
          boxOf(i);
          auto& b = i->box;
          if (b.r < 0 || b.b < 0 || b.l > here->w || b.t > here->h)
            rt_event(i, i, 7, 0);
        });
  }
  collisions();
  all(3, 2);
  rt_sweep();
  uint32_t t1 = rt_clock ? rt_clock() : 0;
  if (!pend)
    drawFrame();
  else
    gfxPresentSkip();
  if (rt_clock) {
    uint32_t t2 = rt_clock();
    tLogic = t1 - t0;
    tDraw = t2 - t1;
  }
  rt_sweep();
  before = raw;
  if (!pend && (int)R.room != pauseRoomId())
    readyStep(); // no checkpoint copies or frees while the pause menu is open: they belong to gameplay time
  settlePending();
  return pend != END;
}
uint32_t stateHash() {
  uint32_t h = 2166136261u;
  auto add = [&](const void* p, size_t n) {
    for (size_t k = 0; k < n; k++)
      h = (h ^ ((const uint8_t*)p)[k]) * 16777619u;
  };
  for (auto* i : rt_all()) {
    float v[] = {i->id,    i->object_index, i->x,           i->y,          i->direction,
                 i->speed, i->sprite_index, i->image_index, i->image_angle};
    for (auto& f : v)
      f += 0.0f;
    add(v, sizeof v);
  }
  add(&rs, 4);
  return h;
}
// long session test: a new game in the same run, as if the title screen had been reached again. Checkpoints and all
// memory stay as they are
void testReset() {
  for (auto& p : playing)
    p.until = 0;
  for (auto* i : rt_all())
    delete i;
  dropSuspended();
  stash.clear();
  dropSaves();
  rt_clear_lists();
  rt_set_live({}, 100001);
  started = false;
  pend = NONE;
  before = Input();
  held = Input();
  stamp = 0;
  static std::map<std::string, std::string> f0;
  static bool got;
  if (!got)
    got = true, f0 = files;
  files = f0;
  achLoadState();
  G = fresh;
  R = EngineVars();
  rs = 0x12345678;
  frameNo = 0;
  sweepPaths();
  sweepGrids();
  surfaceSweep({}, {});
  gfxDropShot();
  enter(0);
}
