// Runtime core: numbers, text, instances, `with`, events, lists, text files. No graphics or sound here.
#include "game.h"
#include "lang.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
EngineVars R;
extern "C" float rt_sind(float, int), rt_sinr(float), rt_atan2d(float, float);
int g_warnings;
void (*rt_log)(const char*);  // where warnings go; stderr if not set
void rt_warn(const char* w) { // each different warning 3 times, so one that repeats cannot hide the others
  static struct {
    uint32_t h;
    int n;
  } seen[64];
  uint32_t h = 2166136261u;
  for (const char* p = w; *p; p++)
    h = (h ^ (uint8_t)*p) * 16777619u;
  g_warnings++;
  int k = 0;
  while (k < 63 && seen[k].n && seen[k].h != h)
    k++;
  seen[k].h = h;
  if (seen[k].n++ >= 3)
    return;
  if (rt_log)
    rt_log(w);
  else
    fprintf(stderr, "[warn] %s\n", w);
}
// ---- numbers. Our own generator: same sequence on the Mac and the PSP, so replays match
uint32_t rs = 0x12345678;
void rt_seed(uint32_t s) {
  rs = s ? s : 1;
}
uint32_t rt_rand() {
  rs ^= rs << 13;
  rs ^= rs >> 17;
  rs ^= rs << 5;
  return rs >> 1;
}
float random_(float n) {
  return (rt_rand() >> 7) * (1.0f / 16777216.0f) * n;
}
float abs_(float v) {
  return std::fabs(v);
}
float ceil_(float v) {
  return std::ceil(v);
}
float floor_(float v) {
  return std::floor(v);
}
float round_(float v) {
  return std::nearbyint(v);
} // halves go to the even number, as in GameMaker
float frac(float v) {
  return v - std::trunc(v);
}
float sign(float v) {
  return v > 0 ? 1 : v < 0 ? -1 : 0;
}
float sin_(float v) {
  return rt_sinr(v);
}
float sqr(float v) {
  return v * v;
}
float sqrt_(float v) {
  if (v < 0) {
    rt_warn("sqrt of a negative number");
    return 0;
  }
  return std::sqrt(v);
}
float clamp(float v, float a, float b) {
  return v < a ? a : v > b ? b : v;
}
static float tidy(float v) {
  float n = nearest(v);
  return std::fabs(v - n) < 0.0001f ? n : v;
} // Studio snaps these to whole numbers
float lengthdir_x(float l, float d) {
  return tidy(l * rt_sind(d, 1));
}
float lengthdir_y(float l, float d) {
  return tidy(-l * rt_sind(d, 0));
}
float point_distance(float a, float b, float c, float d) {
  return std::sqrt((c - a) * (c - a) + (d - b) * (d - b));
}
float point_direction(float a, float b, float c, float d) {
  float x = c - a, y = d - b;
  if (x == 0)
    return y > 0 ? 270 : y < 0 ? 90 : 0;
  float r = rt_atan2d(-y, x);
  if (r < 0)
    r += 360;
  return r >= 360 ? 0 : r;
}
float make_color_hsv(float h, float s, float v) {
  h = clamp(h, 0, 255) * 6 / 255;
  s = clamp(s, 0, 255) / 255;
  v = clamp(v, 0, 255);
  int i = (int)h;
  float f = h - i;
  if (i >= 6)
    i = 0;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  float c[6][3] = {{v, t, p}, {q, v, p}, {p, v, t}, {p, q, v}, {t, p, v}, {v, p, q}};
  return (float)(iround(c[i][0]) | iround(c[i][1]) << 8 | iround(c[i][2]) << 16);
}
float merge_color(float a, float b, float t) {
  int x = (int)a, y = (int)b, o = 0;
  for (int s = 0; s < 24; s += 8) {
    float p = x >> s & 255, q = y >> s & 255;
    o |= (int)(p + (q - p) * t) << s;
  }
  return (float)o;
}
// ---- text
Str str(float v) {
  double r = std::nearbyint((double)v);
  if (r == v && std::isfinite(v) && !(v == 0 && std::signbit(v)) && r > -1e12 && r < 1e12) {
    char b[24];
    int i = sizeof b;
    b[--i] = 0;
    bool neg = r < 0;
    unsigned long long u = (unsigned long long)(neg ? -r : r);
    do {
      b[--i] = (char)('0' + u % 10);
      u /= 10;
    } while (u);
    if (neg)
      b[--i] = '-';
    return Str::copy(b + i, sizeof b - i - 1);
  }
  char b[48];
  snprintf(b, sizeof b, r == v ? "%.0f" : "%.2f", r == v ? r + 0.0 : (double)v);
  return Str::copy(b);
}
float real(const Str& s) {
  return (float)atof(s.c());
}
Str string(const Str& s) {
  return s;
}
Str chr(float c) {
  std::string o;
  int cp = (int)c;
  if (cp > 0)
    utf8Append(o, cp);
  return Str::copy(o.data(), o.size());
}
float ord(const Str& s) {
  if (!*s.c())
    return 0;
  const char* p = s.c();
  return (float)utf8Decode(p);
}
float string_length(const Str& s) {
  int n = 0;
  for (const char* p = s.c(); *p;) {
    utf8Decode(p);
    n++;
  }
  return (float)n;
}
Str string_copy(const Str& s, float a, float n) {
  int i = std::max(1, (int)a), c = (int)n;
  if (c <= 0)
    return Str();
  const char* p = s.c();
  for (int k = 1; *p && k < i; k++)
    utf8Decode(p);
  if (!*p)
    return Str();
  const char* q = p;
  while (c-- > 0 && *q)
    utf8Decode(q);
  return Str::copy(p, q - p);
}
float string_count(const Str& k, const Str& s) {
  int n = 0, l = k.len();
  if (l)
    for (const char* p = s.c(); (p = strstr(p, k.c())); p += l)
      n++;
  return (float)n;
}
template <class F> static Str mapped(const Str& s, F f) {
  std::string o;
  for (const char* p = s.c(); *p; p++)
    f(o, *p);
  return Str::copy(o.data(), o.size());
}
Str string_digits(const Str& s) {
  return mapped(s, [](std::string& o, char c) {
    if (c >= '0' && c <= '9')
      o += c;
  });
}
int utf8Decode(const char*& p) {
  const unsigned char* s = (const unsigned char*)p;
  unsigned c = *s;
  if (c < 0x80) {
    p++;
    return (int)c;
  }
  if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
    p += 2;
    return ((c & 31) << 6) | (s[1] & 63);
  }
  if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    p += 3;
    return ((c & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63);
  }
  if ((c & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
    p += 4;
    return ((c & 7) << 18) | ((s[1] & 63) << 12) | ((s[2] & 63) << 6) | (s[3] & 63);
  }
  p++;
  return c;
}
void utf8Append(std::string& o, int cp) {
  if (cp < 0x80)
    o += (char)cp;
  else if (cp < 0x800) {
    o += (char)(0xC0 | cp >> 6);
    o += (char)(0x80 | (cp & 63));
  } else if (cp < 0x10000) {
    o += (char)(0xE0 | cp >> 12);
    o += (char)(0x80 | (cp >> 6 & 63));
    o += (char)(0x80 | (cp & 63));
  } else {
    o += (char)(0xF0 | cp >> 18);
    o += (char)(0x80 | (cp >> 12 & 63));
    o += (char)(0x80 | (cp >> 6 & 63));
    o += (char)(0x80 | (cp & 63));
  }
}
static int caseCp(int c, bool upper) {
  if (c >= 'a' && c <= 'z')
    return upper ? c - 32 : c;
  if (c >= 'A' && c <= 'Z')
    return upper ? c : c + 32;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7)
    return upper ? c : c + 0x20;
  if (c >= 0xE0 && c <= 0xFE && c != 0xF7)
    return upper ? c - 0x20 : c;
  if (c >= 0x100 && c <= 0x17F && c != 0x131 && c != 0x138 && c != 0x149) {
    bool lo = c & 1;
    return upper ? (lo ? c - 1 : c) : (lo ? c : c + 1);
  }
  if (c >= 0x410 && c <= 0x42F)
    return upper ? c : c + 0x20;
  if (c >= 0x430 && c <= 0x44F)
    return upper ? c - 0x20 : c;
  if (c == 0x401)
    return upper ? c : 0x451;
  if (c == 0x451)
    return upper ? 0x401 : c;
  return c;
}
static Str caseMap(const Str& s, bool upper) {
  std::string o;
  for (const char* p = s.c(); *p;) {
    int c = utf8Decode(p);
    utf8Append(o, caseCp(c, upper));
  }
  return Str::copy(o.data(), o.size());
}
Str string_lower(const Str& s) {
  return caseMap(s, false);
}
Str string_upper(const Str& s) {
  return caseMap(s, true);
}
Str string_replace(const Str& s, const Str& a, const Str& b) {
  const char* f = a.len() ? strstr(s.c(), a.c()) : nullptr;
  if (!f)
    return s;
  return Str::copy(s.c(), f - s.c()) + b + Str::copy(f + a.len());
}
// ---- instances. byObj[o] holds o and all its descendants, oldest first
static std::vector<Instance*> live, junk;
static std::vector<uint16_t> liveObj; // liveObj: object numbers of `live`, close together in memory
std::vector<uint16_t>& rt_objs() {
  return liveObj;
}
int rt_order; // changes when places in `live` move; new ones only add at the end
static std::vector<std::vector<Instance*>> byObj, own;
static bool died; // own[o]: only o itself, same order. died: rt_sweep has something to do
int rt_listVer, rt_lookVer;
std::vector<char> rt_plain;
static inline void looks(Instance* i) {
  if (rt_plain.empty() || rt_plain[(int)i->object_index])
    rt_lookVer++;
}
void rt_looks(Instance* i) {
  looks(i);
}
static void redraw() {
  rt_listVer++;
  rt_lookVer++;
}
static std::unordered_map<int, Instance*> byId;
typedef void (*Fn)(Instance*, Instance*);
struct Ev {
  int key;
  Fn fn;
};
static std::vector<std::vector<Ev>> evs; // per object, sorted by key
static std::vector<Fn> common[5];        // the events run every frame: step 0-2, draw, animation end
static int nextId = 100001;
__attribute__((weak)) void stillDrop(Instance*, bool) {
}
__attribute__((weak)) void stillReset() {
}
__attribute__((weak)) void stillNew(Instance*) {
} // the engine's map of things that do not move (engine.cpp)
void InstanceBase::stir() {
  stillDrop((Instance*)this, false);
}
void* rt_drawOf(int obj) {
  return (void*)common[3][obj];
}
static inline int commonAt(int t, int s) {
  return t == 3 && s < 3 ? s : t == 8 && !s ? 3 : t == 7 && s == 7 ? 4 : -1;
}
static void setup() {
  if (!byObj.empty())
    return;
  byObj.resize(NOBJECTS);
  own.resize(NOBJECTS);
  evs.resize(NOBJECTS);
  for (auto& c : common)
    c.assign(NOBJECTS, nullptr);
  for (int i = 0; i < NEVENTS; i++) {
    auto& e = EVENTS[i];
    auto& v = evs[e.obj];
    int k = e.type << 16 | e.sub;
    auto at = std::lower_bound(v.begin(), v.end(), k, [](const Ev& a, int b) {
      return a.key < b;
    });
    if (at != v.end() && at->key == k)
      at->fn = e.fn;
    else
      v.insert(at, {k, e.fn});
    int c = commonAt(e.type, e.sub);
    if (c >= 0)
      common[c][e.obj] = e.fn;
  }
}
void (*rt_profile)(int obj, int type, bool enter);
void (*rt_event_hook)(Instance*, int, int); // tests record events instead of running them
bool rt_trace;
uint32_t rt_lastObj, rt_lastEv;
bool rt_event(Instance* s, Instance* o, int type, int sub) {
  if (rt_event_hook) {
    rt_event_hook(s, type, sub);
    return true;
  }
  Fn fn = nullptr;
  int c = commonAt(type, sub), ob = (int)s->object_index;
  if (rt_trace)
    rt_lastObj = (uint32_t)ob, rt_lastEv = (uint32_t)(type << 8 | sub);
  if (c >= 0)
    fn = common[c][ob];
  else {
    auto& v = evs[ob];
    int k = type << 16 | sub;
    auto at = std::lower_bound(v.begin(), v.end(), k, [](const Ev& a, int b) {
      return a.key < b;
    });
    if (at != v.end() && at->key == k)
      fn = at->fn;
  }
  if (!fn)
    return false;
  if (rt_profile)
    rt_profile((int)s->object_index, type, true);
  fn(s, o);
  if (rt_profile)
    rt_profile(0, 0, false);
  return true;
}
float event_perform(Instance* s, Instance* o, float t, float n) {
  rt_event(s, o, (int)t, (int)n);
  return 0;
}
Instance* rt_new(int obj, float x, float y) {
  setup();
  const ObjectDef& d = OBJECTS[obj];
  Instance* i = new Instance();
  i->id = (float)nextId++;
  i->object_index = (float)obj;
  i->x = i->xprevious = i->xstart = x;
  i->y = i->yprevious = i->ystart = y;
  i->sprite_index = d.sprite;
  i->mask_index = d.mask;
  i->depth = (float)d.depth;
  i->solid = d.solid;
  i->visible = d.visible;
  i->persistent = d.persistent;
  redraw();
  own[obj].push_back(i);
  stillNew(i);
  live.push_back(i);
  liveObj.push_back((uint16_t)obj);
  byId[(int)i->id] = i;
  for (int o = obj; o >= 0; o = OBJECTS[o].parent)
    byObj[o].push_back(i);
  return i;
}
float instance_create(float x, float y, float o) {
  if (o < 0 || o >= NOBJECTS) {
    rt_warn("instance_create of a missing object");
    return -4;
  }
  Instance* i = rt_new((int)o, x, y);
  rt_event(i, i, 0, 0);
  return i->id;
}
float instance_destroy(Instance* s, Instance* o) {
  if (!s->dead) {
    rt_event(s, o, 1, 0);
    s->dead = true;
    died = true;
    redraw();
  }
  return 0;
}
void rt_clear() {
  redraw();
  for (auto& v : own)
    v.clear();
  rt_order++;
  stillReset();
  for (auto* i : live)
    delete i;
  live.clear();
  liveObj.clear();
  byId.clear();
  for (auto& v : byObj)
    v.clear();
  nextId = 100001;
}
std::vector<Instance*>& rt_all() {
  return live;
}
void rt_sweep() { // free destroyed instances between steps
  if (!died)
    return;
  died = false;
  redraw();
  auto gone = [](Instance* i) {
    return i->dead;
  };
  for (auto* i : live)
    if (i->dead) {
      junk.push_back(i);
      byId.erase((int)i->id);
    }
  if (junk.empty())
    return;
  for (auto* i : junk)
    stillDrop(i, true);
  rt_order++;
  live.erase(std::remove_if(live.begin(), live.end(), gone), live.end());
  liveObj.clear();
  for (auto* i : live)
    liveObj.push_back((uint16_t)i->object_index);
  static std::vector<bool> hit;
  hit.assign(NOBJECTS, false);
  for (auto* i : junk)
    for (int o = (int)i->object_index; o >= 0; o = OBJECTS[o].parent)
      hit[o] = true;
  for (int o = 0; o < NOBJECTS; o++)
    if (hit[o])
      for (auto* g : {&byObj[o], &own[o]})
        g->erase(std::remove_if(g->begin(), g->end(), gone), g->end());
  for (auto* i : junk)
    delete i;
  junk.clear();
}
void rt_set_live(const std::vector<Instance*>& v, int next) { // used by room changes and checkpoints
  setup();
  redraw();
  died = true;
  for (auto& g : own)
    g.clear();
  rt_order++;
  live = v;
  stillReset();
  for (auto* i : live)
    stillNew(i);
  liveObj.clear();
  for (auto* i : live)
    liveObj.push_back((uint16_t)i->object_index);
  byId.clear();
  for (auto& g : byObj)
    g.clear();
  if (next)
    nextId = next;
  for (auto* i : live) {
    own[(int)i->object_index].push_back(i);
    byId[(int)i->id] = i;
    for (int o = (int)i->object_index; o >= 0; o = OBJECTS[o].parent)
      byObj[o].push_back(i);
  }
}
int rt_next_id() {
  return nextId;
}
static bool ok(Instance* i) {
  return !i->dead && i->active;
}
static std::vector<Instance*>* group(int t) {
  static std::vector<Instance*> none;
  setup();
  return t == -3 ? &live : t >= 0 && t < NOBJECTS ? &byObj[t] : &none;
}
const std::vector<Instance*>& rt_own(int o) {
  setup();
  return own[o];
}
const std::vector<Instance*>& rt_group(float t) { // instances an object, id or `all` stands for
  int k = (int)t;
  if (k < 100000)
    return *group(k);
  static std::vector<Instance*> one;
  one.clear();
  auto f = byId.find(k);
  if (f != byId.end())
    one.push_back(f->second);
  return one;
}
static Instance* lookup(float target, Instance* s, Instance* o) {
  int t = (int)target;
  if (t == -1)
    return s;
  if (t == -2)
    return o;
  if (t >= 100000) {
    auto f = byId.find(t);
    return f != byId.end() && ok(f->second) ? f->second : nullptr;
  }
  for (auto* i : *group(t))
    if (ok(i))
      return i;
  return nullptr;
}
Instance* find_inst(float t, Instance* s, Instance* o) {
  Instance* i = lookup(t, s, o);
  if (i)
    return i;
  static Instance* blank = new Instance();
  *blank = Instance();
  blank->id = -4;
  blank->dead = true;
  char m[128];
  snprintf(m, sizeof m, "%s read from missing %s", s ? OBJECTS[(int)s->object_index].name : "?",
           t >= 0 && t < NOBJECTS ? OBJECTS[(int)t].name : "instance");
  rt_warn(m);
  return blank;
}
float instance_exists(float t) {
  return lookup(t, nullptr, nullptr) != nullptr;
}
float instance_number(float t) {
  int n = 0;
  if (t >= 100000)
    return instance_exists(t);
  for (auto* i : *group((int)t))
    n += ok(i);
  return (float)n;
}
float instance_find(float t, float n) {
  int k = (int)n;
  for (auto* i : *group((int)t))
    if (ok(i) && !k--)
      return i->id;
  return -4;
}
float instance_nearest(Instance*, Instance*, float x, float y, float t) {
  float best = 1e30f, r = -4;
  for (auto* i : *group((int)t))
    if (ok(i)) {
      float d = sqr(i->x - x) + sqr(i->y - y);
      if (d < best)
        best = d, r = i->id;
    }
  return r;
}
float instance_activate_all() {
  redraw();
  for (auto* i : live)
    i->active = true;
  return 0;
}
float instance_deactivate_all(Instance* s, Instance*, float keep) {
  redraw();
  for (auto* i : live)
    if (!(T(keep) && i == s))
      i->active = false;
  return 0;
}
float instance_deactivate_object(Instance* s, Instance* o, float t) {
  redraw();
  for (With w(t, s, o); Instance* i = w.next();)
    i->active = false;
  return 0;
}
float object_get_parent(float o) {
  return o >= 0 && o < NOBJECTS ? OBJECTS[(int)o].parent : -1;
}
static std::vector<Instance*> ws; // one shared stack: loops allocate nothing
With::With(float target, Instance* s, Instance* o) : from((int)ws.size()), at(from) {
  int t = (int)target;
  if (t < 0 && t != -3 || t >= 100000) {
    if (Instance* i = lookup(target, s, o))
      ws.push_back(i);
  } else
    for (auto* i : *group(t))
      if (ok(i))
        ws.push_back(i);
  end = (int)ws.size();
}
With::~With() {
  ws.resize(from);
}
Instance* With::next() {
  while (at < end) {
    Instance* i = ws[at++];
    if (!i->dead && (i->active || end - from == 1))
      return i;
  }
  return nullptr;
}
void InstanceBase::polar() {
  runs = true;
  speed = std::sqrt(hspeed * hspeed + vspeed * vspeed);
  if (speed)
    direction = point_direction(0, 0, hspeed, vspeed);
}
void InstanceBase::cart() {
  runs = true;
  hspeed = lengthdir_x(speed, direction);
  vspeed = lengthdir_y(speed, direction);
}
void InstanceBase::set_direction(float v) {
  direction = std::fmod(v, 360.0f);
  if (direction < 0)
    direction += 360;
  cart();
}
#define LOOKS(n)                                                                                                       \
  void InstanceBase::set_##n(float v) {                                                                                \
    if (still && v != n)                                                                                               \
      looks((Instance*)this);                                                                                          \
    n = v;                                                                                                             \
  }
