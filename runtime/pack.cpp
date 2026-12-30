// Asset files (plain .bin, or .z: compressed) and the save file.
#include "engine.h"
#include <cstdio>
#include <cstdlib>
#include <zlib.h>
#ifdef __PSP__
#include <malloc.h>
static void* aligned(size_t n) { return memalign(64, n); }
#else
static void* aligned(size_t n) { void* p = nullptr; return posix_memalign(&p, 64, n) ? nullptr : p; }
#endif
// base.z holds the size and one zlib stream; without it base.bin is read as it is. The result is aligned for the graphics chip and freed with free()
uint8_t* loadFile(const std::string& base, size_t& size) {
  FILE* f = fopen((base + ".z").c_str(), "rb"); bool packed = f; if (!f) f = fopen((base + ".bin").c_str(), "rb"); if (!f) return nullptr;
  uint32_t n = 0; if (packed) { if (fread(&n, 4, 1, f) != 1) n = 0; } else { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); }
  void* out = n ? aligned((n + 63) & ~63u) : nullptr; bool ok = out; setvbuf(f, nullptr, _IONBF, 0);
  if (ok && !packed) for (size_t at = 0; ok && at < n;) { size_t k = fread((char*)out + at, 1, std::min<size_t>(n - at, 1 << 20), f); ok = k > 0; at += k; }
  if (ok && packed) {
    const int IN = 1 << 17; std::vector<uint8_t> in(IN); z_stream z{}; ok = inflateInit(&z) == Z_OK; z.next_out = (Bytef*)out; z.avail_out = n; int r = Z_OK;
    while (ok && r == Z_OK) { z.avail_in = fread(in.data(), 1, IN, f); z.next_in = in.data(); if (!z.avail_in) break; while (z.avail_in && r == Z_OK) r = inflate(&z, Z_NO_FLUSH); }
    ok = ok && r == Z_STREAM_END && z.total_out == n; inflateEnd(&z);
  }
  fclose(f); if (!ok) { free(out); return nullptr; } size = n; return (uint8_t*)out;
}
// one piece of raw deflate data whose unpacked size is known. Main thread only (it uses the allocator)
bool unpackRaw(const uint8_t* in, size_t n, uint8_t* out, size_t size) {
  static z_stream z; static bool made; if (!made) { if (inflateInit2(&z, -15) != Z_OK) return false; made = true; } else inflateReset(&z);
  z.next_in = (Bytef*)in; z.avail_in = n; z.next_out = out; z.avail_out = size; return inflate(&z, Z_FINISH) == Z_STREAM_END && !z.avail_out;
}
// rooms.z: number of rooms, then start and size of each, then the rooms, each packed on its own. Plain rooms.bin: r.at is the place
#ifdef __PSP__
#include <pspkernel.h>
constexpr int TRIES = 50; static void waitCard() { sceKernelDelayThread(100000); }      // just back from sleep the card may need a few seconds
#else
constexpr int TRIES = 2; static void waitCard() {}
#endif
bool roomsWhole(const std::string& dir) {                             // is every room in the file? A copy that stopped half way, or a missing file, must not show up hours later as an empty room
  FILE* f = fopen((dir + "/rooms.z").c_str(), "rb"); if (!f) { f = fopen((dir + "/rooms.bin").c_str(), "rb"); if (f) fclose(f); return f != nullptr; }
  uint32_t n = 0, end = 0; std::vector<uint32_t> v; bool ok = fread(&n, 4, 1, f) == 1 && n && n < 4096; if (ok) { v.resize(n * 2); ok = fread(v.data(), 8, n, f) == n; } for (size_t i = 0; ok && i < v.size(); i += 2) end = std::max(end, v[i] + v[i + 1]); fseek(f, 0, SEEK_END); ok = ok && (uint32_t)ftell(f) >= end; fclose(f); return ok;
}
bool readRoomData(const std::string& dir, int room, int at, void* out, size_t size) {
  static FILE* f; static bool packed; static std::vector<uint32_t> index;
  for (int go = 0; go < TRIES; go++) { if (go > 1) waitCard();                                  // stays open: opening is slow on a memory stick. After the PSP slept the open file may be dead: then once more from scratch
    if (!f) { packed = (f = fopen((dir + "/rooms.z").c_str(), "rb")) != nullptr; if (!f) f = fopen((dir + "/rooms.bin").c_str(), "rb"); if (!f) continue; index.clear(); }
    if (packed && index.empty()) { uint32_t n = 0; if (fread(&n, 4, 1, f) == 1 && n < 4096) { index.resize(n * 2); if (fread(index.data(), 8, n, f) != n) index.clear(); } }
    if (!packed) { if (!fseek(f, at, SEEK_SET) && fread(out, 1, size, f) == size) return true; }
    else if (room * 2 + 1 < (int)index.size()) { std::vector<uint8_t> in(index[room * 2 + 1]); uLongf n = size; if (!size) return true; if (!fseek(f, index[room * 2], SEEK_SET) && fread(in.data(), 1, in.size(), f) == in.size() && uncompress((Bytef*)out, &n, in.data(), in.size()) == Z_OK && n == size) return true; }
    fclose(f); f = nullptr;
  }
  return false;
}
// ---- the save file: the game's own small text files that hold progress and settings, in one file with a checksum
static const char* KEEP[] = {"saves.dat", "achievements.dat", "volume.dat", "layout.dat", "controls.dat", "aim.dat", "lang.dat", "achv.dat"};
static uint32_t sum(const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) h = (h ^ c) * 16777619u; return h; }
std::string saveText() { std::string s; for (auto* n : KEEP) { auto f = files.find(n); if (f == files.end()) continue; s += std::string(n) + " " + std::to_string(f->second.size()) + "\n" + f->second + "\n"; } char h[40]; snprintf(h, sizeof h, "HMSAVE1 %08x\n", (unsigned)sum(s)); return h + s; }
bool saveRestore(const std::string& t) {
  size_t e = t.find('\n'); unsigned h; if (e == std::string::npos || sscanf(t.c_str(), "HMSAVE1 %x", &h) != 1) return false; std::string s = t.substr(e + 1); if (sum(s) != h) return false;
  for (size_t at = 0; at < s.size();) { size_t l = s.find('\n', at), b = s.find(' ', at); if (l == std::string::npos || b == std::string::npos || b > l) return false; std::string n = s.substr(at, b - at); size_t k = strtoul(s.c_str() + b, nullptr, 10); if (l + 1 + k > s.size()) return false; for (auto* w : KEEP) if (n == w) files[n] = s.substr(l + 1, k); at = l + 1 + k + 1; }
  return true;
}
// tests: every chapter, mask and weapon open, as a long played game would have them
void unlockAll(bool letters) { std::string s = std::string(26, '1') + "\n" + std::string(20, '1') + "\n" + std::string(16, '1') + "\n" + std::string(16, letters ? '1' : '0') + "\n0"; for (int k = 0; k < 41; k++) s += "\n0"; files["saves.dat"] = s; }
