// Fills triangles with the PSP's graphics chip (GE). The chip draws frame N while the CPU works on frame N+1.
// Textures are 4- or 8-bit sheets: all stay in memory compressed, unpacked when first drawn (see "art" below).
// GameMaker surfaces become sparse 128x128 tiles in main memory: a tile is copied to a scratch area in video memory,
// drawn on, and copied back, all by the GE. Small surfaces (light, menus) keep full 32-bit colour, because light is
// built from many faint layers; their tiles live in video memory while there is room, with no copying.
#ifdef __PSP__
#include <unordered_map>
#include "gfx.h"
#include "psp.h"
#include <zlib.h>
#include <algorithm>
#include <malloc.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <pspsuspend.h>
struct Sheet {
  int at;
  uint16_t w, h;
  uint8_t lw, lh, fmt, pad;
  int packed;
};
struct Pic {
  int first, n;
};
struct Part {
  uint16_t x, y, w, h, u, v, sheet, pal;
};
static uint8_t* tex;
static Sheet* sheets;
static int* pals;
static Pic* pics;
static Part* parts;
static int nPals;
static uint32_t** whitePal;
struct Own {
  int w, h, bw;
  Px* px;
  bool solid = false;
  bool sw16 = false;   // full-resolution RGB565 snapshot (the pause menu's background)
  bool vram16 = false; // the snapshot lives in video memory (linear); otherwise it is swizzled in main memory
};
static std::vector<Own*> own; // pictures made while playing: pix = -2, -3, ...
static int keepOwn(Own* o) {
  for (size_t i = 0; i < own.size(); i++)
    if (!own[i]) {
      own[i] = o;
      return -2 - (int)i;
    }
  own.push_back(o);
  return -1 - (int)own.size();
}
#ifdef GECOUNT
#include "gecount.h"
#else
#define gcQuads(...)
#define gcPicture()
#define gcAt(x, y)
#endif
enum { KEPT = 0x7fffffff };
static Own* inArena; // at most one of them has its pixels among the unpacked sheets, as sheet number nSheets
enum {
  TS = 128,
  FB = 512 * 272 * 4,
  SCRATCH = FB * 2,
  IBQ = 2000,
  VT = GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D
};
struct Vert {
  uint16_t u, v;
  Px c;
  float x, y, z;
};
struct State {
  int kind = -1;
  const void* p = nullptr;
  int pal = 0, blend = -1;
  bool fog = false;
  Px fc = 0;
  bool operator==(const State& o) const {
    return kind == o.kind && p == o.p && pal == o.pal && blend == o.blend && fog == o.fog;
  }
};
struct Stamp {
  State s;
  int v, n;
  short x0, y0, x1, y1;
  int zero, al;
  Px c;
  bool all;
}; // al: its strength, if it is see-through all over and lands on a small surface (level() makes the alpha that stays
   // there from it). all: one plain rectangle
enum { SMALL, FULL, VID }; // kinds of tile memory: 16-bit, 32-bit, 32-bit in video memory
struct TileMem {
  uint16_t* px = nullptr;
  int mem = SMALL;
  bool live = false;
  uint8_t least = 0, most = 0;
  bool fresh = false;
  uint16_t used[32] = {};
  std::vector<uint32_t> rects;
}; // least, most: the alpha it was last covered with all over, and the highest since
   // used: which blocks (8 wide, 4 high) hold anything, a bit each. rects: the same as few rectangles (x, y, w, h in
   // points), fresh: they are up to date
static const std::vector<uint32_t>& rectsOf(TileMem& m) {
  if (m.fresh)
    return m.rects;
  m.fresh = true;
  m.rects.clear();
  uint16_t u[32];
  memcpy(u, m.used, sizeof u);
  for (int r = 0; r < 32; r++)
    while (u[r]) {
      int a = __builtin_ctz(u[r]), n = __builtin_ctz(~((uint32_t)u[r] >> a)), e = r;
      const uint32_t k = ((1u << n) - 1) << a, edge = k | k << 1 | k >> 1;
      while (e < 32 && (u[e] & edge & 0xffff) == k)
        u[e++] &= ~k;
      m.rects.push_back(a * 8 | r * 4 << 8 | n * 8 << 16 | (e - r) * 4 << 24);
    }
  return m.rects;
}
static void useAll(TileMem& m, bool all) {
  memset(m.used, all ? 255 : 0, sizeof m.used);
  m.fresh = false;
}
struct Surf : Target {
  int tw, th;
  bool full;
  std::vector<TileMem> t;
  Px clear = 0;
  std::vector<Stamp> stamps;
  bool now = false, exact = false, ready = false;
  int shape = -1;
  std::vector<std::pair<TileMem*, std::pair<void*, int>>> runs;
}; // stamps: drawn on it, but not done yet: waits until someone looks at the surface, and a clear throws it away. now:
   // it used another surface, so do not wait
static std::vector<Surf*> waiting, every;
static Target screen{CANVAS_W, CANVAS_H};
static Vert* vbuf[2];
static uint32_t* list[2];
static uint16_t ib[IBQ * 6] __attribute__((aligned(64)));
static int buf, nq;
static uint32_t drawOfs;
static uint32_t shownOfs; // the buffer on the screen now (the other one while direct)
static bool open_;
GfxStats gs;
static volatile uint32_t geEnd;
static uint32_t geStart;
static int frames;
bool gfxVsync = true;
static uint32_t now() {
  return sceKernelGetSystemTimeLow();
}
// memory the GE may still be reading is handed back two frames later
struct Late {
  void* p;
  int frame, mem;
};
static std::vector<Late> late;
static std::vector<uint16_t*> freeTiles[3]; // mem -1: ordinary memory
static void later(void* p, int mem) {
  if (p)
    late.push_back({p, frames, mem});
}
static void reap(bool all) {
  size_t k = 0;
  for (auto& l : late)
    if (all || frames - l.frame >= 3) {
      if (l.mem == VID)
        freeTiles[VID].push_back((uint16_t*)l.p); // video memory: nothing to allocate again
      else if (l.mem >= 0 && (int)freeTiles[l.mem].size() < (l.mem == FULL ? 4 : 8))
        freeTiles[l.mem].push_back((uint16_t*)l.p);
      else
        free(l.p), gs.tileMem -= l.mem >= 0;
    } else
      late[k++] = l;
  late.resize(k);
}
// ---- art: unpacked sheets. On most PSPs there is room for all (22 MB): what is drawn is unpacked at once if it has to
// be, the rest little by little while the game waits for the screen. A PSP-1000 has only the 4 MB of "volatile" memory
// for them, which the system lends while the PSP is awake: there the sheet unused for longest gives way. A floor draws
// less than 2 MB
struct Block {
  int at, size, sheet;
};
static std::vector<Block> blocks; // the arena from start to end; sheet -1: free
static int MAXQ = 7000; // quads in a picture and the floor work before it. The most seen in 41 recordings: 1,400; a
                        // PSP-1000 has room for 4,000
static int LISTW =
    40 * 1024; // words in a drawing list. The credits need 137 KB; with memory to spare the list is bigger
static uint8_t* arena;
static int arenaSize, nSheets, nHint;
static bool artAll; // the whole unpacked set fits; then spare time may load every sheet ahead of time
static const uint16_t* hints;
struct Art {
  uint8_t* px;
  int last;
  bool pinned;
};
static Art* art;
bool artBorrowed, artInList; // artInList: commands not yet handed to the chip name an unpacked sheet
static struct {
  int sheet = -1;
  uint8_t* px;
  z_stream z;
  bool made = false;
} job; // the sheet being unpacked in spare time
static int sizeOf(const Sheet& h) {
  return ((h.w * h.h >> (h.fmt ? 0 : 1)) + 63) & ~63;
}
static void wait();
static bool artTake(bool first = false) {
  void* p = nullptr;
  int n = 0,
      e = first ? sceKernelVolatileMemTryLock(0, &p, &n)
                : sceKernelVolatileMemLock(
                      0, &p, &n); // at the start a plugin may hold it for good: do without instead of waiting for ever
  if (e < 0 || !p) {
    pspLog("the extra 4 MB are not available: %08x\n", e);
    return false;
  }
  arena = (uint8_t*)p;
  arenaSize = n & ~63;
  return artBorrowed = true;
}
static int nParts, nPics;
static bool artMake() {
  int all = 0;
  for (int i = 0; i < nSheets; i++)
    all += sizeOf(sheets[i]);
  if (!(art = (Art*)calloc(nSheets + 1, sizeof(Art))))
    return false;
  const int want = smallMemory ? 3 << 20 : std::min(all, 12 << 20);
  if (!smallMemory || !artTake(true))
    for (arenaSize = want; !(arena = (uint8_t*)memalign(64, arenaSize)); arenaSize = arenaSize / 2 & ~63)
      if (arenaSize < 2 << 20)
        return false;
  blocks.assign(1, {0, arenaSize, -1});
  artAll = arenaSize >= all;
  pspLog("pictures: %d KB in %d sheets, room for %d KB unpacked%s\n", all >> 10, nSheets, arenaSize >> 10,
         artBorrowed ? " (borrowed)" : "");
  return true;
}
static uint8_t* artRoom(int k, int need,
                        int age) { // a place for sheet k; sheets unused for more than `age` pictures may go
  for (;;) {
    size_t best = blocks.size();
    for (size_t i = 0; i < blocks.size(); i++)
      if (blocks[i].sheet < 0 && blocks[i].size >= need &&
          (best == blocks.size() || blocks[i].size < blocks[best].size))
        best = i;
    if (best < blocks.size()) {
      Block& b = blocks[best];
      int at = b.at, left = b.size - need;
      b.size = need;
      b.sheet = k;
      if (left)
        blocks.insert(blocks.begin() + best + 1, {at + need, left, -1});
      return arena + at;
    }
    size_t o = blocks.size();
    for (size_t i = 0; i < blocks.size(); i++)
      if (int s = blocks[i].sheet; s >= 0 && s != job.sheet && !art[s].pinned && art[s].last < frames - age &&
                                   (o == blocks.size() || art[s].last < art[blocks[o].sheet].last))
        o = i;
    if (o == blocks.size())
      return nullptr;
    art[blocks[o].sheet].px = nullptr;
    blocks[o].sheet = -1;
    if (o + 1 < blocks.size() && blocks[o + 1].sheet < 0) {
      blocks[o].size += blocks[o + 1].size;
      blocks.erase(blocks.begin() + o + 1);
    }
    if (o && blocks[o - 1].sheet < 0) {
      blocks[o - 1].size += blocks[o].size;
      blocks.erase(blocks.begin() + o);
    }
  }
}
static bool jobStep(int bytes) { // true: the sheet is ready
  const Sheet& h = sheets[job.sheet];
  uLong had = job.z.total_out;
  job.z.avail_out = std::min<int>(bytes, (h.w * h.h >> (h.fmt ? 0 : 1)) - job.z.total_out);
  int r = inflate(&job.z, Z_SYNC_FLUSH);
  if (r != Z_STREAM_END && (r != Z_OK && r != Z_BUF_ERROR || job.z.total_out == had)) {
    if (!unpackRaw(tex + h.at, h.packed, job.px, h.w * h.h >> (h.fmt ? 0 : 1)))
      gs.artMiss++;
    r = Z_STREAM_END;
  } // once more from the start
  if (r != Z_STREAM_END && (int)job.z.total_out < h.w * h.h >> (h.fmt ? 0 : 1))
    return false;
  art[job.sheet].px = job.px;
  job.sheet = -1;
  return true;
}
static uint8_t* unpackSheet(int k) { // needed now
  uint32_t t = now();
  const Sheet& h = sheets[k];
  int need = sizeOf(h);
  if (k == job.sheet)
    while (!jobStep(1 << 20)) {
    }
  else {
    uint8_t* p = artRoom(k, need, 2);
    if (!p)
      p = artRoom(k, need, 1);
    if (!p) {
      wait();
      p = artRoom(k, need, 0);
    }
    if (!p) {
      gs.artMiss++;
      return arena;
    }
    if (!unpackRaw(tex + h.at, h.packed, p, h.w * h.h >> (h.fmt ? 0 : 1)))
      gs.artMiss++;
    art[k].px = p;
  }
  gs.art++;
  gs.artKB += need >> 10;
  static int step;
  static uint32_t sum;
  if (step != frames)
    step = frames, sum = 0;
  sum += now() - t;
  gs.artWorst = std::max(gs.artWorst, sum);
  return art[k].px;
}
static inline uint8_t* pixels(const Sheet& h) {
  int k = &h - sheets;
  Art& a = art[k];
  a.last = frames;
  artInList = true;
  uint8_t* p = a.px;
  return p ? p : unpackSheet(k);
}
void artIdle(uint32_t us, int room) { // up to about `us` of spare time: the sheets this room is known to want soon,
                                      // then the pause menu's, then, if there is room for everything, all others
  static int was = -1, at = 0, end = 0, pat = 0, paend = 0, rest = 0;
  static bool pauseKnown;
  if (room != was) {
    was = room;
    at = end = 0;
    for (int i = 0; i + 1 < nHint && hints[i + 1]; i += 2 + hints[i + 1])
      if (hints[i] == room)
        at = i + 2, end = at + hints[i + 1];
  }
  if (!pauseKnown) {
    pauseKnown = true;
    int pid = pauseRoomId();
    for (int i = 0; i + 1 < nHint && hints[i + 1]; i += 2 + hints[i + 1])
      if (hints[i] == pid)
        pat = i + 2, paend = pat + hints[i + 1];
  }
  for (uint32_t t = now(); now() - t < us;) {
    if (job.sheet < 0) {
      int k = -1;
      while (at < end && k < 0) {
        k = hints[at++];
        if (k >= nSheets || art[k].px) {
          if (k < nSheets)
            art[k].last = frames;
          k = -1;
        }
      }
      while (pat < paend && k < 0) {
        k = hints[pat++];
        if (k >= nSheets || art[k].px) {
          if (k < nSheets)
            art[k].last = frames;
          k = -1;
        }
      }
      if (k < 0 && !smallMemory && artAll)
        while (rest < nSheets && k < 0) {
          k = rest++;
          if (art[k].px)
            k = -1;
        }
      if (k < 0)
        return;
      uint8_t* p = artRoom(k, sizeOf(sheets[k]), 600);
      if (!p)
        return;
      if (!job.made) {
        if (inflateInit2(&job.z, -15) != Z_OK)
          return;
        job.made = true;
      } else
        inflateReset(&job.z);
      job.sheet = k;
      job.px = p;
      art[k].last = frames;
      job.z.next_in = tex + sheets[k].at;
      job.z.avail_in = sheets[k].packed;
      job.z.next_out = p;
      gs.artAhead++;
    }
    jobStep(8192);
  }
}
static void keepOwn();
void artSleep() { // the PSP needs its 4 MB back before it sleeps. Only while !artInList
  if (!artBorrowed)
    return;
  sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
  job.sheet = -1;
  memset(art, 0, (nSheets + 1) * sizeof(Art));
  blocks.assign(1, {0, arenaSize, -1});
  artBorrowed = false;
  keepOwn();
  sceKernelDcacheWritebackInvalidateAll();
  sceKernelVolatileMemUnlock(0); // nothing of ours may reach that memory later from the cache
}
static bool glowLost;
void gfxWoke() {
  glowLost = true;
}
void gfxWipe() {
  wait();
  memset((void*)0x44000000, 0x5a, 2 << 20);
} // sleep empties the video memory
void artWake() {
  if (!artTake()) {
    static uint8_t* own_;
    if (!own_)
      own_ = (uint8_t*)memalign(64, 2 << 20);
    arena = own_;
    arenaSize = own_ ? 2 << 20 : 0;
  }
  blocks.assign(1, {0, arenaSize, -1});
}
bool gfxLoad(const std::string& dir) {
  size_t size;
  tex = loadFile(dir + "/tex", size);
  if (!tex) {
    pspLog("cannot load the pictures\n");
    return false;
  }
  if (memcmp(tex, "HMT2", 4))
    return false;
  int* h = (int*)(tex + 4);
  sheets = (Sheet*)(h + 5);
  nSheets = h[0];
  nHint = h[4];
  pals = (int*)(sheets + h[0]);
  nPals = h[1];
  pics = (Pic*)(pals + h[1]);
  parts = (Part*)(pics + h[2]);
  nParts = h[3];
  nPics = h[2];
  hints = (const uint16_t*)(parts + h[3]);
  if (!artMake()) {
    pspLog("no memory for the pictures\n");
    return false;
  }
  whitePal = (uint32_t**)calloc(nPals, sizeof(void*));
  sceKernelDcacheWritebackInvalidateAll();
  return true;
}
// ---- state: one batch grows until something changes
static State cur, on;
static int first;
static int clipNow[4];
static bool stampOff;
static void proj(float cx, float cy, float hw, float hh) {
  gcAt(cx - hw, cy - hh);
  ScePspFMatrix4 m;
  memset(&m, 0, sizeof m);
  m.x.x = 1 / hw;
  m.y.y = -1 / hh;
  m.z.z = 1;
  m.w.x = -cx / hw;
  m.w.y = cy / hh;
  m.w.w = 1;
  sceGuSetMatrix(GU_PROJECTION, &m);
}
static void onScreen() {
  sceGuDrawBufferList(GU_PSM_8888, (void*)drawOfs, 512);
  sceGuOffset(2048 - 240, 2048 - 136);
  sceGuViewport(2048, 2048, 480, 272);
  sceGuScissor(0, 0, 480, 272);
  proj(240, 135, 240, 136);
  clipNow[0] = -1;
}
static bool noAlpha;
static void texAlpha() {
  if (noAlpha)
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA), noAlpha = false;
} // after a solid picture
static void base() {
  static ScePspFMatrix4 id = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  sceGuDepthRange(65535, 0);
  sceGuEnable(GU_SCISSOR_TEST);
  sceGuDisable(GU_DEPTH_TEST);
  sceGuDepthMask(GU_TRUE);
  sceGuDisable(GU_CULL_FACE);
  sceGuShadeModel(GU_SMOOTH);
  sceGuDisable(GU_CLIP_PLANES);
  sceGuDisable(GU_DITHER);
  sceGuDisable(GU_STENCIL_TEST);
  sceGuSetMatrix(GU_VIEW, &id);
  sceGuSetMatrix(GU_MODEL, &id);
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
  sceGuTexWrap(GU_CLAMP, GU_CLAMP);
  sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
  noAlpha = false;
  sceGuTexOffset(0, 0);
  sceGuEnable(GU_BLEND);
  sceGuAlphaFunc(GU_GREATER, 0, 0xff);
  on = State();
  onScreen();
}
static void apply(const State& s) {
  texAlpha();
  if (s.blend != on.blend)
    switch (s.blend) {
    case 1:
      sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0xffffff);
      break;
    case 2:
      sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_COLOR, 0, 0);
      break;
    case 3:
      sceGuBlendFunc(GU_ADD, GU_FIX, GU_ONE_MINUS_SRC_COLOR, 0, 0);
      break;
    default:
      sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    }
  bool test = s.kind && s.blend != 3;
  if (on.kind < 0 || test != (on.kind && on.blend != 3)) {
    if (test)
      sceGuEnable(GU_ALPHA_TEST);
    else
      sceGuDisable(GU_ALPHA_TEST);
  }
  if (s.kind != on.kind) {
    if (s.kind)
      sceGuEnable(GU_TEXTURE_2D);
    else
      sceGuDisable(GU_TEXTURE_2D);
  }
  if (s.kind == 1) {
    const Sheet& h = *(const Sheet*)s.p;
    if (on.kind != 1 || on.p != s.p) {
      sceGuTexMode(h.fmt ? GU_PSM_T8 : GU_PSM_T4, 0, 0, GU_TRUE);
      sceGuTexImage(0, 1 << h.lw, 1 << h.lh, h.w, pixels(h));
      sceGuTexScale(1024.0f / (1 << h.lw), 1024.0f / (1 << h.lh));
    }
    if (on.kind != 1 || on.pal != s.pal || on.fog != s.fog || ((const Sheet*)on.p)->fmt != h.fmt) {
      int n = h.fmt ? 256 : 16;
      uint32_t* c = (uint32_t*)(tex + pals[s.pal]);
      if (s.fog) {
        uint32_t*& w = whitePal[s.pal];
        if (!w) {
          w = (uint32_t*)memalign(64, n * 4);
          if (w)
            for (int i = 0; i < n; i++)
              w[i] = c[i] | 0xffffff;
        }
        if (w)
          c = w;
      }
      sceGuClutMode(GU_PSM_8888, 0, 255, 0);
      sceGuClutLoad(n / 8, c);
    }
  } else if (s.kind == 2) {
    if (on.kind != 2 || on.p != s.p) {
      sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);
      sceGuTexImage(0, TS, TS, TS, s.p);
      sceGuTexScale(1024.0f / TS, 1024.0f / TS);
    }
  } else if (s.kind == 4) {
    if (on.kind != 4 || on.p != s.p) {
      sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
      sceGuTexImage(0, TS, TS, TS, s.p);
      sceGuTexScale(1024.0f / TS, 1024.0f / TS);
    }
  } else if (s.kind == 3) {
    const Own* o = (const Own*)s.p;
    if (o->solid)
      sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB), noAlpha = true;
    if (o->sw16) {
      sceGuTexMode(GU_PSM_5650, 0, 0, o->vram16 ? GU_FALSE : GU_TRUE);
      sceGuTexImage(0, 512, 512, 512, o->px);
    } else {
      sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
      sceGuTexImage(0, 512, 512, o->bw, o->px);
    }
    sceGuTexScale(2, 2);
  }
  on = s;
}
static int ticks;
static bool listNear() {
  if (++ticks & 15)
    return false;
  int n = sceGuCheckList();
  gs.listMost = std::max(gs.listMost, n);
  return n > LISTW * 4 - 12288;
} // looks every 16th time. 12 KB are left then: more than 16 batches, tiles or matrices take (at most some 500 bytes
  // each)
