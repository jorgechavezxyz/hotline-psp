// Recorded input: 'HMR1', step count, then per step: mouse x y (int16), buttons, key count, room to jump to (int16, -1 none), keys;
// every 60th step is followed by the state checksum the recording machine had after it.
#pragma once
#include "engine.h"
void replayAct(int r);      // engine.cpp. A recorded step can start with: r >= 0 go to room r; -2 the enemies vanish; -3 bosses too; -4 the floors count as cleared; -10 - n the player stands on thing number n (tests that must see later floors)
struct Replay {
  std::vector<uint8_t> d; size_t at = 0; int steps = 0, n = 0;
  bool open(const char* f) { FILE* h = fopen(f, "rb"); if (!h) return false; fseek(h, 0, SEEK_END); d.resize(ftell(h)); rewind(h); bool ok = fread(d.data(), 1, d.size(), h) == d.size() && d.size() > 8 && !memcmp(d.data(), "HMR1", 4); fclose(h); if (ok) memcpy(&steps, &d[4], 4); at = 8; return ok; }
  template <class T> T get() { T v; memcpy(&v, &d[at], sizeof v); at += sizeof v; return v; }
  bool next(Input& in) { if (n >= steps) return false; n++; in = Input(); in.mx = get<int16_t>(); in.my = get<int16_t>(); int b = get<uint8_t>(), k = get<uint8_t>(), r = get<int16_t>(); for (int i = 1; i <= 3; i++) in.button[i] = b >> i & 1; while (k--) in.key[get<uint8_t>()] = true; if (r != -1) replayAct(r); return true; }
  bool check(uint32_t& want) { if (n % 60) return false; want = get<uint32_t>(); return true; }
};
struct Recorder {
  std::vector<uint8_t> d{'H', 'M', 'R', '1', 0, 0, 0, 0}; int n = 0;
  template <class T> void put(T v) { d.insert(d.end(), (uint8_t*)&v, (uint8_t*)(&v + 1)); }
  void step(const Input& in, int room) { n++; put((int16_t)in.mx); put((int16_t)in.my); int b = 0, k = 0; for (int i = 1; i <= 3; i++) b |= in.button[i] << i; for (int i = 0; i < 256; i++) k += in.key[i]; put((uint8_t)b); put((uint8_t)k); put((int16_t)room); for (int i = 0; i < 256; i++) if (in.key[i]) put((uint8_t)i); }
  void after() { if (n % 60 == 0) put(stateHash()); }
  void save(const char* f) { memcpy(&d[4], &n, 4); if (FILE* h = fopen(f, "wb")) { fwrite(d.data(), 1, d.size(), h); fclose(h); } }
};
