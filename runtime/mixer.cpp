// Sound: unpacks and mixes the effects, and lays the decoded music over them. Shared by the Mac and the PSP. The game only leaves messages here,
// another thread calls sndMix. Whole numbers only in sndMix: on the PSP new threads stop on odd float values. The game never asks this file anything, so replays do not depend on it.
#include "engine.h"
#include "sound.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <zlib.h>
struct Snd { uint32_t at, n, ch, vol; }; static uint8_t* data; static const Snd* snds; static int nSnd;      // at: its first piece
// A sound is stored in pieces of 4 KB, each compressed on its own. With enough memory all are unpacked at the start (whole); a PSP-1000 unpacks a piece when it is played and keeps the last KEEP
constexpr int PIECE = 4096, KEEP = 64; static const uint32_t* pieceAt; static const uint8_t* packed; static uint8_t *whole, *kept; static short* slotOf; static int slotPiece[KEEP]; static unsigned slotUsed[KEEP], slotClock;
static bool unpackPiece(int k, uint8_t* out) {                       // called by the sound thread: whole numbers and fixed memory only
  static uint64_t pool[2048]; static size_t used; static z_stream z; static bool made;
  if (!made) { z.zalloc = [](void*, uInt n, uInt s) -> void* { size_t b = ((size_t)n * s + 15) & ~(size_t)15; if (used + b > sizeof pool) return nullptr; void* p = (char*)pool + used; used += b; return p; }; z.zfree = [](void*, void*) {}; if (inflateInit2(&z, -15) != Z_OK) return false; made = true; } else inflateReset(&z);
  z.next_in = (Bytef*)packed + pieceAt[k]; z.avail_in = pieceAt[k + 1] - pieceAt[k]; z.next_out = out; z.avail_out = PIECE; return inflate(&z, Z_FINISH) == Z_STREAM_END;
}
static const uint8_t* piece(int k) {
  if (whole) return whole + (size_t)k * PIECE; int s = slotOf[k];
  if (s < 0) { s = 0; for (int i = 1; i < KEEP; i++) if (slotUsed[i] < slotUsed[s]) s = i; if (slotPiece[s] >= 0) slotOf[slotPiece[s]] = -1; slotPiece[s] = k; slotOf[k] = (short)s; sndStat.unpacked++; if (!unpackPiece(k, kept + s * PIECE)) { memset(kept + s * PIECE, 0, PIECE); sndStat.bad++; } }
  slotUsed[s] = ++slotClock; return kept + s * PIECE;
}
struct Msg { int op, handle, sound, loop, gain; }; static Msg ring[128]; static volatile unsigned put_, got_;
struct Voice { int handle, sound; int first; uint32_t at, n; int ch, loop, gain, p[2], i[2]; bool on; }; static Voice voice[24];
SndStat sndStat; bool sndOn; int16_t musRing[MUS_RING * 2] __attribute__((aligned(64))); volatile uint32_t musPut, musGot; volatile int musWant, musServed, musGain = 4096; volatile int musSong = -1;
std::vector<Song> songs;
bool sndLoad(const std::string& dir) {
  size_t size; data = loadFile(dir + "/sound", size); if (!data || size < 8 || memcmp(data, "HMS2", 4)) { free(data); data = nullptr; return false; } nSnd = *(int*)(data + 4); int nPiece = *(int*)(data + 8); snds = (const Snd*)(data + 12); pieceAt = (const uint32_t*)(snds + nSnd); packed = (const uint8_t*)(pieceAt + nPiece + 1);
  auto no = [&] { free(whole); whole = nullptr; free(kept); kept = nullptr; free(slotOf); slotOf = nullptr; free(data); data = nullptr; snds = nullptr; nSnd = 0; return false; }; if (12 + (size_t)nSnd * 16 + (size_t)(nPiece + 1) * 4 > size || packed + pieceAt[nPiece] > data + size) return no(); for (int i = 0; i < nSnd; i++) if (snds[i].at + ((snds[i].n * snds[i].ch + 1) / 2 + PIECE - 1) / PIECE > (uint32_t)nPiece) return no();
  if (!smallMemory && (whole = (uint8_t*)malloc((size_t)nPiece * PIECE))) { for (int k = 0; k < nPiece; k++) if (!unpackPiece(k, whole + (size_t)k * PIECE)) return no(); size_t h = (const uint8_t*)pieceAt - data; if (void* p = realloc(data, h)) data = (uint8_t*)p, snds = (const Snd*)(data + 12); pieceAt = nullptr; }
  else { kept = (uint8_t*)malloc(KEEP * PIECE); slotOf = (short*)malloc(nPiece * 2); if (!kept || !slotOf) return no(); memset(slotOf, -1, nPiece * 2); for (int& p : slotPiece) p = -1; }
  if (FILE* f = fopen((dir + "/music/songs.txt").c_str(), "r")) { Song s; while (fscanf(f, "%63s %u %u", s.name, &s.samples, &s.frames) == 3) songs.push_back(s); fclose(f); }
  return sndOn = true;
}
static void send(int op, int handle, int sound, int loop, int gain) { if (!sndOn || put_ - got_ >= 128) return; ring[put_ & 127] = {op, handle, sound, loop, gain}; asm volatile("" ::: "memory"); put_ = put_ + 1; }
void sndPlay(int handle, int sound, bool loop) { if (sound < nSnd) send(1, handle, sound, loop, snds ? (int)snds[sound].vol : 0); }
void sndStop(int handle) { send(2, handle, 0, 0, 0); }
void sndStopKind(int sound) { send(3, 0, sound, 0, 0); }
int songFind(const char* path) { const char* b = path; for (const char* p = path; *p; p++) if (*p == '\\' || *p == '/') b = p + 1; size_t n = strcspn(b, "."); for (size_t i = 0; i < songs.size(); i++) if (strlen(songs[i].name) == n && !strncasecmp(songs[i].name, b, n)) return (int)i; return -1; }
void musPlay(int song) { musSong = song; musWant = musWant + 1; }
void musStop() { if (musSong >= 0) musPlay(-1); }
void musVolume(float g) { musGain = g <= 0 ? 0 : g >= 1 ? 4096 : (int)(g * 4096); }
static const short STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static int delta[89][16]; static signed char next[89][8]; static bool made;
static void tables() { made = true; static const int M[8] = {-1, -1, -1, -1, 2, 4, 6, 8}; for (int i = 0; i < 89; i++) { for (int c = 0; c < 16; c++) { int s = STEP[i], q = (s >> 3) + (c & 4 ? s : 0) + (c & 2 ? s >> 1 : 0) + (c & 1 ? s >> 2 : 0); delta[i][c] = c & 8 ? -q : q; } for (int c = 0; c < 8; c++) next[i][c] = (signed char)std::max(0, std::min(88, i + M[c])); } }
static inline int unpack(int& p, int& i, int c) { int q = p + delta[i][c]; if (q > 32767) q = 32767; else if (q < -32768) q = -32768; i = next[i][c & 7]; return p = q; }
static void rewind(Voice& v) { v.at = 0; v.p[0] = v.p[1] = v.i[0] = v.i[1] = 0; }
static void start(const Msg& m) {
  Voice* b = nullptr; for (auto& v : voice) if (v.on && v.sound == m.sound && !v.at && !v.loop && !m.loop) { v.gain += m.gain; return; }      // the same sound twice in one moment: one voice, twice as loud
  for (auto& v : voice) if (!v.on) { b = &v; break; }
  if (!b) { sndStat.stolen++; for (auto& v : voice) if (!v.loop && (!b || v.at > b->at)) b = &v; if (!b) return; }                             // all busy: the one that has played longest gives way
  const Snd& s = snds[m.sound]; b->handle = m.handle; b->sound = m.sound; b->first = s.at; b->n = s.n; b->ch = s.ch; b->loop = m.loop; b->gain = m.gain; rewind(*b); b->on = s.n > 0; sndStat.started++;
}
void sndMix(int16_t* out, int n) {                                   // n stereo samples, at most SND_MAX
  static int32_t acc[SND_MAX * 2]; if (!made) tables(); memset(acc, 0, n * 8);
  while (got_ != put_) { Msg m = ring[got_ & 127]; asm volatile("" ::: "memory"); got_ = got_ + 1; if (m.op == 1) start(m); else for (auto& v : voice) if (v.on && (m.op == 2 ? v.handle == m.handle : v.sound == m.sound)) v.on = false; }
  int busy = 0;
  for (auto& v : voice) if (v.on) {
    busy++;
    for (int at = 0; at < n && v.on;) {
      const uint32_t per = v.ch == 1 ? PIECE * 2 : PIECE, in = v.at % per; const uint8_t* d = piece(v.first + v.at / per); int k = std::min({(uint32_t)(n - at), v.n - v.at, per - in}); int32_t* o = acc + at * 2; int g = v.gain, p = v.p[0], i = v.i[0];
      if (v.ch == 1) { for (int j = 0; j < k; j++) { uint32_t a = in + j; int x = unpack(p, i, d[a >> 1] >> ((a & 1) << 2) & 15) * g >> 12; o[0] += x; o[1] += x; o += 2; } }
      else { int q = v.p[1], l = v.i[1]; for (int j = 0; j < k; j++) { int b = d[in + j]; o[0] += unpack(p, i, b & 15) * g >> 12; o[1] += unpack(q, l, b >> 4) * g >> 12; o += 2; } v.p[1] = q; v.i[1] = l; }
      v.p[0] = p; v.i[0] = i; v.at += k; at += k; if (v.at >= v.n) { if (v.loop) rewind(v); else v.on = false; }
    }
  }
  sndStat.most = std::max(sndStat.most, busy);
  static int gain; int target = musGain; static bool was;
  if (musServed == musWant && musSong >= 0) {
    int have = std::min<uint32_t>(musPut - musGot, n); if (!was && have) gain = target; if (have < n && was) sndStat.starved++; was = have > 0;
    for (int j = 0; j < have; j++) { int g = gain + (target - gain) * (j + 1) / n; const int16_t* m = musRing + ((musGot + j) & (MUS_RING - 1)) * 2; acc[j * 2] += m[0] * g >> 12; acc[j * 2 + 1] += m[1] * g >> 12; }      // the volume moves smoothly
    asm volatile("" ::: "memory"); musGot = musGot + have; gain = target;
  } else was = false;
  // several loud sounds together: turn the whole mix down for a moment instead of letting it distort
  static int level = 4096; int peak = 0; for (int j = 0; j < n * 2; j++) { int x = acc[j] < 0 ? -acc[j] : acc[j]; if (x > peak) peak = x; }
  int fits = peak > 32767 ? (int)((int64_t)32767 * 4096 / peak) : 4096, from = level, to = std::min(fits, level + 4096 * n / 11025); level = to; if (from > fits) sndStat.limited++;       // back to full in a quarter of a second
  if (from == 4096 && to == 4096) { for (int j = 0; j < n * 2; j++) out[j] = (int16_t)acc[j]; return; }
  const int fall = std::min(n, 64); for (int j = 0; j < n; j++) { int g = to < from ? (j < fall ? from + (to - from) * j / fall : to) : from + (to - from) * j / n; for (int c = 0; c < 2; c++) { int x = (int)((int64_t)acc[j * 2 + c] * g >> 12); if (x > 32767) x = 32767, sndStat.clipped++; else if (x < -32768) x = -32768, sndStat.clipped++; out[j * 2 + c] = (int16_t)x; } }
}
