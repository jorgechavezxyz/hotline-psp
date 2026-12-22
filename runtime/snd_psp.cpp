// Sound on the PSP: one thread mixes and plays, one keeps decoded music ready. The MP3 decoding itself runs on the Media Engine (Sony's sceMp3).
// Both threads use fixed memory only: they must not share the allocator with the game.
#ifdef __PSP__
#include "psp.h"
#include "sound.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <pspaudio.h>
#include <pspkernel.h>
#include <pspmp3.h>
#include <psputility.h>
void pspLog(const char* f, ...); static char dir_[200]; static short* rec; static int recMax; static volatile int recLen;
static volatile unsigned mixTime, mixWorst, mixCount, gaps; static volatile int outFail; constexpr int BLOCK = 512;
static int player(SceSize, void*) {
  static int16_t buf[2][BLOCK * 2] __attribute__((aligned(64))); int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO); if (ch < 0) { pspLog("sound: no channel (%08x)\n", ch); return 0; }
  int wrong = 0; for (int k = 0;; k ^= 1) {
    unsigned t = sceKernelGetSystemTimeLow(); sndMix(buf[k], BLOCK); t = sceKernelGetSystemTimeLow() - t; mixTime += t; mixCount++; if (t > mixWorst) mixWorst = t;
    if (rec && recLen + BLOCK <= recMax) { memcpy(rec + recLen * 2, buf[k], BLOCK * 4); recLen += BLOCK; }
    if (mixCount > 4 && sceAudioGetChannelRestLength(ch) == 0) gaps++; if (int e = sceAudioOutputBlocking(ch, PSP_AUDIO_VOLUME_MAX, buf[k]); e < 0) { outFail = e; sceKernelDelayThread(10000); if (++wrong % 50 == 0) { sceAudioChRelease(ch); int c = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO); if (c >= 0) ch = c; pspLog("sound: a new channel after %08x: %d\n", e, c); } } else wrong = 0;      // an error returns at once: without the pause nothing else would run
  }
}
// ---- music
static uint8_t in[65536 + 1472] __attribute__((aligned(64))); static uint8_t pcm[1152 * 4 * 4] __attribute__((aligned(64))); static SceUID file = -1; static int mp3 = -1; static uint32_t from; static unsigned at; static volatile bool woke; static volatile unsigned fails, loops, readWorst;
static volatile unsigned testLeft; constexpr unsigned DELAY = 1105;                                     // silence every MP3 starts with
static const char* failWhat = ""; static int failCode; static bool failed(const char* w, int c) { failWhat = w; failCode = c; return false; }
static void shut() { if (mp3 >= 0) sceMp3ReleaseMp3Handle(mp3); if (file >= 0) sceIoClose(file); mp3 = file = -1; }
static bool feed() {
  while (sceMp3CheckStreamDataNeeded(mp3) > 0) { SceUChar8* to; SceInt32 room, pos; if (int e = sceMp3GetInfoToAddStreamData(mp3, &to, &room, &pos); e < 0) return failed("stream info", e); if (room <= 0) return true;
    if (int e = sceIoLseek32(file, pos, PSP_SEEK_SET); e < 0) return failed("seek", e); unsigned t = sceKernelGetSystemTimeLow(); int n = sceIoRead(file, to, room); t = sceKernelGetSystemTimeLow() - t; if (t > readWorst) readWorst = t; if (n < 0) return failed("read", n); if (int e = sceMp3NotifyAddStreamData(mp3, n); e < 0) return failed("stream add", e); if (!n) return true; }
  return true;
}
static bool open(int song, unsigned frame) {                         // frame: where to go on after the PSP slept or a read failed
  shut(); char p[300]; snprintf(p, sizeof p, "%s/music/%s.mp3", dir_, songs[song].name); file = sceIoOpen(p, PSP_O_RDONLY, 0777); if (file < 0) return failed("file", file); int size = sceIoLseek32(file, 0, PSP_SEEK_END); from = 0; at = 0;
  if (frame && frame < songs[song].frames) {                         // frames are 522 or 523 bytes: look for the next beginning
    uint32_t guess = (uint32_t)((uint64_t)size * frame / songs[song].frames); guess = guess > 600 ? guess - 600 : 0; sceIoLseek32(file, guess, PSP_SEEK_SET); int n = sceIoRead(file, in, 4096); for (int i = 0; i + 530 < n; i++) if (in[i] == 0xff && (in[i + 1] & 0xfe) == 0xfa && (in[i + 2] & 0xfc) == 0xa0) { int l = 522 + (in[i + 2] >> 1 & 1); if (in[i + l] == 0xff && (in[i + l + 1] & 0xfe) == 0xfa) { from = guess + i; break; } }
    if (from) at = (unsigned)(((uint64_t)from * songs[song].frames + size / 2) / size) * 1152;       // which frame that is
  }
  SceMp3InitArg a; memset(&a, 0, sizeof a); a.mp3StreamStart = from; a.mp3StreamEnd = size; a.mp3Buf = in; a.mp3BufSize = sizeof in; a.pcmBuf = pcm; a.pcmBufSize = sizeof pcm;
  if ((mp3 = sceMp3ReserveMp3Handle(&a)) < 0) { failed("handle", mp3); shut(); return false; } if (!feed()) { shut(); return false; } if (int e = sceMp3Init(mp3); e < 0) { failed("init", e); shut(); return false; } sceMp3SetLoopNum(mp3, 0); return true;
}
static int music(SceSize, void*) {
  int served = 0, song = -1, bad = 0, empty = 0;
  for (;;) {
    if (musWant != served) { served = musWant; song = musSong; shut(); musPut = musGot = 0; bad = 0; if (song >= 0 && !open(song, testLeft && testLeft < songs[song].frames ? songs[song].frames - testLeft : 0)) { pspLog("music: cannot open %s: %s %08x\n", songs[song].name, failWhat, failCode); fails++; bad = 1; } asm volatile("" ::: "memory"); musServed = served; continue; }
    if (woke) { woke = false; if (song >= 0) bad = std::max(bad, 1); }
    if (song >= 0 && bad) {                                          // the card needs a moment after sleep
      if (bad > 100) { pspLog("music: giving up on %s: %s %08x\n", songs[song].name, failWhat, failCode); song = -1; continue; } unsigned f = bad > 50 ? 0 : at / 1152; if (bad == 25) { shut(); int a = sceMp3TermResource(), b = sceMp3InitResource(); pspLog("music: decoder started anew: %08x %08x\n", a, b); } sceKernelDelayThread(100000); if (musWant != served) continue; if (open(song, f)) { pspLog("music: %s again after %d tries (%s %08x)\n", songs[song].name, bad, failWhat, failCode); bad = 0; } else bad++; continue;
    }
    if (song < 0 || MUS_RING - (musPut - musGot) < 1152 * 2) { sceKernelDelayThread(5000); continue; }
    SceShort16* d = nullptr; int n = -1; if (feed() && (n = sceMp3Decode(mp3, &d)) < 0) failed("decode", n); const unsigned end = DELAY + songs[song].samples;
    if (n < 0 && (unsigned)n != 0x80671402u) { fails++; bad = 1; continue; }
    if (n > 0) empty = 0; else if (++empty > 1) { failed("nothing decoded", n); fails++; empty = 0; bad = 1; continue; }
    if (n <= 0 || at >= end) { loops++; if (from || sceMp3ResetPlayPosition(mp3) < 0) { if (!open(song, 0)) bad = 1; } at = 0; continue; }      // from the start again
    int c = n / 4; for (int i = 0; i < c; i++, at++) if (at >= DELAY && at < end) { uint32_t w = musPut & (MUS_RING - 1); musRing[w * 2] = d[i * 2]; musRing[w * 2 + 1] = d[i * 2 + 1]; asm volatile("" ::: "memory"); musPut = musPut + 1; }
  }
}
static SceUID tPlay, tMusic;      // the music thread has 32 KB of stack: Sony's decoder runs on it, and nobody knows how much that takes (our own part: 1.3 KB)
void pspSoundStart(const std::string& dir, short* record, int max) {
  snprintf(dir_, sizeof dir_, "%s", dir.c_str()); rec = record; recMax = max; if (!sndLoad(dir)) { pspLog("sound: sound.z is missing or damaged, no sound\n"); return; }
  SceUID t = tPlay = sceKernelCreateThread("sound", player, 0x10, 0x4000, PSP_THREAD_ATTR_USER, nullptr); if (t < 0 || sceKernelStartThread(t, 0, nullptr) < 0) { pspLog("sound: thread %08x\n", t); sndOn = false; return; }
  int a = sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC), b = sceUtilityLoadModule(PSP_MODULE_AV_MP3), c = sceMp3InitResource(); bool ok = b >= 0 && c >= 0; pspLog("sound: %d songs, decoder %08x %08x %08x, free memory %d KB\n", (int)songs.size(), a, b, c, (int)sceKernelTotalFreeMemSize() / 1024);
  if (!ok) songs.clear(); else if (!songs.empty()) { t = tMusic = sceKernelCreateThread("music", music, 0x12, 0x8000, PSP_THREAD_ATTR_USER, nullptr); if (t < 0 || sceKernelStartThread(t, 0, nullptr) < 0) pspLog("music: thread %08x\n", t); }
}
void pspSoundWoke() { woke = true; }
void pspSoundBreak() { if (file >= 0) sceIoClose(file); }                // test: a file from before the sleep is dead
void pspSoundEnd() {                                                 // the decoder must be idle before the program goes
  if (!sndOn || songs.empty()) return; musStop(); for (int k = 0; k < 50 && musServed != musWant; k++) sceKernelDelayThread(10000); if (musServed == musWant) sceMp3TermResource();
}
void pspSoundTest() {                                                // every song: its last 1.8 seconds and on into the beginning
  testLeft = 70; for (int i = 0; i < (int)songs.size(); i++) { unsigned l = loops, f = fails; int g = sndStat.starved; pspLog("song %d %s at sample %d", i, songs[i].name, recLen); musPlay(i); sceKernelDelayThread(3000000); pspLog(": loops %d, errors %d, late %d\n", loops - l, fails - f, sndStat.starved - g); } testLeft = 0; musStop();
}
int pspSoundRecorded() { return recLen; }
void pspSoundReport() { if (!mixCount) return; if (fails || outFail) pspLog("  sound errors: last music error %s %08x, output %08x\n", failWhat, failCode, outFail); pspLog("  sound      turned down %d times, pieces unpacked %d, unreadable %d\n", sndStat.limited, sndStat.unpacked, sndStat.bad); pspLog("  sound      %d started, up to %d at once, %d cut short, %d gaps; mixing %d us per 11.6 ms, worst %d; music late %d, errors %d, loops %d, slowest read %d ms; clipped %d; stack left %d, music %d\n", sndStat.started, sndStat.most, sndStat.stolen, gaps, mixTime / mixCount, mixWorst, sndStat.starved, fails, loops, readWorst / 1000, sndStat.clipped, sceKernelGetThreadStackFreeSize(tPlay), tMusic ? sceKernelGetThreadStackFreeSize(tMusic) : 0); mixTime = mixCount = mixWorst = readWorst = 0; sndStat.most = 0; }
#endif