static bool noRoom(const State& s) {
  if (s.kind != 1)
    return false;
  int k = (const Sheet*)s.p - sheets;
  if (!art[k].px)
    unpackSheet(k);
  return !art[k].px;
} // after a spill every sheet may give way
static void runNow(), start();
static void spill(); // draws what the list holds now and goes on with an empty one: costs time, never a picture. Only
                     // just before clip() and apply(). Never needed so far
static void drawRange(int f, int n) {
  while (n > 0) {
    int b = f / IBQ * IBQ, k = std::min(n, b + IBQ - f);
    gcQuads(vbuf[buf] + f * 4, k);
    sceGuDrawArray(GU_TRIANGLES, VT, k * 6, ib + (f - b) * 6, vbuf[buf] + b * 4);
    gs.batches++;
    f += k;
    n -= k;
  }
}
static void clip() {
  if (clipNow[0] != cx0 || clipNow[1] != cy0 || clipNow[2] != cx1 || clipNow[3] != cy1) {
    clipNow[0] = cx0;
    clipNow[1] = cy0;
    clipNow[2] = cx1;
    clipNow[3] = cy1;
    sceGuScissor(cx0, cy0 + 1, std::max(0, cx1 - cx0), std::max(0, cy1 - cy0));
  }
}
static void flush() {
  if (nq == first || tgt != &screen)
    return;
  if (listNear() || noRoom(cur))
    spill();
  clip();
  apply(cur);
  drawRange(first, nq - first);
  first = nq;
}
static inline int byte(float v) {
  return v <= 0 ? 0 : v >= 255 ? 255 : (int)(v + .5f);
}
static inline Px colour(const V& v) {
  return byte(v.r) | byte(v.g) << 8 | byte(v.b) << 16 | (Px)byte(v.a * 255) << 24;
}
static void mark(Surf& f, int x0, int y0, int x1, int y1) { // these points may hold something now
  x0 = std::max(x0, 0) >> 3;
  y0 = std::max(y0, 0) >> 2;
  x1 = (std::min(x1, f.w) + 7) >> 3;
  y1 = (std::min(y1, f.h) + 3) >> 2;
  if (x1 <= x0)
    return;
  for (int i = x0 >> 4; i * 16 < x1; i++) {
    int l = std::max(x0 - i * 16, 0), r = std::min(x1 - i * 16, 16);
    const uint16_t k = (uint16_t)(((1u << (r - l)) - 1) << l);
    for (int y = y0; y < y1; y++) {
      TileMem& m = f.t[(y >> 5) * f.tw + i];
      uint16_t& u = m.used[y & 31];
      if ((u & k) != k)
        u |= k, m.fresh = false;
    }
  }
}
static int markPart = -1, markX, markY;
// Which blocks (8 x 4 points) of a letter or other piece of a picture show anything, a word for each row of them;
// worked out once
struct Shape {
  int part;
  short u, v, w, h;
  uint32_t* k;
};
static const uint32_t* shapeOf(int part, int u, int v, int w, int h) {
  static Shape* all;
  static int n;
  if (!all && !(all = (Shape*)calloc(1024, sizeof(Shape))))
    return nullptr;
  int at = (part * 37 + u * 5 + v * 131) & 1023;
  for (; all[at].k; at = (at + 1) & 1023) {
    const Shape& s = all[at];
    if (s.part == part && s.u == u && s.v == v && s.w == w && s.h == h)
      return s.k;
  }
  const Part& p = parts[part];
  if (n >= 900 || w > 256 || h > 256 || u < 0 || v < 0 || u + w > p.w || v + h > p.h)
    return nullptr;
  const Sheet& s = sheets[p.sheet];
  if (!art[p.sheet].px)
    unpackSheet(p.sheet);
  art[p.sheet].last = frames;
  const uint8_t* px = art[p.sheet].px;
  uint32_t* r = px ? (uint32_t*)calloc((h + 3) / 4, 4) : nullptr;
  if (!r)
    return nullptr;
  uint8_t shows[256];
  const uint32_t* pal = (const uint32_t*)(tex + pals[p.pal]);
  for (int i = 0, n = s.fmt ? 256 : 16; i < n; i++)
    shows[i] = pal[i] >> 24 != 0;
  const int line = s.fmt ? s.w : s.w / 2;
  for (int y = 0; y < h; y++) {
    const int W = p.v + v + y;
    const uint8_t* row = px + W / 8 * (line / 16) * 128 + W % 8 * 16;
    uint32_t& m = r[y >> 2];
    for (int x = 0; x < w; x++) {
      if (m >> (x >> 3) & 1) {
        x |= 7;
        continue;
      }
      const int U = p.u + u + x, b = s.fmt ? U : U >> 1;
      int c = row[(b >> 4) * 128 + (b & 15)];
      if (!s.fmt)
        c = U & 1 ? c >> 4 : c & 15;
      if (shows[c])
        m |= 1u << (x >> 3);
    }
  }
  all[at] = {part, (short)u, (short)v, (short)w, (short)h, r};
  n++;
  return r;
}
static __attribute__((noinline)) bool
markShape(Surf& f, const V& a, const V& c) { // an upright piece of a picture: only where the picture has something
  const float w = c.u - a.u, h = c.v - a.v;
  const int gw = (int)w, gh = (int)h, gu = (int)a.u - markX, gv = (int)a.v - markY;
  if (a.x < 0 || a.y < 0 || c.x > f.w || c.y > f.h || gw != w || gh != h || gu + markX != a.u || gv + markY != a.v)
    return false;
  const uint32_t* k = shapeOf(markPart, gu, gv, gw, gh);
  if (!k)
    return false;
  if (c.x - a.x == w && c.y - a.y == h &&
      gw <= 128) { // at its own size, nearly every letter: rows of blocks, shifted into place
    const int X = (int)a.x, Y = (int)a.y, last = (int)f.t.size();
    const bool wide = (X & 7) || X != a.x;
    const int more = Y != a.y ? 4 : 3;
    TileMem* t0 = &f.t[X >> 7];
    const bool two = (X >> 7) + 1 < f.tw;
    for (int r = 0, y = Y; r * 4 < gh; r++, y += 4)
      if (uint32_t m = k[r]) {
        if (wide)
          m |= m << 1;
        m <<= X >> 3 & 15;
        const uint16_t lo = (uint16_t)m, hi = (uint16_t)(m >> 16);
        for (int q = y >> 2; q <= (y + more) >> 2; q++) {
          TileMem* t = t0 + (q >> 5) * f.tw;
          if (t - &f.t[0] >= last)
            break;
          uint16_t& u = t->used[q & 31];
          if (lo & ~u)
            u |= lo, t->fresh = false;
          if (hi && two) {
            uint16_t& u2 = t[1].used[q & 31];
            if (hi & ~u2)
              u2 |= hi, t[1].fresh = false;
          }
        }
      }
    return true;
  }
  const int sx = (int)((c.x - a.x) / w * 4096 + .5f), sy = (int)((c.y - a.y) / h * 4096 + .5f), x0 = (int)(a.x * 4096),
            y0 = (int)(a.y * 4096), u0 = 0, v0 = 0, u1 = gw, v1 = gh; // in 4096ths of a point, a few of them to spare
  for (int r = v0 >> 2; r * 4 < v1; r++)
    if (uint32_t m = k[r]) {
      const int t = (y0 + (std::max(r * 4, v0) - v0) * sy - 128) >> 12,
                b = (y0 + (std::min(r * 4 + 4, v1) - v0) * sy + 4223) >> 12;
      while (m) {
        const int l = __builtin_ctz(m);
        const uint32_t q = ~(m >> l);
        const int n = q ? __builtin_ctz(q) : 32;
        m = l + n >= 32 ? 0 : m & ~0u << (l + n);
        const int L = std::max(l * 8, u0), R_ = std::min((l + n) * 8, u1);
        if (R_ > L)
          mark(f, (x0 + (L - u0) * sx - 128) >> 12, t, (x0 + (R_ - u0) * sx + 4223) >> 12, b);
      }
    }
  return true;
}
static void emit(const State& s, const V& a, const V& b, const V& c, const V& d, float du,
                 float dv) { // du,dv: texture position minus picture position
  if (nq >= MAXQ) {
    gs.dropped++;
    return;
  }
  if (tgt == &screen && !(s == cur)) {
    flush();
    cur = s;
  }
  Vert* v = vbuf[buf] + nq * 4;
  const V* p[4] = {&a, &b, &c, &d};
  Px k0 = 0;
  for (int i = 0; i < 4; i++) {
    const V& q = *p[i];
    Px k = k0;
    if (!i || q.r != a.r || q.g != a.g || q.b != a.b || q.a != a.a) {
      k = colour(q);
      if (s.fog)
        k = (k & 0xff000000u) | s.fc;
      if (!i)
        k0 = k;
    }
    v[i].c = k;
    v[i].x = q.x;
    v[i].y = q.y;
    v[i].z = 0;
    if (s.kind) {
      v[i].u = (uint16_t)((q.u + du) * 32 + .5f);
      v[i].v = (uint16_t)((q.v + dv) * 32 + .5f);
    }
  }
  if (tgt != &screen) {
    Surf& f = *(Surf*)tgt;
    auto& stamps = f.stamps;
    f.now |= s.kind >= 2;
    Stamp t;
    t.s = s;
    t.v = nq;
    t.n = 1;
    float x0 = std::min({a.x, b.x, c.x, d.x}), x1 = std::max({a.x, b.x, c.x, d.x}), y0 = std::min({a.y, b.y, c.y, d.y}),
          y1 = std::max({a.y, b.y, c.y, d.y});
    t.x0 = (short)std::max(0.0f, x0 - 1);
    t.y0 = (short)std::max(0.0f, y0 - 1);
    t.x1 = (short)std::min((float)tgt->w, x1 + 2);
    t.y1 = (short)std::min((float)tgt->h, y1 + 2);
    t.zero = s.blend == 3 && a.a > .5f;
    t.al = f.full && !s.blend && a.a < 1 && a.a == b.a && a.a == c.a && a.a == d.a ? byte(a.a * 255) : 255;
    t.c = v[0].c;
    t.all = !s.kind && a.y == b.y && d.y == c.y && a.x == d.x && b.x == c.x;
    if (t.x1 > t.x0 && t.y1 > t.y0) {
      if (!(markPart >= 0 && s.kind == 1 && s.blend < 3 && a.y == b.y && c.y == d.y && a.x == d.x && b.x == c.x &&
            a.x < b.x && a.y < d.y && markShape(f, a, c)))
        mark(f, t.x0, t.y0, t.x1, t.y1);
      f.ready = false;
      f.shape = -1;
      if (stamps.empty() && !f.exact)
        waiting.push_back(&f);
      bool joined = false;
      if (!stamps.empty()) { // same look and close by: one command for both
        Stamp& l = stamps.back();
        if (l.v + l.n == nq && l.s == s && l.zero == t.zero && l.al == t.al &&
            (l.al == 255 || (l.c == t.c && !t.all && !l.all))) {
          short X0 = std::min(l.x0, t.x0), Y0 = std::min(l.y0, t.y0), X1 = std::max(l.x1, t.x1),
                Y1 = std::max(l.y1, t.y1);
          if (X1 - X0 <= TS && Y1 - Y0 <= TS) {
            l.x0 = X0;
            l.y0 = Y0;
            l.x1 = X1;
            l.y1 = Y1;
            l.n++;
            joined = true;
          }
        }
      }
      if (!joined)
        stamps.push_back(t);
    }
    first = nq + 1;
  }
  nq++;
  gs.quads++;
}
static V mix(const V& a, const V& b, float t) {
  auto m = [t](float p, float q) {
    return p + (q - p) * t;
  };
  return {m(a.x, b.x), m(a.y, b.y), m(a.u, b.u), m(a.v, b.v), m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}
static inline void mixAt(V& k, const V& a, const V& b, const V& c, const V& d, float p, float q) {
  auto m = [](float s, float e, float t) {
    return s + (e - s) * t;
  };
  k.x = m(m(a.x, b.x, p), m(d.x, c.x, p), q);
  k.y = m(m(a.y, b.y, p), m(d.y, c.y, p), q);
} // x and y of mix(mix(a, b, p), mix(d, c, p), q)
static int cut(V* p, int n, float V::* f, float at, float dir) { // keep the side where (value - at) * dir >= 0
  V o[16];
  int m = 0;
  for (int i = 0; i < n; i++) {
    const V &a = p[i], &b = p[(i + 1) % n];
    float da = (a.*f - at) * dir, db = (b.*f - at) * dir;
    if (da >= 0)
      o[m++] = a;
    if ((da >= 0) != (db >= 0))
      o[m++] = mix(a, b, da / (da - db));
  }
  std::copy(o, o + m, p);
  return m;
}
static void fan(const State& s, const V* p, int n, float du, float dv) {
  for (int i = 1; i + 1 < n; i += 2)
    emit(s, p[0], p[i], p[i + 1], p[std::min(i + 2, n - 1)], du, dv);
}
static bool far_(const V& v) {
  return std::fabs(v.x) > 1500 || std::fabs(v.y) > 1500;
}
static void poly(const State& s, V* p, int n, float du,
                 float dv) { // the GE drops triangles that reach too far out, so trim those first
  bool far = false;
  for (int i = 0; i < n; i++)
    far |= far_(p[i]);
  if (far && tgt == &screen) {
    n = cut(p, n, &V::x, -300, 1);
    n = cut(p, n, &V::x, 800, -1);
    n = cut(p, n, &V::y, -300, 1);
    n = cut(p, n, &V::y, 600, -1);
  }
  if (n >= 3)
    fan(s, p, n, du, dv);
}
static bool sane(const V& v) {
  return std::fabs(v.x) + std::fabs(v.y) < 1e6f;
}
static State stateFor(int kind, const void* p, int pal) {
  State s;
  s.kind = kind;
  s.p = p;
  s.pal = pal;
  s.blend = blend;
  s.fog = fog;
  s.fc = fogC & 0xffffff;
  return s;
}
static bool offClip(const V& a, const V& b, const V& c, const V& d) {
  auto o = [](float p, float q, float r, float s, float lo, float hi) {
    return (p < lo && q < lo && r < lo && s < lo) || (p >= hi && q >= hi && r >= hi && s >= hi);
  };
  return o(a.x, b.x, c.x, d.x, cx0, cx1) || o(a.y, b.y, c.y, d.y, cy0, cy1);
}
static void commit(Surf* f);
static void look(Surf* f) {
  if (f->stamps.empty() || f->exact)
    return;
  if (tgt == &screen)
    flush();
  commit(f);
  if (tgt == &screen)
    first = nq;
  cur = State();
} // about to be shown: do its waiting work first
static bool bare; // set: only the tiles of a surface nothing was drawn on since it was cleared; the corners then have
                  // its clear colour mixed in
static V tinted(V k, Px c) {
  k.r *= (c & 255) / 255.0f;
  k.g *= (c >> 8 & 255) / 255.0f;
  k.b *= (c >> 16 & 255) / 255.0f;
  k.a *= (c >> 24) / 255.0f;
  return k;
}
void beTri(const V& a, const V& b, const V& c, const Tex& t) {
  if ((!paintScreen && tgt == &screen) || !(sane(a) && sane(b) && sane(c)))
    return;
  auto piece = [&](const State& s, float u0, float v0, float u1, float v1, float du, float dv) {
    V p[16] = {a, b, c};
    int n = 3;
    if (s.kind || t.p) {
      n = cut(p, n, &V::u, u0, 1);
      n = cut(p, n, &V::u, u1, -1);
      n = cut(p, n, &V::v, v0, 1);
      n = cut(p, n, &V::v, v1, -1);
    }
    if (n >= 3)
      poly(s, p, n, du, dv);
  };
  if (t.kind == 2)
    look((Surf*)t.p);
  if (!t.p) {
    V p[16] = {a, b, c};
    poly(stateFor(0, nullptr, 0), p, 3, 0, 0);
    return;
  }
  if (t.kind == 1) {
    const Pic& k = *(const Pic*)t.p;
    for (int i = 0; i < k.n; i++) {
      const Part& q = parts[k.first + i];
      piece(stateFor(1, &sheets[q.sheet], q.pal), q.x, q.y, q.x + q.w, q.y + q.h, (float)q.u - q.x, (float)q.v - q.y);
    }
  } else if (t.kind == 3)
    piece(stateFor(3, t.p, 0), 0, 0, t.w, t.h, 0, 0);
  else {
    const Surf& f = *(const Surf*)t.p;
    bool more = false;
    for (int j = 0; j < f.th; j++)
      for (int i = 0; i < f.tw; i++) {
        auto& m = f.t[j * f.tw + i];
        if (m.live == bare) {
          more |= !m.live;
          continue;
        }
        if (m.live)
          piece(stateFor(f.full ? 4 : 2, m.px, 0), i * TS, j * TS, i * TS + TS, j * TS + TS, -i * TS, -j * TS);
        else
          piece(stateFor(0, nullptr, 0), i * TS, j * TS, i * TS + TS, j * TS + TS, 0, 0);
      }
    if (more && f.clear >> 24) {
      bare = true;
      beTri(tinted(a, f.clear), tinted(b, f.clear), tinted(c, f.clear), t);
      bare = false;
    }
  }
}
struct Rows {
  short a, b;
}; // which rows of a 32 wide column show anything
static const Rows* rowsOf(int part) { // worked out once per picture: the empty parts of a wide one need no drawing
  static std::unordered_map<int, std::vector<Rows>> known;
  auto f = known.find(part);
  if (f != known.end())
    return f->second.data();
  const Part& p = parts[part];
  const Sheet& s = sheets[p.sheet];
  int z = s.w * s.h >> (s.fmt ? 0 : 1);
  uint8_t* own_ = nullptr;
  if (!art[p.sheet].px)
    unpackSheet(p.sheet);
  art[p.sheet].last = frames;
  const uint8_t* px = art[p.sheet].px;
  if (!px) {
    px = own_ = (uint8_t*)malloc(z);
    if (!px)
      return nullptr;
    if (!unpackRaw(tex + s.at, s.packed, own_, z))
      gs.artMiss++;
  }
  const uint32_t* pal = (const uint32_t*)(tex + pals[p.pal]);
  int line = s.fmt ? s.w : s.w / 2;
  auto shows = [&](int x, int y) {
    int bx = s.fmt ? x : x / 2;
    int v = px[(y / 8 * (line / 16) + bx / 16) * 128 + y % 8 * 16 + bx % 16];
    if (!s.fmt)
      v = x & 1 ? v >> 4 : v & 15;
    return pal[v] >> 24 != 0;
  };
  std::vector<Rows> r((p.w + 31) / 32);
  for (int c = 0; c < (int)r.size(); c++) {
    int lo = p.h, hi = 0;
    for (int y = 0; y < p.h; y++)
      for (int x = c * 32; x < std::min(c * 32 + 32, (int)p.w); x++)
        if (shows(p.u + x, p.v + y)) {
          lo = std::min(lo, y);
          hi = y + 1;
          break;
        }
    r[c] = hi ? Rows{(short)std::max(0, lo - 1), (short)std::min((int)p.h, hi + 1)} : Rows{0, 0};
  }
  free(own_);
  return (known[part] = std::move(r)).data();
}
static void exact(Surf& f, const V& a, const V& b, const V& d);
static bool wholeSurface(Surf& f, const V& a, const V& b, const V& d);
void beQuad(const V& a, const V& b, const V& c, const V& d,
            const Tex& t) { // corners in order: (u0,v0) (u1,v0) (u1,v1) (u0,v1)
  if (t.kind == 3 && (!t.p || !((const Own*)t.p)->px))
    return; // lost in sleep
  if ((!paintScreen && tgt == &screen) || !(sane(a) && sane(b) && sane(c) && sane(d)))
    return;
  auto whole = [&](const State& s, float du, float dv) {
    if (far_(a) || far_(b) || far_(c) || far_(d)) {
      V p[16] = {a, b, c, d};
      poly(s, p, 4, du, dv);
    } else
      emit(s, a, b, c, d, du, dv);
  };
  if (!t.p) {
    whole(stateFor(0, nullptr, 0), 0, 0);
    return;
  }
  if (t.kind == 3) {
    whole(stateFor(3, t.p, 0), 0, 0);
    return;
  }
  float u0 = a.u, u1 = b.u, v0 = a.v, v1 = d.v;
  auto same = [&](const V& k) {
    return k.r == a.r && k.g == a.g && k.b == a.b && k.a == a.a;
  };
  const bool flat = same(b) && same(c) && same(d);
  auto piece = [&](const State& s, float l, float tp, float r, float bt, float du,
                   float dv) { // the part of the quad that shows picture area l,tp..r,bt
    float L = std::max(l, u0), R_ = std::min(r, u1), P = std::max(tp, v0), B = std::min(bt, v1);
    if (R_ <= L || B <= P)
      return;
    if (L == u0 && R_ == u1 && P == v0 && B == v1) {
      whole(s, du, dv);
      return;
    }
    float iu = 1 / (u1 - u0), iv = 1 / (v1 - v0);
    auto at = [&](float u, float v) {
      float p = (u - u0) * iu, q = (v - v0) * iv;
      if (flat) {
        V k = a;
        mixAt(k, a, b, c, d, p, q);
        k.u = u;
        k.v = v;
        return k;
      }
      V k = mix(mix(a, b, p), mix(d, c, p), q);
      k.u = u;
      k.v = v;
      return k;
    };
    V e = at(L, P), f = at(R_, P), g = at(R_, B), h = at(L, B);
    if (offClip(e, f, g, h))
      return;
    if (far_(e) || far_(f) || far_(g) || far_(h)) {
      V p[16] = {e, f, g, h};
      poly(s, p, 4, du, dv);
    } else
      emit(s, e, f, g, h, du, dv);
  };
  if (t.kind == 1) {
    const Pic& k = *(const Pic*)t.p;
    for (int i = 0; i < k.n; i++) {
      const Part& q = parts[k.first + i];
      State s = stateFor(1, &sheets[q.sheet], q.pal);
      markPart = tgt == &screen ? -1 : k.first + i;
      markX = k.n == 1 ? 0 : q.x;
      markY = k.n == 1 ? 0 : q.y;
      if (k.n == 1 && b.u - a.u > 64) {
        auto* in = blend == 0 ? rowsOf(k.first + i) : nullptr;
        for (int c = (int)a.u / 32; c * 32 < b.u; c++) {
          if (in && in[c].b <= in[c].a)
            continue;
          piece(s, c * 32, in ? std::max(v0, (float)in[c].a) : v0, c * 32 + 32, in ? std::min(v1, (float)in[c].b) : v1,
                q.u, q.v);
        }
      } else if (k.n == 1)
        whole(s, q.u, q.v);
      else
        piece(s, q.x, q.y, q.x + q.w, q.y + q.h, (float)q.u - q.x, (float)q.v - q.y);
    }
    markPart = -1;
    return;
  }
  if (((Surf*)t.p)->exact && tgt == &screen) {
    exact(*(Surf*)t.p, a, b, d);
    return;
  }
  look((Surf*)t.p);
  Surf& f = *(Surf*)t.p;
  bool more = false;
  if (!bare && flat && !fog && tgt == &screen && u0 == 0 && v0 == 0 && u1 == f.w && v1 == f.h && !far_(a) && !far_(b) &&
      !far_(c) && !far_(d) && wholeSurface(f, a, b, d))
    return;
  for (int j = 0; j < f.th; j++)
    for (int i = 0; i < f.tw; i++) {
      auto& m = f.t[j * f.tw + i];
      int X = i * TS, Y = j * TS;
      if (m.live == bare) {
        more |= !m.live;
        continue;
      }
      if (!m.live) {
        piece(stateFor(0, nullptr, 0), X, Y, std::min(X + TS, f.w), std::min(Y + TS, f.h), 0, 0);
        continue;
      }
      if (rectsOf(m).empty())
        continue;
      State s = stateFor(f.full ? 4 : 2, m.px, 0);
      if (a.y != b.y || a.x != d.x) {
        piece(s, X, Y, std::min(X + TS, f.w), std::min(Y + TS, f.h), -X, -Y);
        continue;
      }
      for (uint32_t k : m.rects) {
        int x = X + (k & 255), y = Y + (k >> 8 & 255);
        piece(s, x, y, std::min(x + (int)(k >> 16 & 255), f.w), std::min(y + (int)(k >> 24), f.h), -X, -Y);
      }
    }
  if (more && f.clear >> 24) {
    bare = true;
    beQuad(tinted(a, f.clear), tinted(b, f.clear), tinted(c, f.clear), tinted(d, f.clear), t);
    bare = false;
  }
}
// A whole surface in one colour, as text layers are shown: five times with small shifts, four of them for the black
// edge. The corners are written once per picture, in the surface's own places; the GE moves them and has the colour as
// a setting
struct Bare {
  uint16_t u, v;
  float x, y, z;
};
enum { VB = GU_TEXTURE_16BIT | GU_VERTEX_32BITF | GU_INDEX_16BIT | GU_TRANSFORM_3D };
// The rectangles of a surface that hold anything, for a tilted copy. Where a corner of one lies on the edge of another,
// that one gets a corner there too: else the rounding of the corners leaves fine gaps between them, or draws points
// twice
struct Cell {
  short x0, y0, x1, y1, tile;
};
static std::vector<Cell> cells;
static uint32_t corners[257][4]; // a bit for every place, 8 points apart, in rows 4 points apart
static bool
cellsOf(Surf& f, int l, int tp, int r, int b, int wide,
        int high) { // inside l,tp..r,b and cut every `wide` points and every `high` from tp, rounded down to 4
  cells.clear();
  if (f.w > 1016 || f.h > 1024)
    return false;
  memset(corners, 0, ((f.h + 3) / 4 + 1) * sizeof corners[0]);
  for (int j = 0; j < f.th; j++)
    for (int i = 0; i < f.tw; i++) {
      auto& m = f.t[j * f.tw + i];
      if (!m.live && !f.exact)
        continue;
      for (uint32_t k : rectsOf(m)) {
        const int X0 = std::max<int>(l, i * TS + (k & 255)), Y0 = std::max<int>(tp, j * TS + (k >> 8 & 255)),
                  X1 = std::min<int>(r, i * TS + (k & 255) + (k >> 16 & 255)),
                  Y1 = std::min<int>(b, j * TS + (k >> 8 & 255) + (k >> 24));
        for (int y = Y0, e; y < Y1; y = e) {
          e = std::min(Y1, (tp & ~3) + ((y - (tp & ~3)) / high + 1) * high);
          for (int x = X0, q; x < X1; x = q) {
            q = std::min(X1, (x / wide + 1) * wide);
            cells.push_back({(short)x, (short)y, (short)q, (short)e, (short)(j * f.tw + i)});
            for (int X : {x, q})
              for (int Y : {y, e})
                if (!(X & 7) && !(Y & 3))
                  corners[Y >> 2][X >> 8] |= 1u << (X >> 3 & 31);
          }
        }
      }
    }
  return true;
}
template <class F>
static int around(const Cell& c, F put) { // hands out the corners of quads that fill the cell, returns how many quads
  short p[600][2];
  int n = 0;
  auto is = [](int x, int y) {
    return corners[y >> 2][x >> 8] >> (x >> 3 & 31) & 1;
  };
  auto add = [&](int x, int y) {
    p[n][0] = (short)x;
    p[n++][1] = (short)y;
  };
  add(c.x0, c.y0);
  if (!(c.y0 & 3))
    for (int x = (c.x0 & ~7) + 8; x < c.x1; x += 8)
      if (is(x, c.y0))
        add(x, c.y0);
  add(c.x1, c.y0);
  if (!(c.x1 & 7))
    for (int y = (c.y0 & ~3) + 4; y < c.y1; y += 4)
      if (is(c.x1, y))
        add(c.x1, y);
  add(c.x1, c.y1);
  if (!(c.y1 & 3))
    for (int x = (c.x1 - 1) & ~7; x > c.x0; x -= 8)
      if (is(x, c.y1))
        add(x, c.y1);
  add(c.x0, c.y1);
  if (!(c.x0 & 7))
    for (int y = (c.y1 - 1) & ~3; y > c.y0; y -= 4)
      if (is(c.x0, y))
        add(c.x0, y);
  if (n == 4) {
    for (auto& q : p) {
      if (!n--)
        break;
      put(q[0], q[1]);
    }
    return 1;
  }
  const int mx = (c.x0 + c.x1) / 2, my = (c.y0 + c.y1) / 2;
  int k = 0;
  for (int i = 0; i < n; i += 2, k++) {
    put(mx, my);
    put(p[i][0], p[i][1]);
    put(p[(i + 1) % n][0], p[(i + 1) % n][1]);
    const int e = i + 2 <= n ? (i + 2) % n : 0;
    put(p[e][0], p[e][1]);
  }
  return k; // round its middle
}
static bool wholeSurface(Surf& f, const V& a, const V& b, const V& d) {
  flush();
  if (f.shape != frames) {
    for (auto& m : f.t)
      if (!m.live && f.clear >> 24)
        return false;
    f.runs.clear();
    if (!cellsOf(f, 0, 0, f.w, f.h, TS, 4096))
      return false;
    Bare *v0 = (Bare*)(vbuf[buf] + nq * 4), *v = v0, *end = (Bare*)(vbuf[buf] + MAXQ * 4);
    int tile = -1;
    for (auto& c : cells) {
      enum { AROUND_Q = 280 };
      if (v + AROUND_Q * 4 > end) {
        f.runs.clear();
        return false;
      }
      if (c.tile != tile || f.runs.back().second.second > IBQ - AROUND_Q) {
        tile = c.tile;
        f.runs.push_back({&f.t[tile], {v, 0}});
      }
      const int X = tile % f.tw * TS, Y = tile / f.tw * TS;
      f.runs.back().second.second += around(c, [&](int x, int y) {
        *v++ = {(uint16_t)((x - X) * 32), (uint16_t)((y - Y) * 32), (float)x, (float)y, 0};
      });
    }
    nq += (int)(((char*)v - (char*)v0 + 4 * sizeof(Vert) - 1) / (4 * sizeof(Vert)));
    first = nq;
    f.shape = frames;
  }
  if (f.runs.empty())
    return true;
  if (listNear())
    spill();
  clip();
  const float k[6] = {(b.x - a.x) / f.w, (d.x - a.x) / f.h, a.x, (b.y - a.y) / f.w, (d.y - a.y) / f.h, a.y};
  ScePspFMatrix4 w;
  memset(&w, 0, sizeof w);
  w.x.x = k[0];
  w.y.x = k[1];
  w.w.x = k[2];
  w.x.y = k[3];
  w.y.y = k[4];
  w.w.y = k[5];
  w.z.z = 1;
  w.w.w = 1;
  sceGuSetMatrix(GU_MODEL, &w);
  sceGuColor(colour(a));
  for (auto& r : f.runs) {
    apply(stateFor(f.full ? 4 : 2, r.first->px, 0));
    gcQuads((const Bare*)r.second.first, r.second.second, k);
    sceGuDrawArray(GU_TRIANGLES, VB, r.second.second * 6, ib, r.second.first);
    gs.batches++;
    gs.quads += r.second.second;
  }
  static ScePspFMatrix4 id = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  sceGuSetMatrix(GU_MODEL, &id);
  return true;
}
__attribute__((noinline, section(".text.zz_same"))) void beSame(const Tex& t, const float* xy, const Px* c, int n) {
  if (!paintScreen || !n)
    return;
  const Pic& k = *(const Pic*)t.p;
  const Part& q = parts[k.first];
  const uint16_t U[2] = {(uint16_t)(q.u * 32), (uint16_t)((q.u + t.w) * 32)},
                 W[2] = {(uint16_t)(q.v * 32), (uint16_t)((q.v + t.h) * 32)};
  if (k.n != 1 || t.w > 64 || tgt != &screen) {
    for (; n--; xy += 8, c++) {
      V v[4];
      for (int i = 0; i < 4; i++)
        v[i] = {xy[i * 2],         xy[i * 2 + 1],          i == 1 || i == 2 ? (float)t.w : 0, i > 1 ? (float)t.h : 0,
                (float)(*c & 255), (float)(*c >> 8 & 255), (float)(*c >> 16 & 255),           1};
      beQuad(v[0], v[1], v[2], v[3], t);
    }
    return;
  }
  if (nq + n > MAXQ) {
    gs.dropped += nq + n - MAXQ;
    n = MAXQ - nq;
  }
  State s = stateFor(1, &sheets[q.sheet], q.pal);
  if (!(s == cur)) {
    flush();
    cur = s;
  }
  Vert* v = vbuf[buf] + nq * 4;
  nq += n;
  for (; n--; xy += 8, c++, v += 4)
    for (int i = 0; i < 4; i++)
      v[i] = {U[i == 1 || i == 2], W[i > 1], *c | 0xff000000u, xy[i * 2], xy[i * 2 + 1], 0};
}
Tex bePicture(int pix, int w, int h) {
  Tex t;
  t.w = w;
  t.h = h;
  if (pix < 0) {
    t.p = own[-2 - pix];
    t.kind = 3;
  } else {
    t.p = &pics[pix];
    t.kind = 1;
  }
  return t;
}
Tex beSurface(Target* s) {
  Tex t;
  t.w = s->w;
  t.h = s->h;
  t.p = (Surf*)s;
  t.kind = 2;
  return t;
}
// ---- tile layers: vertices in room coordinates, cut into 128 px chunks; the GE moves and turns them
struct Run {
  State s;
  int first, n;
};
struct Chunk {
  int l, t, r, b;
  std::vector<Run> runs;
};
struct Mesh {
  Vert* v;
  std::vector<Chunk> c;
};
Mesh* beMesh(const std::vector<const Tile*>& in) {
  struct Q {
    State s;
    short x, y, w, h, u, v;
    int c, g; /* its chunk, its group there */
  };
  std::vector<Q> all;
  all.reserve(in.size() + in.size() / 4 + 16);
  int mx = 0, my = 0, ox = 1 << 20, oy = 1 << 20;
  for (auto* t : in) { // tiles -> pieces of one sheet and palette
    const Pic& k = pics[images[t->bg].pix];
    for (int i = 0; i < k.n; i++) {
      const Part& p = parts[k.first + i];
      int l = std::max<int>(t->u, p.x), r = std::min<int>(t->u + t->w, p.x + p.w), a = std::max<int>(t->v, p.y),
          b = std::min<int>(t->v + t->h, p.y + p.h);
      if (r <= l || b <= a)
        continue;
      Q q;
      q.s.kind = 1;
      q.s.p = &sheets[p.sheet];
      q.s.pal = p.pal;
      q.x = (short)(t->x + l - t->u);
      q.y = (short)(t->y + a - t->v);
      q.w = (short)(r - l);
      q.h = (short)(b - a);
      q.u = (short)(l - p.x + p.u);
      q.v = (short)(a - p.y + p.v);
      all.push_back(q);
      ox = std::min<int>(ox, q.x);
      oy = std::min<int>(oy, q.y);
      mx = std::max<int>(mx, q.x + q.w);
      my = std::max<int>(my, q.y + q.h);
    }
  }
  if (all.empty())
    return nullptr;
  int gw = (mx - ox + 15) / 16, gh = (my - oy + 15) / 16;
  auto cells = [&](const Q& q, auto f) {
    for (int y = (q.y - oy) / 16; y <= (q.y + q.h - 1 - oy) / 16; y++)
      for (int x = (q.x - ox) / 16; x <= (q.x + q.w - 1 - ox) / 16; x++)
        f(y * gw + x);
  };
  int cw = (mx - ox + 127) / 128;
  std::vector<int> seen(gw * gh, -1);
  bool split = true;
  auto chunkOf = [&](const Q& q) {
    return split ? (q.y - oy) / 128 * cw + (q.x - ox) / 128 : 0;
  };
  for (auto& q : all) {
    int c = q.c = chunkOf(q);
    cells(q, [&](int k) {
      if (seen[k] > c)
        split = false;
      seen[k] = std::max(seen[k], c);
    });
  } // overlapping tiles must keep their order: then no chunks
  int nc = split ? cw * ((my - oy + 127) / 128) : 1;
  std::vector<int> from(nc + 1), to;
  for (auto& q : all) {
    if (!split)
      q.c = 0;
    from[q.c + 1]++;
  }
  for (int k = 0; k < nc; k++)
    from[k + 1] += from[k];
  std::vector<Q*> by(all.size());
  to = from;
  for (auto& q : all)
    by[to[q.c]++] = &q; // by chunk, in their order; lists of lists took 6 ms more
  Mesh* m = new Mesh;
  m->v = (Vert*)memalign(64, all.size() * 4 * sizeof(Vert));
  if (!m->v) {
    delete m;
    return nullptr;
  }
  int nv = 0;
  std::fill(seen.begin(), seen.end(), -1);
  std::vector<State> st;
  std::vector<int> num, place;
  for (int k = 0; k < nc; k++)
    if (int n = from[k + 1] - from[k]) {
      Chunk c = {1 << 20, 1 << 20, -(1 << 20), -(1 << 20), {}};
      Q** l = &by[from[k]];
      st.clear();
      num.clear();
      for (int i = 0; i < n; i++) { // join the earliest group of the same look that is not under something drawn later
        Q* q = l[i];
        int low = 0;
        cells(*q, [&](int k) {
          low = std::max(low, seen[k]);
        });
        size_t g = low;
        while (g < st.size() && !(st[g] == q->s))
          g++;
        if (g == st.size()) {
          st.push_back(q->s);
          num.push_back(0);
        }
        q->g = (int)g;
        num[g]++;
        cells(*q, [&](int k) {
          seen[k] = (int)g;
        });
        c.l = std::min<int>(c.l, q->x);
        c.t = std::min<int>(c.t, q->y);
        c.r = std::max<int>(c.r, q->x + q->w);
        c.b = std::max<int>(c.b, q->y + q->h);
      }
      c.runs.reserve(st.size());
      place.clear();
      for (size_t g = 0; g < st.size(); g++) {
        c.runs.push_back({st[g], nv, num[g]});
        place.push_back(nv);
        nv += num[g] * 4;
      }
      for (int i = 0; i < n; i++) {
        Q* q = l[i];
        cells(*q, [&](int k) {
          seen[k] = -1;
        });
        Vert* v = m->v + place[q->g];
        place[q->g] += 4;
        for (int i = 0; i < 4; i++) {
          int X = i == 1 || i == 2, Y = i > 1;
          v[i] = {(uint16_t)((q->u + X * q->w) * 32), (uint16_t)((q->v + Y * q->h) * 32), 0xffffffffu,
                  (float)(q->x + X * q->w),           (float)(q->y + Y * q->h),           0};
        }
      }
      m->c.push_back(std::move(c));
    }
  return m;
}
void beMeshFree(Mesh* m) {
  if (m) {
    later(m->v, -1);
    delete m;
  }
}
void beMeshDraw(Mesh* m, const float* k, float lx, float ly, float hx, float hy) {
  if (!paintScreen || tgt != &screen)
    return;
  flush();
  if (listNear())
    spill();
  clip();
  ScePspFMatrix4 w;
  memset(&w, 0, sizeof w);
  w.x.x = k[0];
  w.y.x = k[1];
  w.w.x = k[2];
  w.x.y = k[3];
  w.y.y = k[4];
  w.w.y = k[5];
  w.z.z = 1;
  w.w.w = 1;
  sceGuSetMatrix(GU_MODEL, &w);
  for (auto& c : m->c)
    if (c.l <= hx && c.r >= lx && c.t <= hy && c.b >= ly)
      for (auto& r : c.runs) {
        if (listNear() || noRoom(r.s)) {
          spill();
          clip();
          sceGuSetMatrix(GU_MODEL, &w);
        }
        State s = r.s;
        s.blend = blend;
        s.fog = fog;
        s.fc = fogC & 0xffffff;
        apply(s);
        gcQuads(m->v + r.first, r.n, k);
        for (int a = 0; a < r.n; a += IBQ)
          sceGuDrawArray(GU_TRIANGLES, VT, std::min((int)IBQ, r.n - a) * 6, ib, m->v + r.first + a * 4);
        gs.batches++;
        gs.tileQuads += r.n;
      }
  static ScePspFMatrix4 id = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
  sceGuSetMatrix(GU_MODEL, &id);
}
Mesh* beQuads(const std::vector<Quad>& in) {
  std::vector<Vert> v;
  std::vector<Run> runs;
  float l = 1e9f, t = 1e9f, r = -1e9f, b = -1e9f;
  for (auto& q : in) {
    if (q.t.kind != 1)
      return nullptr;
    const Pic& k = *(const Pic*)q.t.p;
    float u0 = q.v[0].u, u1 = q.v[1].u, v0 = q.v[0].v, v1 = q.v[3].v;
    if (u1 <= u0 || v1 <= v0)
      continue;
    for (int i = 0; i < k.n; i++) {
      const Part& p = parts[k.first + i];
      float L = std::max((float)p.x, u0), R_ = std::min((float)p.x + p.w, u1), P = std::max((float)p.y, v0),
            B = std::min((float)p.y + p.h, v1);
      if (R_ <= L || B <= P)
        continue;
      State s;
      s.kind = 1;
      s.p = &sheets[p.sheet];
      s.pal = p.pal;
      if (runs.empty() || !(runs.back().s == s))
        runs.push_back({s, (int)v.size(), 0});
      runs.back().n++;
      const float U[4] = {L, R_, R_, L}, W[4] = {P, P, B, B};
      for (int e = 0; e < 4; e++) {
        V c;
        mixAt(c, q.v[0], q.v[1], q.v[2], q.v[3], (U[e] - u0) / (u1 - u0), (W[e] - v0) / (v1 - v0));
        v.push_back({(uint16_t)((U[e] - p.x + p.u) * 32 + .5f), (uint16_t)((W[e] - p.y + p.v) * 32 + .5f),
                     colour(q.v[0]), c.x, c.y, 0});
        l = std::min(l, c.x);
        r = std::max(r, c.x);
        t = std::min(t, c.y);
        b = std::max(b, c.y);
      }
    }
  }
  Mesh* m = new Mesh;
  m->v = (Vert*)memalign(64, std::max<size_t>(1, v.size()) * sizeof(Vert));
  if (!m->v) {
    delete m;
    return nullptr;
  }
  std::copy(v.begin(), v.end(), m->v);
  if (!runs.empty())
    m->c.push_back({(int)std::floor(l), (int)std::floor(t), (int)std::ceil(r), (int)std::ceil(b), std::move(runs)});
  return m;
}
bool beTiled(const Tex& t, int fx, int fy, int w, int h, int cols, int rows, float al, const float* m) {
  if (t.kind != 1)
    return false;
  const Pic& k = *(const Pic*)t.p;
  if (k.n != 1 || t.w > 64)
    return false;
  if (!paintScreen)
    return true;
  struct Kept {
    const void* p;
    int cols, rows;
    Px c;
    Mesh* m;
    bool lines;
  };
  static std::vector<Kept> kept;
  V white = {};
  white.r = white.g = white.b = 255;
  white.a = al;
  Px c = colour(white);
  for (auto& q : kept)
    if (q.p == t.p && q.cols == cols && q.rows == rows && q.c == c && q.lines == (blend == 3)) {
      beMeshDraw(q.m, m, -1e9f, -1e9f, 1e9f, 1e9f);
      return true;
    }
  if (kept.size() > 7) {
    beMeshFree(kept[0].m);
    kept.erase(kept.begin());
  }
  const Part& p = parts[k.first];
  if (blend == 3 && al == 1 && !fog && p.w == w && p.h == h && !p.x &&
      !p.y) { // the scan lines: every row of the picture has one colour, so plain lines do, and black ones change
              // nothing here. An eighth of the time
    const Sheet& s = sheets[p.sheet];
    const uint8_t* px = pixels(s);
    const uint32_t* pal = (const uint32_t*)(tex + pals[p.pal]);
    const int line = s.fmt ? s.w : s.w / 2;
    bool one = art[p.sheet].px != nullptr;
    std::vector<Px> row(h);
    for (int y = 0; y < h && one; y++)
      for (int x = 0; x < w && one; x++) {
        const int U = p.u + x, W = p.v + y, b = s.fmt ? U : U >> 1;
        int v = px[(W / 8 * (line / 16) + b / 16) * 128 + W % 8 * 16 + b % 16];
        if (!s.fmt)
          v = U & 1 ? v >> 4 : v & 15;
        if (!x)
          row[y] = pal[v];
        one = pal[v] == row[y] && pal[v] >> 24 == 255;
      }
    if (one) {
      std::vector<Vert> v;
      for (int j = 0; j < rows; j++)
        for (int y = 0, e; y < h; y = e) {
          for (e = y + 1; e < h && row[e] == row[y]; e++) {
          }
          if (row[y] & 0xffffff)
            for (int i = 0; i < 4; i++)
              v.push_back({0, 0, row[y], (float)(fx + (i == 1 || i == 2 ? cols * w : 0)),
                           (float)(j * h + fy + (i > 1 ? e : y)), 0});
        }
      Mesh* q = new Mesh;
      q->v = (Vert*)memalign(64, std::max<size_t>(1, v.size()) * sizeof(Vert));
      if (!q->v) {
        delete q;
        return false;
      }
      std::copy(v.begin(), v.end(), q->v);
      State plainOne;
      plainOne.kind = 0;
      if (!v.empty())
        q->c.push_back({0, 0, cols * w + w, rows * h + h, {{plainOne, 0, (int)v.size() / 4}}});
      kept.push_back({t.p, cols, rows, c, q, true});
      beMeshDraw(q, m, -1e9f, -1e9f, 1e9f, 1e9f);
      return true;
    }
  }
  int n = cols * rows;
  Mesh* q = new Mesh;
  q->v = (Vert*)memalign(64, n * 4 * sizeof(Vert));
  if (!q->v) {
    delete q;
    return false;
  }
  int nv = 0;
  State s;
  s.kind = 1;
  s.p = &sheets[p.sheet];
  s.pal = p.pal;
  for (int j = 0; j < rows; j++)
    for (int i = 0; i < cols; i++)
      for (int e = 0; e < 4; e++) {
        int X = e == 1 || e == 2, Y = e > 1;
        q->v[nv++] = {(uint16_t)((p.u + X * p.w) * 32),    (uint16_t)((p.v + Y * p.h) * 32),    c,
                      (float)(i * w + fx + p.x + X * p.w), (float)(j * h + fy + p.y + Y * p.h), 0};
      }
  q->c.push_back({0, 0, cols * w + w, rows * h + h, {{s, 0, n}}});
  kept.push_back({t.p, cols, rows, c, q, blend == 3});
  beMeshDraw(q, m, -1e9f, -1e9f, 1e9f, 1e9f);
  return true;
}
// ---- surfaces
Target* beScreen() {
  return &screen;
}
Target* beCreate(int w, int h) {
  Surf* s = new Surf;
  s->w = w;
  s->h = h;
  s->full = w <= 640 && h <= 400;
  s->tw = (w + TS - 1) / TS;
  s->th = (h + TS - 1) / TS;
  s->t.resize(s->tw * s->th);
  every.push_back(s);
  return s;
}
static void forget(Surf* s) {
  if (!s->stamps.empty()) {
    s->stamps.clear();
    if (!s->exact)
      waiting.erase(std::find(waiting.begin(), waiting.end(), s));
  }
  s->now = s->ready = false;
}
int gfxGiveBack();
void beFree(Target* t) {
  Surf* s = (Surf*)t;
  forget(s);
  every.erase(std::find(every.begin(), every.end(), s));
  for (auto& m : s->t)
    later(m.px, m.mem);
  delete s;
}
void beForget(Target* t) {
  Surf* s = (Surf*)t;
  if (!s || s == &screen)
    return;
  forget(s);
  for (auto& m : s->t) {
    later(m.px, m.mem);
    m.px = nullptr;
    m.mem = SMALL;
    m.live = false;
    m.least = m.most = 0;
    m.fresh = false;
    memset(m.used, 0, sizeof m.used);
    m.rects.clear();
  }
  s->shape = -1;
  s->runs.clear();
  s->ready = false;
  s->now = false;
}
int gfxGiveBack() {
  int n = 0;
  for (int k : {0, 1}) {
    for (auto* p : freeTiles[k])
      free(p), n++;
    freeTiles[k].clear();
  }
  gs.tileMem -= n;
  return n;
} // tiles nobody uses
static void keepOwn() {
  if (inArena) {
    int n = (inArena->bw * inArena->h * 4 + 63) & ~63;
    Px* p = (Px*)memalign(64, n);
    if (p)
      memcpy(p, inArena->px, n), sceKernelDcacheWritebackRange(p, n);
    inArena->px = p;
    inArena = nullptr;
  }
} // sleep: to ordinary memory, or lost
static bool newTile(TileMem& m, bool full) {
  gs.tiles++;
  auto take = [&](int k) {
    if (freeTiles[k].empty())
      return false;
    m.px = freeTiles[k].back();
    freeTiles[k].pop_back();
    m.mem = k;
    return true;
  };
  if (full ? take(VID) || take(FULL) : take(SMALL))
    return true;
  gs.tileMem++;
  m.mem = full ? FULL : SMALL;
  size_t n = TS * TS * (full ? 4 : 2);
  m.px = (uint16_t*)memalign(64, n);
  if (!m.px && gfxGiveBack())
    m.px = (uint16_t*)memalign(64, n);
  return m.px;
}
// Exact alpha for half see-through text. The chip blends colours but not alpha: so a tile's alpha is worked out as the
// blue of a second tile (every stamp once more, white, with its alpha as colour) and then copied into the alpha bytes:
// the tile is taken for a 16 bit picture twice as wide, whose every second point holds blue and alpha; the pixel mask
// keeps the blue
static uint32_t** greyPal;
static uint8_t* partPal;
static bool roughText, helped; // roughText: no time for it in this room (gfxFrameEnd)
static uint32_t gAlpha[256] __attribute__((aligned(64))), gBlue[256] __attribute__((aligned(64)));
static bool partial(const Stamp& s) { // may it leave an alpha other than 0 or full?
  if (s.s.kind == 1) {
    if (!partPal)
      partPal = (uint8_t*)calloc(nPals, 1);
    uint8_t& k = partPal[s.s.pal];
    if (!k) {
      k = 1;
      const uint32_t* c = (const uint32_t*)(tex + pals[s.s.pal]);
      for (int i = 0, n = ((const Sheet*)s.s.p)->fmt ? 256 : 16; i < n; i++)
        if (uint32_t a = c[i] >> 24; a && a < 255)
          k = 2;
    }
    if (k == 2)
      return true;
  }
  for (int j = 0; j < s.n * 4; j++)
    if (vbuf[buf][s.v * 4 + j].c >> 24 != 255)
      return true;
  return false;
}
static bool greyStamp(const Stamp& s, bool fresh) { // the stamp's alpha as a colour
  if (nq + s.n > MAXQ) {
    gs.dropped++;
    return false;
  }
  apply(s.s);
  if (fresh && s.s.kind == 1) {
    int n = ((const Sheet*)s.s.p)->fmt ? 256 : 16;
    if (!greyPal)
      greyPal = (uint32_t**)calloc(nPals, sizeof(void*));
    uint32_t*& w = greyPal[s.s.pal];
    const uint32_t* c = (const uint32_t*)(tex + pals[s.s.pal]);
    if (!w && (w = (uint32_t*)memalign(64, n * 4)))
      for (int j = 0; j < n; j++)
        w[j] = (c[j] >> 24) * 0x01010101u;
    if (w)
      sceGuClutLoad(n / 8, w);
  }
  Vert *v = vbuf[buf] + nq * 4, *o = vbuf[buf] + s.v * 4;
  for (int j = 0; j < s.n * 4; j++) {
    v[j] = o[j];
    v[j].c = (o[j].c >> 24) * 0x01010101u;
  }
  drawRange(nq, s.n);
  nq += s.n;
  return true;
}
static void
across(int x0, int y0, int x1, int y1, int wide,
       TileMem& m) { // from the texture, point by point, where the tile holds anything; wide: points per point
  int f = nq;
  for (uint32_t k : rectsOf(m)) {
    int l = std::max<int>(x0, k & 255), r = std::min<int>(x1, (k & 255) + (k >> 16 & 255)),
        tp = std::max<int>(y0, k >> 8 & 255), bt = std::min<int>(y1, (k >> 8 & 255) + (k >> 24));
    if (r <= l || bt <= tp)
      continue;
    if (nq >= MAXQ) {
      gs.dropped++;
      break;
    }
    Vert* v = vbuf[buf] + nq++ * 4;
    for (int i = 0; i < 4; i++) {
      int X = (i == 1 || i == 2 ? r : l) * wide, Y = i > 1 ? bt : tp;
      v[i] = {(uint16_t)(X * 32), (uint16_t)(Y * 32), ~0u, (float)X, (float)Y, 0};
    }
  }
  drawRange(f, nq - f);
}
static void aimTile(uint32_t ofs, int wide) {
  sceGuTexSync();
  sceGuDrawBufferList(wide > 1 ? GU_PSM_5650 : GU_PSM_8888, (void*)ofs, TS * wide);
  sceGuOffset(2048 - TS * wide / 2, 2048 - TS / 2);
  sceGuViewport(2048, 2048, TS * wide, TS);
}
static void byTable(const uint32_t* look, int psm, int shift, uint32_t from, int w, int lw) {
  if (!gAlpha[255])
    for (int i = 0; i < 256; i++)
      gAlpha[i] = i ? 0xff000000u | (i & 7) << 13 | (i >> 3) << 19 : 0, gBlue[i] = i << 16 | 0xff000000u;
  texAlpha();
  sceGuTexSync();
  sceGuTexFlush();
  sceGuEnable(GU_TEXTURE_2D);
  sceGuTexMode(psm, 0, 0, GU_FALSE);
  sceGuClutMode(GU_PSM_8888, shift, 255, 0);
  sceGuClutLoad(32, look);
  sceGuTexImage(0, w, TS, w, (void*)(0x04000000 + from));
  sceGuTexScale(1024.0f / w, 1024.0f / TS);
  sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0xffffff, 0);
}
// Does this chip take one memory for two kinds of picture? Tried once at the start, on a small patch: the PSP does,
// PPSSPP's usual renderers do not and showed pieces of the logo in green in place of the chapter's name. If not: plain
// text
static bool twoKinds;
static void tryKinds() {
  const uint32_t from = SCRATCH, to = SCRATCH + 32 * TS * 4, third = SCRATCH + 64 * TS * 4, was = 0x11223344;
  volatile uint32_t* px = (volatile uint32_t*)(0x44000000 + SCRATCH);
  TileMem all;
  useAll(all, true);
  spill();
  for (int i = 0; i < 96 * TS; i++)
    px[i] = was;
  sceGuDisable(GU_FOG);
  sceGuDisable(GU_STENCIL_TEST);
  sceGuPixelMask(0);
  aimTile(from, 1);
  for (int i = 0; i < 2; i++) {
    sceGuScissor(i * 32, 0, 32, 16);
    sceGuClearColor((i ? 200 : 37) << 16);
    sceGuClearStencil(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
  }
  aimTile(to, 2);
  proj(TS, TS / 2, TS, TS / 2);
  sceGuScissor(0, 0, 128, 16);
  sceGuPixelMask(0x001fff);
  sceGuEnable(GU_ALPHA_TEST);
  byTable(gAlpha, GU_PSM_T16, 0, from, TS * 2, 8);
  across(0, 0, 64, 16, 2, all);
  sceGuPixelMask(0);
  aimTile(third, 1);
  proj(TS / 2, TS / 2, TS / 2, TS / 2);
  sceGuScissor(0, 0, 64, 16);
  sceGuDisable(GU_ALPHA_TEST);
  byTable(gBlue, GU_PSM_T32, 24, to, TS, 7);
  across(0, 0, 64, 16, 1, all);
  sceGuEnable(GU_ALPHA_TEST);
  sceGuTexSync();
  sceGuTexFlush();
  on = State();
  onScreen();
  spill();
  int bad = 0;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 64; x++) {
      uint32_t v = x < 32 ? 37 : 200;
      bad += px[(32 + y) * TS + x] != (v << 24 | (was & 0xffffff));
      bad += (px[(64 + y) * TS + x] & 0xffffff) != v << 16;
    }
  twoKinds = !bad;
#ifdef GECOUNT
  extern bool gcPlain;
  twoKinds = !gcPlain; // the model has no chip to try it on
#endif
  pspLog("letters: %s (%d of 2048 points wrong, %08x %08x)\n", bad ? "plain" : "exact", bad, (unsigned)px[32 * TS + 40],
         (unsigned)px[64 * TS + 40]);
}
static void alphaTile(Surf* f, uint32_t at, uint32_t help, int X, int Y, int x0, int y0, int x1, int y1, bool fresh,
                      TileMem& used) { // at, help: the tile and the second one in video memory. fresh: nothing but the
                                       // clear colour was there
  sceGuDisable(GU_FOG);
  aimTile(help, 1);
  proj(TS / 2, TS / 2, TS / 2, TS / 2);
  sceGuScissor(x0, y0, x1 - x0, y1 - y0);
  sceGuClearColor(fresh ? (f->clear >> 24) << 16 : 0);
  sceGuClearStencil(0);
  sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
  if (!fresh) {
    sceGuDisable(GU_ALPHA_TEST);
    byTable(gBlue, GU_PSM_T32, 24, at, TS, 7);
    across(x0, y0, x1, y1, 1, used);
  }
  proj(X + TS / 2, Y + TS / 2, TS / 2, TS / 2);
  sceGuPixelMask(0xff00ffff);
  sceGuStencilOp(GU_KEEP, GU_KEEP, GU_KEEP);
  on = State();
  for (auto& s : f->stamps)
    if (s.x1 > X && s.y1 > Y && s.x0 < X + TS && s.y0 < Y + TS)
      greyStamp(s, !(on == s.s));
  sceGuDisable(GU_FOG);
  sceGuDisable(GU_STENCIL_TEST);
  aimTile(at, 2);
  proj(TS, TS / 2, TS, TS / 2);
  sceGuScissor(x0 * 2, y0, (x1 - x0) * 2, y1 - y0);
  sceGuPixelMask(0x001fff);
  sceGuEnable(GU_ALPHA_TEST);
  byTable(gAlpha, GU_PSM_T16, 0, help, TS * 2, 8);
  across(x0, y0, x1, y1, 2, used);
  sceGuPixelMask(0);
  sceGuTexSync();
  sceGuTexFlush();
  on = State();
}
static void commit(Surf* f) { // GE only: tile -> scratch -> draw -> tile
  auto& stamps = f->stamps;
  f->now = false;
  if (stamps.empty() || f->exact)
    return;
  waiting.erase(std::find(waiting.begin(), waiting.end(), f));
  void* vs = (void*)(0x04000000 + SCRATCH);
  int psm = f->full ? GU_PSM_8888 : GU_PSM_5551;
  auto enter = [&] {
    sceGuDrawBufferList(psm, (void*)SCRATCH, TS);
    sceGuOffset(2048 - TS / 2, 2048 - TS / 2);
    sceGuViewport(2048, 2048, TS, TS);
    sceGuEnable(GU_STENCIL_TEST);
    sceGuStencilFunc(GU_ALWAYS, 0xff, 0xff);
  };
  if (listNear())
    spill();
  enter();
  for (int j = 0; j < f->th; j++)
    for (int i = 0; i < f->tw; i++) {
      int X = i * TS, Y = j * TS, x0 = TS, y0 = TS, x1 = 0, y1 = 0;
      auto& m = f->t[j * f->tw + i];
      for (auto& s : stamps) {
        int a = std::max(0, s.x0 - X), b = std::max(0, s.y0 - Y), c = std::min((int)TS, s.x1 - X),
            d = std::min((int)TS, s.y1 - Y);
        if (c <= a || d <= b)
          continue;
        x0 = std::min(x0, a);
        y0 = std::min(y0, b);
        x1 = std::max(x1, c);
        y1 = std::max(y1, d);
      }
      if (x1 <= x0)
        continue;
      if (!m.px && !newTile(m, f->full)) {
        gs.dropped++;
        continue;
      }
      if (listNear()) {
        spill();
        enter();
      }
      bool direct = m.mem == VID;
      if (f->full)
        sceGuDrawBufferList(psm, (void*)(direct ? (uint32_t)m.px - 0x04000000 : SCRATCH), TS);
      if (m.live && !direct) {
        x0 &= ~7;
        x1 = (x1 + 7) & ~7;
        sceGuCopyImage(psm, x0, y0, x1 - x0, y1 - y0, TS, m.px, x0, y0, TS, vs);
        sceGuTexSync();
        on.kind = -1;
      }
      const int vw = std::min((int)TS, f->w - X), vh = std::min((int)TS, f->h - Y);
      sceGuScissor(0, 0, vw, vh);
      proj(X + TS / 2, Y + TS / 2, TS / 2, TS / 2);
      const bool fresh = !m.live;
      if (!m.live) {
        x0 = y0 = 0;
        x1 = vw;
        y1 = vh;
        sceGuClearColor(f->clear);
        sceGuClearStencil(f->clear >> 24);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
        m.live = true;
        m.least = m.most = f->clear >> 24;
        if (f->clear >> 24)
          useAll(m, true);
      }
      sceGuScissor(x0, y0, x1 - x0, y1 - y0);
      const uint32_t at = direct ? (uint32_t)m.px - 0x04000000 : SCRATCH;
      uint32_t help = direct                   ? (uint32_t)SCRATCH
                      : freeTiles[VID].empty() ? 0
                                               : (uint32_t)freeTiles[VID].back() - 0x04000000;
      bool any = false;
      int bx0 = TS, by0 = TS, bx1 = 0, by1 = 0;
      if (!f->full || roughText || !twoKinds)
        help = 0;
      if (help)
        for (auto& s : stamps)
          if (s.x1 > X && s.y1 > Y && s.x0 < X + TS && s.y0 < Y + TS) {
            if (s.s.kind > 1 || s.s.blend > 1 || nq + 1000 > MAXQ) {
              help = 0;
              break;
            }
            any = any || partial(s);
            bx0 = std::min(bx0, std::max(0, s.x0 - X));
            by0 = std::min(by0, std::max(0, s.y0 - Y));
            bx1 = std::max(bx1, std::min((int)TS, s.x1 - X));
            by1 = std::max(by1, std::min((int)TS, s.y1 - Y));
          }
      const bool exactA = help && any;
#ifdef GECOUNT
      {
        static std::unordered_map<const void*, std::pair<uint32_t, uint32_t>> was;
        uint32_t h = 7, g = 7;
        double px = 0;
        auto mixin = [](uint32_t& q, uint32_t v) {
          q = (q ^ v) * 16777619u;
        };
        for (auto& s : stamps)
          if (s.x1 > X && s.y1 > Y && s.x0 < X + TS && s.y0 < Y + TS) {
            px += (s.x1 - s.x0) * (s.y1 - s.y0);
            mixin(h, (uint32_t)s.s.p);
            mixin(h, s.s.pal * 16 + s.s.blend);
            for (int q = s.v * 4; q < (s.v + s.n) * 4; q++) {
              const Vert& w = vbuf[buf][q];
              uint32_t b[2];
              memcpy(b, &w.x, 8);
              mixin(h, b[0]);
              mixin(h, b[1]);
              mixin(h, w.u << 16 | w.v);
              mixin(h, w.c >> 24);
              mixin(g, w.c);
            }
          }
        mixin(g, h);
        auto& o = was[&m];
        if (gcTileLog)
          pspLog("tile %d %.0f %s\n", exactA, px, o.first != h ? "moved" : o.second != g ? "coloured" : "same");
        o = {h, g};
      }
#endif
      for (auto& s : stamps)
        if (s.x1 > X && s.y1 > Y && s.x0 < X + TS && s.y0 < Y + TS) {
          if (listNear() || noRoom(s.s)) {
            spill();
            enter();
            if (f->full)
              sceGuDrawBufferList(psm, (void*)(direct ? (uint32_t)m.px - 0x04000000 : SCRATCH), TS);
            proj(X + TS / 2, Y + TS / 2, TS / 2, TS / 2);
            sceGuScissor(x0, y0, x1 - x0, y1 - y0);
          }
          apply(s.s);
          if (exactA)
            sceGuStencilOp(GU_KEEP, GU_KEEP, GU_KEEP);
          else if (s.s.blend == 3)
            sceGuStencilOp(GU_KEEP, GU_KEEP, s.zero ? GU_ZERO : GU_KEEP);
          else {
            // GameMaker: alpha = own * own + there * (1 - own). The chip writes one number for the whole stamp, so
            // "there" is what the tile had everywhere, or for copies on top of each other (the same text a point or two
            // further) the highest
            auto level = [&](int there) {
              return (s.al * s.al + there * (255 - s.al) + 127) / 255;
            };
            auto over = [](int from, int to, int at, int size) {
              return (at ? from < at : !from) && (at + TS < size ? to - 2 >= at + TS : to >= size);
            };
            bool all = s.all && s.n == 1 && over(s.x0, s.x1, X, f->w) && over(s.y0, s.y1, Y, f->h);
            bool copy = false;
            if (s.al < 255)
              for (const Stamp* o = &s; !copy && o != stamps.data() && &s - o < 12;) {
                o--;
                copy = o->n == s.n && o->al == s.al && abs(o->x0 - s.x0) + abs(o->y0 - s.y0) <= 4;
              }
            int al = s.al == 255 ? 255 : level(all || m.most > s.al || !copy ? m.least : m.most);
            bool grow = !all && al < m.most && m.least < m.most;
            if (grow) {
              sceGuStencilOp(GU_KEEP, GU_KEEP, GU_KEEP);
              drawRange(s.v, s.n);
              sceGuPixelMask(0xffffff);
            } // over something stronger: the colour first, then the alpha only where it grows
            sceGuStencilFunc(grow ? GU_GREATER : GU_ALWAYS, al, 0xff);
            sceGuStencilOp(GU_KEEP, GU_KEEP, GU_REPLACE);
            if (all)
              m.least = m.most = al;
            else
              m.most = std::max<int>(m.most, al), m.least = std::min<int>(m.least, al);
          }
          drawRange(s.v, s.n);
          sceGuPixelMask(0);
          sceGuStencilFunc(GU_ALWAYS, 0xff, 0xff);
          gs.stamps++;
        }
      if (exactA) {
        if (listNear()) {
          spill();
          enter();
        }
        helped = true;
        alphaTile(f, at, help, X, Y, bx0, by0, bx1, by1, fresh, m);
        m.least = 0;
        m.most = 255;
        enter();
      }
      if (!direct) {
        sceGuTexSync();
        sceGuCopyImage(psm, x0, y0, x1 - x0, y1 - y0, TS, vs, x0, y0, TS, m.px);
        sceGuTexSync();
      }
    }
  sceGuTexFlush();
  sceGuDisable(GU_STENCIL_TEST);
  stamps.clear();
  on = State();
  onScreen();
}
void beAim(Target* t) {
  if (!open_)
    return;
  if (t == tgt) {
    flush();
    return;
  } // the next view: what waits still belongs to the clip rectangle of the one before
  if (tgt == &screen)
    flush();
  else if (((Surf*)tgt)->now)
    commit((Surf*)tgt);
  first = nq;
  cur = State();
}
void beClear(Px c) {
  if (!open_) {
    if (tgt && tgt != &screen)
      ((Surf*)tgt)->clear = c;
    return;
  }
  if (tgt == &screen) {
    if (!paintScreen)
      return;
    flush();
    sceGuScissor(0, 0, 480, 272);
    sceGuClearColor(c | 0xff000000u);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    clipNow[0] = -1;
    return;
  }
  Surf* s = (Surf*)tgt;
  forget(s);
  s->clear = c;
  for (auto& m : s->t) {
    m.live = false;
    useAll(m, false);
  }
  s->shape = -1;
}
// ---- the credits' light and names
// The game: two layers a and b of 1440 x 810. Every step b = a over b, a = black with alpha 0.1, the spots, plus b
// enlarged by 1.02 and multiplied by its own alpha; shown at a third, every ninth point. Bright places stay bright and
// grow, dark ones die. Here, with the same result to the eye (the Mac draws the original; build/opt11/credits holds the
// simulation and the comparison): one layer at the room's size (b is a to within 0.2% wherever anything is seen).
// Enlarging it every step would smear it, so the layer stands still for 4 steps while the spots are drawn smaller by as
// much as the picture has grown, and the picture is enlarged when it is shown; only then it is enlarged itself. That
// smears as much as the original does at three times the size. The chip cannot blend alpha, only colours. So red = red
// and green (the spots are white to yellow), green = blue, blue = alpha; "times alpha" is a pass that multiplies by a
// grey looked up from the blue byte. Video memory: names (also the scratch tile), then the two layers. Only the rows
// that can be seen (60..209, and 9 more for the tilt). While this is on, no surface has tiles in video memory
enum {
  GTOP = 51,
  GROWS = 168,
  NROWS = 144,
  GCX = 200,
  GCY = 128,
  EVERY = 4,
  LAYER0 = SCRATCH + NROWS * 2048,
  LAYER1 = LAYER0 + GROWS * 2048
};
static_assert(LAYER1 + GROWS * 2048 <= 2 << 20, "video memory");
static bool glowOn;
static int gCur, gPhase, gGrown;
static float gZoom;
static std::vector<std::vector<Spot>> gSteps;
static std::vector<uint16_t*> gTiles;
static std::unordered_map<int, uint8_t*>
    gArt; // gTiles: the video memory tiles put away. gArt: the spots' pictures as 4 bit alpha
