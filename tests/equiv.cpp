#include "game.h"
#include "equiv.h"
#include <cstdlib>
Str locS(int, const char* en) { return Str::borrow(en); }      // translations are off in the equivalence tests: the C++ must say what the GML says
uint32_t seed; int calls; const float* NC; int nNC; const char* const* SC; int nSC;
int g_ticks; struct Limit {}; void tick() { if (++g_ticks > 3000) throw Limit(); }
static int ifs; bool ifc(bool c) { ifs++; return seed % 2 ? c != (mix(ifs * 977u + seed * 104729u) % 2 != 0) : c; }   // odd seeds flip half the branches
static const float NUM[16] = {0, 1, 2, 3, -1, 0, 1, .5f, 20, 100, 45.25f, -4, 100001, 100002, 7, .1f}; static const char* TXT[4] = {"", "a", "12", "x y"};
float unitF(uint32_t h) { uint32_t k = h >> 1; return nNC && h & 1 ? NC[k % nNC] : NUM[k % 16]; }
Str unitS(uint32_t h) { uint32_t k = h >> 1; return Str::copy(nSC && h & 1 ? SC[k % nSC] : TXT[k % 4]); }
Var unitV(uint32_t h) { return h & 1 ? Var(unitS(h >> 1)) : Var(unitF(h >> 1)); }
std::string shown(float v) { if (v != v) return "nan"; v += 0.0f; uint32_t b; memcpy(&b, &v, 4); char s[12]; snprintf(s, 12, "%08x", b); return s; }
std::string shown(const Str& s) { return std::string("\"") + s.c() + "\""; }
std::string shown(const Var& v) { return v.isText() ? shown(v.text()) : shown(v.num()); }
void call(const char* n) { putchar('\n'); if (n) { calls++; fputs(n, stdout); } }
void arg(float v) { printf(" %s", shown(v).c_str()); }
void arg(const Str& v) { printf(" %s", shown(v).c_str()); }
void arg(const Var& v) { printf(" %s", shown(v).c_str()); }
static uint32_t rh() { return mix(calls * 977u + seed * 31337u); }
float retF() { return unitF(rh()); }
Str retS() { return unitS(rh()); }
Var retV() { return unitV(rh()); }
void EngineVars::set_room(float r) { call(nullptr); printf("room %s", shown(r).c_str()); }
extern void (*rt_event_hook)(Instance*, int, int); void rt_seed(uint32_t); void rt_clear(); void rt_clear_lists(); Instance* rt_new(int, float, float); std::vector<Instance*>& rt_all(); extern int g_warnings;
static int number(Instance* i) { return (int)i->id - 100001; }
int main(int c, char** v) {
  int lo = atoi(v[1]), hi = atoi(v[2]), seeds = atoi(v[3]); g_warnings = 1000;
  rt_event_hook = [](Instance* i, int t, int s) { call(nullptr); printf("event #%d %d %d", number(i), t, s); };
  for (int k = lo; k < hi; k++) for (seed = 0; seed < (uint32_t)seeds; seed++) {
    const Test& t = TESTS[k]; NC = t.nc; nNC = t.nnc; SC = t.sc; nSC = t.nsc; g_ticks = calls = ifs = 0;
    rt_clear(); rt_clear_lists(); rt_seed(0x12345678); G = Globals(); R = EngineVars(); printf("%s", t.name);
    Visit s; s.mode = Visit::SET; globals(s);
    int m = 0; auto add = [&](int o) { Instance* i = rt_new(o, 0, 0); s.n = ++m; fields(i, s); return i; };
    Instance *a = add(t.self), *b = add(t.self); for (const short* o = t.objs; *o >= 0; o++) add(*o);
    int made = m;
    try { t.run(a, b); } catch (Limit) { call(nullptr); printf("limit"); }
    Visit d; d.mode = Visit::DUMP; char pre[16];
    for (auto* i : rt_all()) {
      int n = number(i); snprintf(pre, 16, "#%d.", n); d.pre = pre; d.n = n + 1; d.blank = n >= made;
      if (i->dead) { call(nullptr); printf("%sdead", pre); } if (!i->active) { call(nullptr); printf("%soff", pre); }
      for (int j = 0; j < 12; j++) if (i->alarm[j] != -1) { call(nullptr); printf("%salarm[%d] %s", pre, j, shown(i->alarm[j]).c_str()); }
      fields(i, d);
    }
    d.pre = ""; d.n = 0; d.blank = false; globals(d); putchar(0x1e);
  }
}