LOOKS(image_index)
LOOKS(image_speed) LOOKS(image_alpha) LOOKS(image_blend)
#undef LOOKS
    void InstanceBase::set_visible(float v) {
  if (v != visible)
    redraw();
  visible = v;
}
void InstanceBase::set_depth(float v) {
  if (v != depth)
    redraw();
  depth = v;
}
float motion_add(Instance* s, Instance*, float d, float v) {
  s->hspeed += lengthdir_x(v, d);
  s->set_vspeed(s->vspeed + lengthdir_y(v, d));
  return 0;
}
// ---- lists
static std::vector<std::vector<Var>*> ls;
void rt_clear_lists() {
  for (auto* l : ls)
    delete l;
  std::vector<std::vector<Var>*>().swap(ls);
}
static std::vector<Var>* L(float i) {
  if (i >= 0 && i < (int)ls.size() && ls[(int)i])
    return ls[(int)i];
  rt_warn("missing list");
  static std::vector<Var> z;
  z.clear();
  return &z;
}
float ds_list_create() {
  for (size_t i = 0; i < ls.size(); i++)
    if (!ls[i]) {
      ls[i] = new std::vector<Var>;
      return (float)i;
    }
  ls.push_back(new std::vector<Var>);
  return (float)ls.size() - 1;
}
float ds_list_destroy(float i) {
  if (i >= 0 && i < (int)ls.size() && ls[(int)i]) {
    delete ls[(int)i];
    ls[(int)i] = nullptr;
  } else
    L(i);
  return 0;
}
float ds_list_add(float i, const Var& v) {
  L(i)->push_back(v);
  return 0;
}
float ds_list_clear(float i) {
  L(i)->clear();
  return 0;
}
float ds_list_size(float i) {
  return (float)L(i)->size();
}
float ds_list_delete(float i, float n) {
  auto* l = L(i);
  if (n >= 0 && n < l->size())
    l->erase(l->begin() + (int)n);
  return 0;
}
Var ds_list_find_value(float i, float n) {
  auto* l = L(i);
  return n >= 0 && n < l->size() ? (*l)[(int)n] : Var();
}
float ds_list_shuffle(float i) {
  auto* l = L(i);
  for (size_t n = l->size(); n > 1; n--)
    std::swap((*l)[n - 1], (*l)[rt_rand() % n]);
  return 0;
}
float ds_list_sort(float i, float up) {
  auto* l = L(i);
  bool a = T(up);
  std::stable_sort(l->begin(), l->end(), [a](const Var& p, const Var& q) {
    const Var &x = a ? p : q, &y = a ? q : p;
    if (x.isText() != y.isText())
      return y.isText();
    return x.isText() ? x.text() < y.text() : x.num() < y.num();
  });
  return 0;
}
// ---- names
float room_exists(float r) {
  return r >= 0 && r < N_room;
}
Str room_get_name(float r) {
  return room_exists(r) != 0 ? Str::copy(NAMES_room[(int)r]) : Str("<undefined>");
}
__attribute__((weak)) float sprite_exists(float r) {
  return r >= 0 && r < N_sprite;
} // the engine adds sprites made at run time
Str sprite_get_name(float r) {
  return sprite_exists(r) != 0 ? Str::copy(NAMES_sprite[(int)r]) : Str("<undefined>");
}
Str sound_get_name(float r) {
  return r >= 0 && r < N_sound ? Str::copy(NAMES_sound[(int)r]) : Str("<undefined>");
}
// ---- DLL calls (gamepad, Steam, video capture): none exist on the PSP
float external_call(std::initializer_list<Var>) {
  return 0;
}
float external_free(float) {
  return 0;
}
