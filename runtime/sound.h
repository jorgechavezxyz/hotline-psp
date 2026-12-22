#pragma once
#include <cstdint>
#include <string>
#include <vector>
// from the game
void sndPlay(int handle, int sound, bool loop); void sndStop(int handle); void sndStopKind(int sound); int songFind(const char* path); void musPlay(int song); void musStop(); void musVolume(float g);
// from the program
struct Song { char name[64]; unsigned samples, frames; }; extern std::vector<Song> songs; extern bool sndOn;
constexpr int SND_MAX = 1024, MUS_RING = 32768;                     // decoded music waiting to be played: 0.74 s
bool sndLoad(const std::string& dir); void sndMix(int16_t* out, int n);
struct SndStat { int started, most, stolen, starved, clipped, limited, unpacked, bad; }; extern SndStat sndStat;
// the decoder's side: when musWant differs from musServed it closes the old song, empties the ring, opens musSong (-1: none) and sets musServed
extern int16_t musRing[]; extern volatile uint32_t musPut, musGot; extern volatile int musWant, musServed, musGain, musSong;
void pspSoundStart(const std::string& dir, short* record, int recordMax); void pspSoundWoke(); void pspSoundBreak(); void pspSoundEnd(); void pspSoundTest(); void pspSoundReport(); int pspSoundRecorded();
