// Test side of tools/equiv.py: records engine calls and changed variables.
#pragma once
#include <cstdio>
#include <string>
extern uint32_t seed; extern int calls; extern const float* NC; extern int nNC; extern const char* const* SC; extern int nSC;
struct Test { const char* name; int self; const short* objs; const float* nc; int nnc; const char* const* sc; int nsc; void (*run)(Instance*, Instance*); };
extern const Test TESTS[]; extern const int NTESTS;
inline uint32_t mix(uint32_t h) { h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; return h ^ h >> 15; }
float unitF(uint32_t h); Str unitS(uint32_t h); Var unitV(uint32_t h);
inline float initF(uint32_t c) { return unitF(mix(c + seed * 7919u)); }
inline Str initS(uint32_t c) { return unitS(mix(c + seed * 7919u)); }
inline Var initV(uint32_t c) { return unitV(mix(c + seed * 7919u)); }
std::string shown(float v); std::string shown(const Str& s); std::string shown(const Var& v);
void call(const char* n); void arg(float v); void arg(const Str& s); void arg(const Var& v);
float retF(); Str retS(); Var retV();
template <class V> void show(const char* n, const V& v) { call(nullptr); printf("%s %s", n, shown(v).c_str()); }
struct Visit {
  enum { SET, DUMP } mode; const char* pre = ""; uint32_t n = 0; bool blank = false;
  template <class V> static V start(uint32_t h);
  template <class V> V first(uint32_t c, int i) { return start<V>(mix(c + n * 977u + seed * 7919u + i * 131u)); }
  void put(const char* nm, const std::string& s) { call(nullptr); printf("%s%s %s", pre, nm, s.c_str()); }
  template <class V> void operator()(const char* nm, uint32_t c, V& v) {
    if (mode == SET) { v = first<V>(c, 0); return; }
    V o = blank ? def<V>(nm) : first<V>(c, 0); if (shown(v) != shown(o)) put(nm, shown(v));
  }
  template <class V> void operator()(const char* nm, uint32_t c, Arr<V>& a) {
    if (mode == SET) { a = Arr<V>(); for (int i = 0; i < 12; i++) a.set(first<V>(c, i), i); return; }
    int old = blank ? 0 : 12, len = (int)a.len(); if (len != old) { call(nullptr); printf("%s%s len %d", pre, nm, len); }
    for (int i = 0; i < len; i++) { V o = i < old ? first<V>(c, i) : V(); if (shown(a.at(i)) != shown(o)) { call(nullptr); printf("%s%s[%d] %s", pre, nm, i, shown(a.at(i)).c_str()); } }
  }
  void eight(const char* nm, uint32_t c, float* a) {
    for (int i = 0; i < 8; i++) { float o = first<float>(c, i); if (mode == SET) a[i] = o; else if (shown(a[i]) != shown(o)) { call(nullptr); printf("%s%s[%d] %s", pre, nm, i, shown(a[i]).c_str()); } }
  }
  template <class V> V def(const char* nm);
};
template <> inline float Visit::start<float>(uint32_t h) { return unitF(h); }
template <> inline Str Visit::start<Str>(uint32_t h) { return unitS(h); }
template <> inline Var Visit::start<Var>(uint32_t h) { return unitV(h); }
template <> inline Str Visit::def<Str>(const char*) { return Str(); }
template <> inline Var Visit::def<Var>(const char*) { return Var(); }
template <> inline float Visit::def<float>(const char* n) {
  for (const char* k : {"visible", "image_speed", "image_xscale", "image_yscale", "image_alpha", "path_scale"}) if (!strcmp(n, k)) return 1;
  for (const char* k : {"sprite_index", "mask_index", "path_index"}) if (!strcmp(n, k)) return -1;
  return !strcmp(n, "gravity_direction") ? 270.0f : !strcmp(n, "image_blend") ? 16777215.0f : 0;
}
void fields(Instance*, Visit&); void globals(Visit&);
