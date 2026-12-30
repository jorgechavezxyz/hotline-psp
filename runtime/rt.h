// Base types for code translated from GML: numbers, text, arrays, instances, `with` loops.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <map>
#include <vector>
struct Instance;
#ifndef TICK
#define TICK
#define IFC(c) c
#endif
// ---- text: literals are never copied, everything else is a shared counted buffer
class Str {
  struct Buf { int refs; char s[1]; };
  const char* p = ""; Buf* b = nullptr;
  void drop() { if (b && !--b->refs) ::operator delete(b); }
public:
  Str() {}
  template <int N> Str(const char (&lit)[N]) : p(lit) {}
  Str(const Str& o) : p(o.p), b(o.b) { if (b) b->refs++; }
  Str(Str&& o) noexcept : p(o.p), b(o.b) { o.p = ""; o.b = nullptr; }
  Str& operator=(Str o) { const char* q = p; p = o.p; o.p = q; Buf* c = b; b = o.b; o.b = c; return *this; }
  ~Str() { drop(); }
  static Str copy(const char* s, size_t n) {
    Str r; if (!n) return r;
    r.b = (Buf*)::operator new(sizeof(Buf) + n); r.b->refs = 1; if (s) memcpy(r.b->s, s, n); r.b->s[n] = 0; r.p = r.b->s; return r;
  }
  static Str copy(const char* s) { return copy(s, strlen(s)); }
  static Str borrow(const char* s) { Str r; r.p = s ? s : ""; return r; }      // text that outlives the Str: a literal or the loaded language table
  const char* c() const { return p; }
  int len() const { return (int)strlen(p); }
  bool owned() const { return b != nullptr; }                         // holds memory of its own: a plain copy will not do
  friend Str operator+(const Str& a, const Str& o) {
    size_t n = strlen(a.p), m = strlen(o.p); Str r = copy(nullptr, n + m); if (n + m) { memcpy(r.b->s, a.p, n); memcpy(r.b->s + n, o.p, m); } return r;
  }
  bool operator==(const Str& o) const { return p == o.p || !strcmp(p, o.p); }
  bool operator!=(const Str& o) const { return !(*this == o); }
  bool operator<(const Str& o) const { return strcmp(p, o.p) < 0; }
  bool operator>(const Str& o) const { return o < *this; }
  bool operator<=(const Str& o) const { return !(o < *this); }
  bool operator>=(const Str& o) const { return !(*this < o); }
};
Str str(float v);             // GML string(): whole numbers plain, others with 2 decimals
inline Str str(const Str& s) { return s; }
float real(const Str& s);
Str locS(int id, const char* en);      // localized string of a literal (runtime/lang.cpp); id -1: only PSP button names in it
// ---- comparisons: Studio 1.4 treats numbers within 0.00001 as equal, and true as > 0.5
constexpr float EPS = 1e-5f;
inline bool T(float v) { return v > 0.5f; }
inline bool eq(float a, float b) { return a == b || std::fabs(a - b) <= EPS; }
inline bool lt(float a, float b) { return b - a > EPS; }
void rt_warn(const char* what);
inline float div_(float a, float b) { if (b == 0) { rt_warn("division by zero"); return 0; } return a / b; }
inline float idiv(float a, float b) { return std::trunc(div_(a, b)); }
inline float fmod_(float a, float b) { if (b == 0) { rt_warn("mod by zero"); return 0; } return std::fmod(a, b); }
#include "round.h"
inline int chk(int i, int n) { if (i >= 0 && i < n) return i; rt_warn("engine array index out of range"); return 0; }
inline float preinc(float& v) { return v += 1; }
inline float postinc(float& v) { float o = v; v += 1; return o; }
// ---- the few variables that hold both numbers and text
class Var {
  float n = 0; Str s; bool t = false;
public:
  Var() {}
  explicit Var(float v) : n(v) {}
  explicit Var(const Str& v) : s(v), t(true) {}
  Var(const Var&) = default; Var& operator=(const Var&) = default;
  bool isText() const { return t; } bool owned() const { return s.owned(); }
  float num() const { return t ? real(s) : n; }
  Str text() const { return t ? s : str(n); }
  bool operator==(const Var& o) const { return t == o.t && (t ? s == o.s : eq(n, o.n)); }
  bool operator!=(const Var& o) const { return !(*this == o); }
  friend Var operator+(const Var& a, const Var& b) {
    if (a.t != b.t) rt_warn("text + number");
    return a.t || b.t ? Var(a.text() + b.text()) : Var(a.n + b.n);
  }
};
inline bool lt(const Var& a, const Var& b) { return a.isText() && b.isText() ? a.text() < b.text() : lt(a.num(), b.num()); }
// ---- arrays grow on write; reading past the end gives 0 (GameMaker stops with an error there)
template <class V> class Arr {
  std::vector<V> d; std::map<int, V>* rows = nullptr;      // rows: 2-D entries with first index > 0 (rare)
  static int key(int i, int j) { return i * 32000 + j; }
public:
  Arr() {}
  Arr(const Arr& o) : d(o.d), rows(o.rows ? new std::map<int, V>(*o.rows) : nullptr) {}
  Arr& operator=(const Arr& o) { if (this != &o) { d = o.d; delete rows; rows = o.rows ? new std::map<int, V>(*o.rows) : nullptr; } return *this; }
  ~Arr() { delete rows; }
  V get(int i) const { if (i < 0 || i >= (int)d.size()) { rt_warn("array read out of range"); return V(); } return d[i]; }
  V get(int i, int j) const { if (!i) return get(j); if (rows) { auto f = rows->find(key(i, j)); if (f != rows->end()) return f->second; } rt_warn("array read out of range"); return V(); }
  V& at(int i) { if (i < 0 || i >= 32000) { rt_warn("array write out of range"); static V junk; return junk; } if (i >= (int)d.size()) d.resize(i + 1); return d[i]; }
  void set(const V& v, int i) { V c = v; at(i) = c; }
  void set(const V& v, int i, int j) { if (!i) { set(v, j); return; } if (!rows) rows = new std::map<int, V>; (*rows)[key(i, j)] = v; }
  void fill(const V& v) { V c = v; delete rows; rows = nullptr; d.assign(1, c); }   // plain `name = v` replaces the array
  float len() const { return (float)d.size(); }
  bool owned() const { return d.data() || rows; }
};
// ---- instances
extern std::vector<char> rt_plain;       // by object: draws only its own picture. Others can change their looks without making anything prepared wrong
void rt_looks(Instance*); extern int rt_listVer, rt_lookVer, rt_young;      // change whenever the list of what is drawn (who, depth), or the look of anything still, may have changed
template <class T> struct Pooled {                                   // new and delete that keep freed ones for the next: a restart frees and makes about 500 instances and as many blocks, and malloc takes some 10 us each on the PSP
  static void*& kept() { static void* p; return p; }
  static void* operator new(size_t n) { void*& k = kept(); if (void* p = k) { k = *(void**)p; return p; } return ::operator new(n, std::align_val_t(alignof(T) < 16 ? 16 : alignof(T))); }
  static void* operator new(size_t, void* p) { return p; }
  static void operator delete(void* p) { if (p) { *(void**)p = kept(); kept() = p; } }
};
struct alignas(64) InstanceBase {                        // 64 = one PSP cache line; the fields every loop reads come first
  float id = 0, object_index = 0, x = 0, y = 0, solid = 0, visible = 1, sprite_index = -1, mask_index = -1;
  float image_xscale = 1, image_yscale = 1, image_angle = 0, image_index = 0, image_speed = 1, depth = 0, path_index = -1;
  bool dead = false, active = true, still = false, runs = true;     // runs: speed, gravity or a path may move it at the next step      // still: on the engine's map of things that do not move, until one of the fields below is written
  struct { float x, y, xs, ys, ang, spr, mask; int l, t, r, b; bool set = false, none; signed char calm = 0; } box; int mark = 0, moves = 0;                          // moves: how often it left the map   // last bounding box and what it was made from
  float xprevious = 0, yprevious = 0, hspeed = 0, vspeed = 0, speed = 0, direction = 0, gravity = 0, gravity_direction = 270, friction = 0;
  float xstart = 0, ystart = 0, persistent = 0, image_alpha = 1, image_blend = 0xffffff;
  float path_position = 0, path_speed = 0, path_scale = 1, path_orientation = 0, path_endaction = 0;
  float alarm[12] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
#define MOVES(n) void set_##n(float v) { if (still && v != n) stir(); n = v; }
  MOVES(x) MOVES(y) MOVES(image_xscale) MOVES(image_yscale) MOVES(image_angle) MOVES(sprite_index) MOVES(mask_index)
#undef MOVES
  void set_image_index(float v), set_image_speed(float v), set_image_alpha(float v), set_image_blend(float v), set_visible(float v);      // tell the drawing code when the picture of something still changes (core.cpp)
  void stir(); void put(float X, float Y) { if (still && (X != x || Y != y)) stir(); x = X; y = Y; }
  void set_hspeed(float v) { hspeed = v; polar(); }
  void set_vspeed(float v) { vspeed = v; polar(); }
  void set_speed(float v) { speed = v; cart(); }
  void set_direction(float v);
  void set_depth(float v);
  void polar(); void cart();
  float bbox_left(), bbox_right(), bbox_top(), bbox_bottom(), sprite_width(), sprite_height(), sprite_xoffset(), sprite_yoffset(), image_number();
};
struct With {                                            // instances matched when the loop starts; destroyed ones are skipped
  With(float target, Instance* self, Instance* other); ~With();
  With(const With&) = delete;
  Instance* next();
private: int from, at, end;
};
// ---- engine variables
struct EngineVars {
#define V8(n) float n[8] = {}
  V8(view_xview); V8(view_yview); V8(view_wview); V8(view_hview); V8(view_xport); V8(view_yport); V8(view_wport); V8(view_hport); V8(view_angle); V8(view_visible); V8(view_object); V8(view_hborder); V8(view_vborder);
  V8(background_visible); V8(background_index); V8(background_x); V8(background_y); V8(background_xscale); V8(background_yscale); V8(background_alpha); V8(background_blend);
#undef V8
  float room = 0, room_width = 0, room_height = 0, room_speed = 60, room_persistent = 0, room_first = 0, room_last = 0, mouse_x = 0, mouse_y = 0, current_time = 0;
  float current_year = 0, current_month = 0, current_day = 0, current_hour = 0, current_minute = 0, current_second = 0, fps = 60, score = 0, lives = 0, health = 0;
  float keyboard_key = 0, keyboard_lastkey = 0, mouse_button = 0, view_enabled = 0, view_current = 0, background_showcolor = 1, background_color = 0, cursor_sprite = -1;
  Str working_directory, keyboard_string, keyboard_lastchar, room_caption;
  void set_room(float r);
};
extern EngineVars R;
struct EventDef { short obj, type, sub; void (*fn)(Instance*, Instance*); };
struct ObjectDef { const char* name; short sprite, parent, mask; int depth; bool solid, visible, persistent; };
struct CodeDef { int room, inst; void (*fn)(Instance*, Instance*); };   // inst -1: the room's own code
extern const CodeDef ROOMCODE[]; extern const EventDef EVENTS[]; extern const int NEVENTS; extern const ObjectDef OBJECTS[]; extern const int NOBJECTS;
extern const char* const NAMES_sprite[]; extern const char* const NAMES_sound[]; extern const char* const NAMES_room[];
extern const int N_sprite, N_sound, N_room;
#include "api.h"
float external_call(std::initializer_list<Var>);
uint32_t rt_rand();
template <class V> V choose(std::initializer_list<V> v) { return v.begin()[rt_rand() % v.size()]; }