struct Hull {
  int n = 0;
  float u[24], v[24];
};
static std::unordered_map<int, Hull> gHull; // a line round all that a spot's picture shows, one point wider for the
                                            // smoothing: most of the square is empty
static uint32_t gGrey[2][256] __attribute__((aligned(64))), gTint[2][2][256] __attribute__((aligned(64))),
    gSpotPal[16] __attribute__((aligned(64)));
static Surf* gText;
void beGlowStart(Target* text) {
  if (gText)
    gText->exact = false;
  gText = (Surf*)text;
  if (gText) {
    forget(gText);
    gText->exact = true;
  }
  gSteps.clear();
  gCur = gPhase = gGrown = 0;
  gZoom = 1;
  glowLost = true;
  if (glowOn)
    return;
  glowOn = true;
  for (int i = 0; i < 256; i++)
    gGrey[0][i] = (int)(i * .996f + .5f) * 0x010101u, gGrey[1][i] = i * 0x010101u;
  for (int i = 0; i < 16; i++)
    gSpotPal[i] = 0xffff | std::min(255, i * 32) << 16 | (Px)std::min(255, i * 32) << 24;
  for (int i = 1; i < 8; i++)
    gSpotPal[i] -= 0x01010000u; // 31, 63 ... 223, 255
  if (open_) {
    runNow();
    reap(true);
    for (auto* s : every)
      for (auto& m : s->t)
        if (m.px && m.mem == VID) { // tiles in use move to ordinary memory
          uint16_t* q = m.live ? (uint16_t*)memalign(64, TS * TS * 4) : nullptr;
          if (q) {
            static uint32_t l[64] __attribute__((aligned(64)));
            sceKernelDcacheWritebackInvalidateRange(q, TS * TS * 4);
            sceGuStart(GU_DIRECT, l);
            sceGuCopyImage(GU_PSM_8888, 0, 0, TS, TS, TS, m.px, 0, 0, TS, q);
            sceGuTexSync();
            sceGuFinish();
            wait();
            gs.tileMem++;
          } else if (m.live)
            gs.dropped++;
          freeTiles[VID].push_back(m.px);
          m.px = q;
          m.mem = FULL;
          m.live = m.live && q;
        }
    start();
  }
  gTiles = std::move(freeTiles[VID]);
  freeTiles[VID].clear();
}
void beGlowStop() {
  if (!glowOn)
    return;
  glowOn = false;
  gText = nullptr;
  for (auto* s : every)
    if (s->exact)
      forget(s), s->exact = false;
  for (auto* p : gTiles)
    freeTiles[VID].push_back(p);
  gTiles.clear();
  gSteps.clear();
  for (auto& k : gArt)
    later(k.second, -1);
  gArt.clear();
  gHull.clear();
}
void beGlowStep() {
  if (!glowOn)
    return;
  if (gSteps.size() >= 8)
    gSteps.erase(gSteps.begin());
  gSteps.emplace_back();
}
void beGlowSpot(const Spot& s) {
  if (!gSteps.empty())
    gSteps.back().push_back(s);
}
static void hullOf(Hull& h, const uint8_t* o, int w, int hgt) {
  struct P {
    int x, y;
  };
  std::vector<P> p, q;
  for (int y = 0; y < 96; y++) {
    int l = 96, r = -1;
    for (int x = 0; x < 96; x++)
      if (o[(y / 8 * 3 + x / 32) * 128 + y % 8 * 16 + x / 2 % 16] >> (x & 1) * 4 & 15)
        l = std::min(l, x), r = x;
    if (r >= 0)
      for (int k : {y - 1, y + 2})
        p.push_back({std::max(l - 1, 0), std::clamp(k, 0, hgt)}),
            p.push_back({std::min(r + 2, w), std::clamp(k, 0, hgt)});
  }
  h.n = 0;
  if (p.empty())
    return;
  std::sort(p.begin(), p.end(), [](const P& a, const P& b) {
    return a.x != b.x ? a.x < b.x : a.y < b.y;
  });
  auto turn = [](const P& a, const P& b, const P& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  };
  for (int side = 0; side < 2; side++) {
    size_t base = q.size();
    for (auto& c : p) {
      while (q.size() >= base + 2 && turn(q[q.size() - 2], q.back(), c) <= 0)
        q.pop_back();
      q.push_back(c);
    }
    q.pop_back();
    std::reverse(p.begin(), p.end());
  }
  while (q.size() > 12) { // few corners: leave out an edge by lengthening its neighbours, where that adds least
    size_t best = q.size();
    double least = 1e9;
    P at{};
    for (size_t i = 0; i < q.size(); i++) {
      const P &a = q[(i + q.size() - 1) % q.size()], &b = q[i], &c = q[(i + 1) % q.size()], &d = q[(i + 2) % q.size()];
      double x1 = b.x - a.x, y1 = b.y - a.y, x2 = c.x - d.x, y2 = c.y - d.y, det = x2 * y1 - x1 * y2;
      if (std::fabs(det) < 1e-6)
        continue;
      double s = (x2 * (d.y - b.y) - y2 * (d.x - b.x)) / det;
      if (s < 0)
        continue;
      double X = b.x + x1 * s, Y = b.y + y1 * s;
      if (X < 0 || Y < 0 || X > w || Y > hgt)
        continue;
      double add = std::fabs((c.x - b.x) * (Y - b.y) - (c.y - b.y) * (X - b.x));
      if (add < least) {
        least = add;
        best = i;
        at = {(int)std::lround(X), (int)std::lround(Y)};
      }
    }
    if (best == q.size())
      break;
    size_t nx = (best + 1) % q.size();
    q[best] = at;
    q.erase(q.begin() + nx);
  }
  if (q.size() < 3 || q.size() > 24) {
    q = {{0, 0}, {w, 0}, {w, hgt}, {0, hgt}};
  }
  for (auto& c : q)
    h.u[h.n] = c.x, h.v[h.n++] = c.y;
}
static uint8_t* spotArt(
    const Spot& s) { // 96 x 96 points like the game's picture, whose edge is empty all round: smooth scaling needs that
  auto f = gArt.find(s.pix);
  if (f != gArt.end())
    return f->second;
  uint8_t* o = (uint8_t*)memalign(64, 48 * 96);
  if (!o)
    return nullptr;
  memset(o, 0, 48 * 96);
  const Pic& k = pics[s.pix];
  for (int i = 0; i < k.n; i++) {
    const Part& p = parts[k.first + i];
    const Sheet& h = sheets[p.sheet];
    const uint8_t* px = pixels(h);
    if (!art[p.sheet].px)
      continue;
    const uint32_t* pal = (const uint32_t*)(tex + pals[p.pal]);
    int line = h.fmt ? h.w : h.w / 2;
    for (int y = 0; y < p.h; y++)
      for (int x = 0; x < p.w; x++) {
        int U = p.u + x, W = p.v + y, bx = h.fmt ? U : U / 2,
            v = px[(W / 8 * (line / 16) + bx / 16) * 128 + W % 8 * 16 + bx % 16];
        if (!h.fmt)
          v = U & 1 ? v >> 4 : v & 15;
        int X = p.x + x, Y = p.y + y;
        if (X < 96 && Y < 96)
          o[(Y / 8 * 3 + X / 32) * 128 + Y % 8 * 16 + X / 2 % 16] |= ((pal[v] >> 24) + 1) / 32 << (X & 1) * 4;
      }
  }
  hullOf(gHull[s.pix], o, std::min(s.w, 96), std::min(s.h, 96));
  sceKernelDcacheWritebackRange(o, 48 * 96);
  return gArt[s.pix] = o;
}
static void onto(uint32_t ofs, int rows, int top) {
  sceGuTexSync();
  sceGuDrawBufferList(GU_PSM_8888, (void*)ofs, 512);
  sceGuOffset(2048 - 240, 2048 - rows / 2);
  sceGuViewport(2048, 2048, 480, rows);
  sceGuScissor(0, 0, 480, rows);
  proj(240, top + rows / 2, 240, rows / 2);
  clipNow[0] = -1;
}
static void from(uint32_t ofs, const uint32_t* look = nullptr,
                 int shift = 0) { // a layer as texture; look: through this table, by one byte of each point
  sceGuTexFlush();
  sceGuTexMode(look ? GU_PSM_T32 : GU_PSM_8888, 0, 0, GU_FALSE);
  if (look) {
    sceGuClutMode(GU_PSM_8888, shift, 255, 0);
    sceGuClutLoad(32, look);
  }
  sceGuTexImage(0, 512, 256, 512, (void*)(0x04000000 + ofs));
  sceGuTexScale(2, 4);
}
// l..b of a layer, 32 points wide at a time (the chip's texture memory is small), each corner placed by at(x, y)
template <class F> static void sheet(int l, int tp, int r, int b, int top, Px c, F at) {
  int f = nq;
  for (int x = l & ~31; x < r; x += 32) {
    if (nq >= MAXQ) {
      gs.dropped++;
      break;
    }
    int X0 = std::max(l, x), X1 = std::min(r, x + 32);
    Vert* v = vbuf[buf] + nq++ * 4;
    for (int i = 0; i < 4; i++) {
      int X = i == 1 || i == 2 ? X1 : X0, Y = i > 1 ? b : tp;
      float p[2];
      at((float)X, (float)Y, p);
      v[i] = {(uint16_t)(X * 32), (uint16_t)((Y - top) * 32), c, p[0], p[1], 0};
    }
  }
  drawRange(f, nq - f);
}
static void same_(float x, float y, float* p) {
  p[0] = x;
  p[1] = y;
}
static void plus() {
  sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0xffffff, 0xffffff);
}
static void times() {
  sceGuBlendFunc(GU_ADD, GU_FIX, GU_SRC_COLOR, 0, 0);
}
static void plain() {
  texAlpha();
  sceGuDisable(GU_ALPHA_TEST);
  sceGuEnable(GU_TEXTURE_2D);
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
}
static void glowStep(const std::vector<Spot>& l) {
  uint32_t S = gCur ? LAYER1 : LAYER0, D = gCur ? LAYER0 : LAYER1;
  plain();
  if (glowLost) {
    onto(S, GROWS, GTOP);
    sceGuClearColor(0);
    sceGuClearStencil(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
    glowLost = false;
    gPhase = 0;
    gZoom = 1;
  }
  gZoom *= 1.02f;
  const float z = gZoom;
  const bool grow = ++gPhase >= EVERY;
  if (grow)
    gPhase = 0, gZoom = 1, gGrown++;
  const float k = 1 / gZoom;
  onto(D, GROWS, GTOP);
  sceGuClearColor(26 << 16);
  sceGuClearStencil(0);
  sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
  sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
  sceGuTexFilter(GU_LINEAR, GU_LINEAR);
  sceGuTexMode(GU_PSM_T4, 0, 0, GU_TRUE);
  sceGuClutMode(GU_PSM_8888, 0, 255, 0);
  sceGuClutLoad(2, gSpotPal);
  sceGuTexScale(8, 8);
  for (auto& s : l) {
    uint8_t* px = spotArt(s);
    if (!px || nq >= MAXQ) {
      gs.dropped++;
      continue;
    }
    float c = std::cos(s.angle * .017453293f), n = std::sin(s.angle * .017453293f), m = s.scale * k,
          X = GCX + (s.x - GCX) * k, Y = GCY + (s.y - GCY) * k;
    float lo = 1e9f, hi = -1e9f;
    Px t = 0xffff00ffu | (s.c >> 16 & 255) << 8;
    const Hull& o = gHull[s.pix];
    if (!o.n || nq + 11 > MAXQ)
      continue;
    Vert e[24];
    for (int i = 0; i < o.n; i++) {
      float u = o.u[i], w = o.v[i], dx = (u - s.ox) * m, dy = (w - s.oy) * m;
      e[i] = {(uint16_t)(u * 32), (uint16_t)(w * 32), t, X + c * dx + n * dy, Y - n * dx + c * dy, 0};
      lo = std::min(lo, e[i].y);
      hi = std::max(hi, e[i].y);
    }
    if (hi <= GTOP || lo >= GTOP + GROWS)
      continue;
    sceGuTexFlush();
    sceGuTexImage(0, 128, 128, 96, px);
    int f = nq;
    for (int i = 1; i + 1 < o.n; i += 2) {
      Vert* v = vbuf[buf] + nq++ * 4;
      v[0] = e[0];
      v[1] = e[i];
      v[2] = e[i + 1];
      v[3] = e[std::min(i + 2, o.n - 1)];
    }
    drawRange(f, nq - f);
  }
  plus();
  sceGuTexFilter(grow ? GU_LINEAR : GU_NEAREST, grow ? GU_LINEAR : GU_NEAREST);
  from(S);
  if (grow)
    sheet(0, GTOP, 480, GTOP + GROWS, GTOP, ~0u, [z](float x, float y, float* p) {
      p[0] = GCX + (x - GCX) * z;
      p[1] = GCY + (y - GCY) * z;
    });
  else
    sheet(0, GTOP, 480, GTOP + GROWS, GTOP, ~0u, same_);
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
  times();
  sceGuTexSync();
  from(D, gGrey[gPhase == EVERY - 1 && gGrown % 3 < 2], 16);
  sheet(0, GTOP, 480, GTOP + GROWS, GTOP, ~0u, same_);
  gCur ^= 1; // each point reads only itself, before it is written. The chip rounds down, the PC to the nearest, and
             // light near the tipping point would die: before two of three enlargements the factor .996 is left out,
             // which makes up for it
}
static void back() {
  sceGuTexSync();
  sceGuTexFlush();
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
  on = State();
  onScreen();
  first = nq;
  cur = State();
}
void beGlowDraw(const float* m, Px tint, float al) {
  if (!open_ || !glowOn)
    return;
  flush();
  if (listNear())
    spill();
  for (auto& l : gSteps)
    glowStep(l);
  gSteps.clear();
  if (!paintScreen) {
    back();
    return;
  }
  for (int i = 0; i < 256; i++) {
    auto k = [&](int s) {
      return (Px)(i * (tint >> s & 255) / 255.0f * al + .5f);
    };
    gTint[buf][0][i] = k(0) | k(8) << 8;
    gTint[buf][1][i] = k(16) << 16;
  }
  onScreen();
  clip();
  plain();
  plus();
  sceGuTexFilter(GU_LINEAR, GU_LINEAR);
  const float z = gZoom;
  auto at = [&](float x, float y, float* p) {
    x = GCX + (x - GCX) * z;
    y = GCY + (y - GCY) * z;
    p[0] = m[0] * x + m[1] * y + m[2];
    p[1] = m[3] * x + m[4] * y + m[5];
  };
  for (int k = 0; k < 2; k++) {
    from(gCur ? LAYER1 : LAYER0, gTint[buf][k], k * 8);
    sheet(0, GTOP, 480, GTOP + GROWS, GTOP, ~0u, at);
  }
  back();
}
// The names: their alpha as a grey picture (in the layer that is free until the next step), their colours in another;
// the screen is first darkened by the one, then the colours times alpha are added. Exactly what the game's blending
// gives
static void names(Surf& f, int top, int rows, bool grey) {
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
  on = State();
  for (size_t i = 0; i < f.stamps.size(); i++) {
    const Stamp s = f.stamps[i];
    if (s.y1 <= top || s.y0 >= top + rows)
      continue;
    if (listNear() || noRoom(s.s)) {
      spill();
      onto(grey ? (gCur ? LAYER0 : LAYER1) : (uint32_t)SCRATCH, rows, top);
      on = State();
    }
    if (!grey) {
      apply(s.s);
      drawRange(s.v, s.n);
      continue;
    }
    greyStamp(s, !(on == s.s));
  }
  sceGuDisable(GU_FOG);
  plain();
}
template <class F>
static void letters(int from, int to, int top, Px c, F at) { // like sheet(), but only the cells between these rows
  int f = nq;
  for (auto& q : cells)
    if (q.y0 >= from && q.y1 <= to) {
      if (nq + 140 > MAXQ) {
        gs.dropped++;
        break;
      }
      Vert* v = vbuf[buf] + nq * 4;
      nq += around(q, [&](int x, int y) {
        float p[2];
        at((float)x, (float)y, p);
        *v++ = {(uint16_t)(x * 32), (uint16_t)((y - top) * 32), c, p[0], p[1], 0};
      });
    }
  drawRange(f, nq - f);
}
static void exact(Surf& f, const V& a, const V& b, const V& d) {
  flush();
  if (f.stamps.empty() || !glowOn)
    return;
  int l = 480, tp = GTOP + GROWS, r = 0, bt = GTOP;
  for (auto& s : f.stamps)
    l = std::min<int>(l, s.x0), r = std::max<int>(r, s.x1), tp = std::min<int>(tp, s.y0), bt = std::max<int>(bt, s.y1);
  l = std::max(l, 0) & ~7;
  r = std::min((r + 7) & ~7, 480);
  tp = std::max<int>(tp & ~3, GTOP);
  bt = std::min<int>((bt + 3) & ~3, GTOP + GROWS);
  const int y0 = tp & ~3;
  if (r <= l || bt <= tp)
    return;
  static_assert(!(NROWS & 3));
  if (!cellsOf(f, l, tp, r, bt, 32, NROWS))
    return;
  const uint32_t A = gCur ? LAYER0 : LAYER1;
  auto empty = [] {
    sceGuClearColor(0);
    sceGuClearStencil(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
  };
  const float iw = 1.0f / f.w, ih = 1.0f / f.h;
  auto at = [&](float x, float y, float* p) {
    p[0] = a.x + (b.x - a.x) * x * iw + (d.x - a.x) * y * ih;
    p[1] = a.y + (b.y - a.y) * x * iw + (d.y - a.y) * y * ih;
  };
  if (listNear())
    spill();
  if (!f.ready) {
    onto(A, GROWS, GTOP);
    sceGuScissor(l, tp - GTOP, r - l, bt - tp);
    empty();
    names(f, GTOP, GROWS, true);
    f.ready = true;
  }
  onScreen();
  clip();
  plain();
  sceGuBlendFunc(GU_ADD, GU_FIX, GU_ONE_MINUS_SRC_COLOR, 0, 0);
  sceGuTexSync();
  from(A);
  letters(tp, bt, GTOP, ~0u, at);
  const Px c = colour(a) | 0xff000000u;
  if (c & 0xffffff)
    for (int y = y0; y < bt; y += NROWS) {
      int e = std::min(bt, y + NROWS);
      onto(SCRATCH, NROWS, y);
      sceGuScissor(l, 0, r - l, e - y);
      empty();
      names(f, y, NROWS, false);
      times();
      sceGuTexSync();
      from(A);
      letters(y, e, GTOP, ~0u, same_);
      onScreen();
      clip();
      plus();
      sceGuTexSync();
      from(SCRATCH);
      letters(y, e, y, c, at);
    }
  back();
}
// ---- frames
static void kick() {
  sceKernelDcacheWritebackInvalidateAll();
  geStart = now();
  sceGuStart(GU_DIRECT, list[buf] + LISTW);
  sceGuCallList(list[buf]);
  sceGuFinish();
}
static void done(int) {
  geEnd = now();
}
static void wait() {
  sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
}
static void start() {
  sceGuStart(GU_CALL, list[buf]);
  open_ = true;
  artInList = false;
  base();
  cur = State();
  first = nq;
}
static void spill() {
  State c = cur;
  int f = first;
  sceGuFinish();
  wait();
  kick();
  wait();
  for (int k = 0; k < nSheets; k++)
    art[k].last = -1000;
  start();
  cur = c;
  first = f;
}
static void runNow() {
  flush();
  while (!waiting.empty())
    commit(waiting.back());
  sceGuFinish();
  wait();
  kick();
  wait();
} // draw everything so far at once, to read it back
static Px* readScreen(uint32_t ofs) { // the GE copies the picture out: emulators do not keep video memory readable
  Px* p = (Px*)memalign(64, FB);
  if (!p)
    return nullptr;
  static uint32_t l[64] __attribute__((aligned(64)));
  sceKernelDcacheWritebackInvalidateRange(p, FB);
  sceGuStart(GU_DIRECT, l);
  sceGuCopyImage(GU_PSM_8888, 0, 0, 480, 272, 512, (void*)(0x04000000 + ofs), 0, 0, 512, p);
  sceGuTexSync();
  sceGuFinish();
  wait();
  sceKernelDcacheInvalidateRange(p, FB);
  return p;
}
static uint16_t* pauseTiles; // five video-memory tiles kept for the pause menu's 512x270 RGB565 snapshot
static int pauseFreeAt = -1000000;
static void pauseSnapshotGE() {
  // Draw the displayed 480x270 frame into the reserved video-memory tiles at 1:1: the chip does the copy and the
  // RGBA8888 -> RGB565 conversion without waiting or reading video memory on the CPU.
  flush();
  base();
  const uint32_t dstOfs = (uint32_t)((uint8_t*)pauseTiles - (uint8_t*)0x04000000);
  sceGuDrawBufferList(GU_PSM_5650, (void*)dstOfs, 512);
  sceGuOffset(2048 - 240, 2048 - 135);
  sceGuViewport(2048, 2048, 480, 270);
  sceGuScissor(0, 0, 480, 270);
  proj(240, 135, 240, 135);
  sceGuDisable(GU_BLEND);
  sceGuDisable(GU_ALPHA_TEST);
  sceGuDisable(GU_FOG);
  sceGuDisable(GU_STENCIL_TEST);
  sceGuDisable(GU_DEPTH_TEST);
  sceGuPixelMask(0);
  sceGuEnable(GU_TEXTURE_2D);
  sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
  sceGuTexImage(0, 512, 512, 512, (void*)(0x04000000 + shownOfs));
  sceGuTexScale(1024.0f / 512, 1024.0f / 512);
  sceGuTexFilter(GU_NEAREST, GU_NEAREST);
  sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
  static uint16_t idx[6] __attribute__((aligned(16))) = {0, 1, 2, 0, 2, 3};
  static Vert v[4] __attribute__((aligned(64)));
  v[0] = {0, (uint16_t)(1 * 32), 0xffffffffu, 0.0f, 0.0f, 0.0f};
  v[1] = {(uint16_t)(480 * 32), (uint16_t)(1 * 32), 0xffffffffu, 480.0f, 0.0f, 0.0f};
  v[2] = {(uint16_t)(480 * 32), (uint16_t)(271 * 32), 0xffffffffu, 480.0f, 270.0f, 0.0f};
  v[3] = {0, (uint16_t)(271 * 32), 0xffffffffu, 0.0f, 270.0f, 0.0f};
  sceGuDrawArray(GU_TRIANGLES, VT, 6, idx, v);
  sceGuTexSync();
  sceGuTexFlush();
  base();
  on = State();
  cur = State();
  first = nq;
}
int beGrab(Target* s, int x, int y, int w, int h) {
  if (!open_)
    return -1;
  if (s == &screen && tgt == &screen && pauseTiles && frames >= pauseFreeAt && x == 0 && y == 0 && w == CANVAS_W &&
      h == CANVAS_H) {
    pauseSnapshotGE();
    Own* o = new Own{w, h, 512, (Px*)pauseTiles};
    o->solid = o->sw16 = o->vram16 = true;
    pauseFreeAt = 1 << 30;
    return keepOwn(o);
  }
  if (s == &screen && tgt == &screen)
    if (Px* p = (Px*)memalign(64, (((w + 7) & ~7) * h * 4 + 63) &
                                      ~63)) { // for the pause menu: the GE copies it on its way, nobody waits for it,
                                              // and its alpha bytes are not looked at (solid)
      Own* o = new Own{w, h, (w + 7) & ~7, p};
      o->solid = true;
      sceKernelDcacheWritebackInvalidateRange(
          p, ((((w + 7) & ~7) * h * 4 + 63) &
              ~63)); /* else old contents of this memory, still in the cache, could be written over the picture later */
      flush();
      if (listNear())
        spill();
      sceGuCopyImage(GU_PSM_8888, x, y + 1, w, h, 512, (void*)(0x04000000 + shownOfs), 0, 0, o->bw, p);
      sceGuTexSync();
      sceGuTexFlush();
      on.kind = -1;
      return keepOwn(o);
    }
  runNow();
  reap(true);
  Own* o = new Own{w, h, (w + 7) & ~7, nullptr};
  int size = (o->bw * h * 4 + 63) & ~63;
  o->px = (Px*)memalign(64, size);
  if (!o->px && gfxGiveBack())
    o->px = (Px*)memalign(64, size);
  if (!o->px && art[nSheets].last != KEPT)
    if ((o->px = (Px*)artRoom(nSheets, size, 0)))
      art[nSheets].last = KEPT, inArena = o; // no piece of 0.5 MB left after hours of play: among the unpacked sheets
  if (!o->px) {
    delete o;
    start();
    return -1;
  }
  if (s == &screen) { // the GE copies it out: emulators do not keep video memory readable
    static uint32_t l[64] __attribute__((aligned(64)));
    sceKernelDcacheWritebackInvalidateRange(o->px, size);
    sceGuStart(GU_DIRECT, l);
    sceGuCopyImage(GU_PSM_8888, x, y + 1, w, h, 512, (void*)(0x04000000 + shownOfs), 0, 0, o->bw, o->px);
    sceGuTexSync();
    sceGuFinish();
    wait();
    sceKernelDcacheInvalidateRange(o->px, size);
    for (int i = 0; i < o->bw * h; i++)
      o->px[i] |= 0xff000000u;
    start();
    sceKernelDcacheWritebackRange(o->px, size);
    return keepOwn(o);
  }
  std::vector<Px*> copy;
  if (s != &screen && ((Surf*)s)->full)
    for (auto& m : ((Surf*)s)->t) {
      Px* q = m.live ? (Px*)memalign(64, TS * TS * 4) : nullptr;
      copy.push_back(q);
      if (!q)
        continue;
      static uint32_t l[64] __attribute__((aligned(64)));
      sceKernelDcacheWritebackInvalidateRange(q, TS * TS * 4);
      sceGuStart(GU_DIRECT, l);
      sceGuCopyImage(GU_PSM_8888, 0, 0, TS, TS, TS, m.px, 0, 0, TS, q);
      sceGuTexSync();
      sceGuFinish();
      wait();
    }
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int X = x + i, Y = y + j;
      Px c;
      {
        Surf* f = (Surf*)s;
        auto& m = f->t[Y / TS * f->tw + X / TS];
        if (!m.live || (f->full && !copy[Y / TS * f->tw + X / TS]))
          c = f->clear;
        else if (f->full)
          c = copy[Y / TS * f->tw + X / TS][Y % TS * TS + X % TS];
        else {
          int k = ((uint16_t*)((uint32_t)m.px | 0x40000000))[Y % TS * TS + X % TS], r = k & 31, g = k >> 5 & 31,
              b = k >> 10 & 31;
          c = (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16 | (k >> 15 ? 0xff000000u : 0);
        }
      }
      o->px[j * o->bw + i] = c;
    }
  for (auto* q : copy)
    free(q);
  start();
  sceKernelDcacheWritebackRange(o->px, (o->bw * h * 4 + 63) & ~63);
  return keepOwn(o);
}
void beDrop(int pix) {
  if (pix > -2)
    return;
  size_t k = (size_t)(-2 - pix);
  if (k >= own.size())
    return;
  Own*& o = own[k];
  if (o) {
    if (o == inArena)
      inArena = nullptr, art[nSheets].last = frames;
    else if (o->vram16)
      pauseFreeAt = frames + 3;
    else
      later(o->px, -1);
    delete o;
    o = nullptr;
  }
}
void gfxInit() {
  const int reserve = 5 * TS * TS * 4; // 512x270 RGB565: 276,480 bytes (five 64 KB tiles)
  for (int a = SCRATCH + TS * TS * 4; a + TS * TS * 4 + reserve <= 2 << 20; a += TS * TS * 4)
    freeTiles[VID].push_back((uint16_t*)(0x04000000 + a));
  pauseTiles = (uint16_t*)(0x04000000 + (2 << 20) - reserve);
  if (smallMemory)
    MAXQ = 4000;
  else
    LISTW = 64 * 1024;
  for (int i = 0; i < 2; i++) {
    vbuf[i] = (Vert*)memalign(64, MAXQ * 4 * sizeof(Vert));
    list[i] = (uint32_t*)memalign(64, (LISTW + 256) * 4);
  }
  for (int i = 0; i < IBQ; i++) {
    const int k[6] = {0, 1, 2, 0, 2, 3};
    for (int j = 0; j < 6; j++)
      ib[i * 6 + j] = i * 4 + k[j];
  }
  sceKernelDcacheWritebackInvalidateAll();
  sceGuInit();
  sceGuStart(GU_DIRECT, list[0]);
  sceGuDrawBuffer(GU_PSM_8888, (void*)0, 512);
  sceGuDispBuffer(480, 272, (void*)FB, 512);
  sceGuScissor(0, 0, 480, 272);
  sceGuEnable(GU_SCISSOR_TEST);
  sceGuClearColor(0);
  sceGuClear(GU_COLOR_BUFFER_BIT);
  sceGuFinish();
  wait();
  memset((void*)0x44000000, 0, FB * 2);
  sceDisplayWaitVblankStart();
  sceGuDisplay(GU_TRUE);
  sceGuSetCallback(GU_CALLBACK_FINISH, done);
  geEnd = geStart = now();
  tgt = &screen;
  start();
  tryKinds();
  nq = first = 0; // a list is always open: some objects draw on surfaces in their step event
}
std::string gfxShotName; // set before a step: its picture is saved as a .ppm (tests)
static void shot(const char* name) {
  wait();
  Px* p = readScreen(drawOfs ? 0 : FB);
  if (!p)
    return;
  static uint8_t row[480 * 3];
  SceUID f = sceIoOpen(name, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
  if (f < 0) {
    free(p);
    return;
  }
  sceIoWrite(f, "P6 480 270 255\n", 15);
  for (int y = 1; y < 271; y++) {
    for (int x = 0; x < 480; x++) {
      Px c = p[y * 512 + x];
      row[x * 3] = c;
      row[x * 3 + 1] = c >> 8;
      row[x * 3 + 2] = c >> 16;
    }
    sceIoWrite(f, row, sizeof row);
  }
  sceIoClose(f);
  free(p);
}
bool gfxDirect;
static bool direct;
static int easy;
static uint32_t vbl, lastGe; // direct: the picture appears one refresh earlier, while step and drawing fit into one
static void vblank() {
  uint32_t v = vbl;
  if (gfxVsync) {
    sceDisplayWaitVblankStart();
    if (!sceDisplayIsVblank())
      gs.late++;
  }
  vbl = now();
  if (direct && vbl - v > 20000)
    direct = false, easy = 0, gs.back++;
}
// call it before vblank(): the system changes the picture itself at the refresh. Changed by this thread after the wait,
// it tore whenever the sound threads, which go first, held it up for longer than the 0.8 ms between two pictures
// (gs.late counts those)
static void show(uint32_t ofs) {
  sceDisplaySetFrameBuf((void*)(0x44000000 + ofs), 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
  shownOfs = ofs;
}
void beBegin() {
  gs.quads = gs.batches = gs.stamps = gs.tileQuads = gs.shot = 0;
  reap(false);
}
void bePresentSkip() {
  if (!open_ || !paintScreen)
    return;
  if (direct) {
    vblank();
    return;
  }
  wait();
  show(drawOfs ? 0 : FB);
  vblank();
}
void beClearPinned() {
  if (art)
    for (int i = 0; i < nSheets; i++)
      art[i].pinned = false;
}
void beWarmPicture(int pix) {
  if (pix < 0 || pix >= nPics)
    return;
  const Pic& p = pics[pix];
  for (int i = 0; i < p.n; i++) {
    int s = parts[p.first + i].sheet;
    if (s < nSheets) {
      art[s].pinned = true;
      if (!art[s].px)
        unpackSheet(s);
    }
  }
}
void beEnd() {
  if (!open_)
    return;
  if (!paintScreen) {
    gs.wait = 0;
    return;
  } // skipped picture: surface work stays in the open list for the next one
  flush();
  while (!waiting.empty())
    commit(waiting.back());
  gs.listMost = std::max(gs.listMost, sceGuCheckList());
  gs.quadMost = std::max(gs.quadMost, nq);
  {
    void* fb = (void*)(0x04000000 + drawOfs); // the 480x270 picture is centred on the 480x272 screen: fill its two
                                              // spare rows with the edge pixels
    sceGuCopyImage(GU_PSM_8888, 0, 1, 480, 1, 512, fb, 0, 0, 512, fb);
    sceGuCopyImage(GU_PSM_8888, 0, 270, 480, 1, 512, fb, 0, 271, 512, fb);
  }
  sceGuFinish();
  open_ = false;
  gcPicture();
  uint32_t a = now();
  wait();
  const bool fits = gfxDirect && gfxVsync && gfxShotName.empty() && a - vbl + lastGe < 14500;
  bool drop = false;
  if (direct && fits) {
    gs.early++;
    kick();
    wait();
    lastGe = geEnd - geStart;
    show(drawOfs);
    vblank();
  } else if (direct) {
    gs.back++;
    kick();
    direct = false;
    easy = 0;
    if (now() - vbl < 16000)
      vblank();
  } // too slow for that: back to drawing during the next step. This buffer is not on the screen, so it may start at
    // once
  else {
    lastGe = geEnd - geStart;
    show(drawOfs ? 0 : FB);
    vblank();
    kick();
    easy = fits ? easy + 1 : 0;
    if (easy >= 30)
      direct = drop = true;
  } // going over: the next picture replaces this one before it was shown
#ifdef GECOUNT
  lastGe = 1000; // the model has no chip
#endif
  // half see-through text costs the chip up to a third more: a room where that is too much goes on without
  {
    static int room = -1, slow;
    if (room != (int)R.room)
      room = (int)R.room, slow = 0, roughText = false;
    if (helped && lastGe > 15500 && ++slow == 4)
      roughText = true, pspLog("the chip took %d us: plain text from now on in this room\n", (int)lastGe);
    helped = false;
  }
  gs.ge = lastGe;
  gs.wait = now() - a;
  buf ^= 1;
  if (!drop)
    drawOfs = drawOfs ? 0 : FB;
  frames++;
  nq = 0;
  for (auto* s : every)
    if (s->exact)
      forget(s); // its corners were in this picture's list
  if (!gfxShotName.empty()) {
    uint32_t s = now();
    shot(gfxShotName.c_str());
    gs.shot = now() - s;
    gfxShotName.clear();
  }
  start();
}
static bool dialogBorrowed;
void gfxDialogBegin() {
  if (!open_)
    return;
  if (!paintScreen) {
    paintScreen = true;
    beEnd();
  }
  if (open_) {
    flush();
    sceGuFinish();
    open_ = false;
  }
  wait();
  if (artBorrowed) {
    artSleep();
    dialogBorrowed = true;
  } // the system keyboard needs the 4 MB volatile memory
  static uint32_t l[64] __attribute__((aligned(64)));
  sceGuStart(GU_DIRECT, l);
  sceGuDrawBuffer(GU_PSM_8888, (void*)0, 512);
  sceGuDispBuffer(480, 272, (void*)FB, 512);
  sceGuFinish();
  wait();
}
void gfxDialogClear() {
  static uint32_t l[256] __attribute__((aligned(64)));
  sceGuStart(GU_DIRECT, l);
  sceGuEnable(GU_SCISSOR_TEST);
  sceGuScissor(0, 0, 480, 272);
  sceGuClearColor(0xff000000u);
  sceGuClear(GU_COLOR_BUFFER_BIT);
  sceGuFinish();
  wait();
}
void gfxDialogPresent() {
  sceDisplayWaitVblankStart();
  sceGuSwapBuffers();
}
void gfxDialogEnd() {
  wait();
  nq = first = 0;
  tgt = &screen;
  on = State();
  on.kind = -1;
  clipNow[0] = -1;
  vbl = now();
  if (dialogBorrowed) {
    dialogBorrowed = false;
    artWake();
  }
  start();
}
void gfxEnd() {
  if (open_) {
    sceGuFinish();
    open_ = false;
  }
  wait();
  sceGuDisplay(GU_FALSE);
  artSleep();
  sceGuTerm();
}
#endif
