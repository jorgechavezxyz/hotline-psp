// Shared between the engine parts (rooms, collision, drawing). Translated code never sees this.
#pragma once
#include "game.h"
#include <string>
#include <vector>
struct Input;
struct Frame {
  short x, y, w, h;
  int pix, mask;
  const uint8_t* bits;
}; // crop inside the sprite; pix is for the drawing part (texOf); mask is a byte offset or -1; bits: the collision
   // mask, null until it is unpacked
struct Sprite {
  int w, h, ox, oy;
  bool prec;
  int l, t, r, b;
  std::vector<Frame> f;
};
struct Image {
  int w, h, pix;
};
struct Glyph {
  int ch, x, y, w, h, shift, offset;
  int inkTop = 0, inkBot = 0; // ink rows inside the cell (bot exclusive); empty cell: both 0
};
struct Font {
  Image img;
  int height;
  Glyph* map[256];
  std::vector<Glyph> g;
};
Glyph* fontGlyph(Font* f, int ch);
struct ViewDef {
  int visible, x, y, w, h, px, py, pw, ph, hb, vb, obj;
};
struct BgDef {
  int visible, fore, idx, x, y, ht, vt, hs, vs, stretch;
};
struct InstDef {
  int obj, colour;
  float x, y, sx, sy, rot;
};
struct Tile {
  int bg, x, y, w, h, u, v, depth, id;
  bool operator==(const Tile& o) const {
    return !memcmp(this, &o, sizeof o);
  }
};
extern bool runsStale; // runsStale: draw walls that stand still from scratch
struct Room {
  int w, h, speed, persistent, colour, showcolour, views, clear;
  ViewDef view[8];
  BgDef bg[8];
  std::vector<InstDef> inst;
  std::vector<Tile> tile;
  int at, ninst, ntile;
}; // inst and tile are read from rooms.bin on entry
extern std::vector<Sprite> sprites;
extern std::vector<Image> images;
extern std::vector<Font> fonts;
extern std::vector<int> soundLen;
extern std::vector<Room> rooms;
extern std::vector<uint8_t> masks;
extern bool smallMemory;
extern int (*rt_free)();
bool unpackRaw(const uint8_t* in, size_t n, uint8_t* out, size_t size);
bool gfxLoad(const std::string& dir);
extern std::vector<Tile> tiles;
extern int tilesVer; // tilesVer goes up whenever tiles change
extern std::map<int, bool> layerHidden;
extern Room* here;
extern int frameNo;
extern void (*rt_log)(const char*);
extern void (*rt_profile)(int obj, int type, bool enter);
bool loadPack(const char* dir);
void achLoadPack(const char* dir);
void achLoadState();
bool achStep(const Input& in);
void achDraw();
uint8_t* loadFile(const std::string& base, size_t& size);
bool readRoomData(const std::string& dir, int room, int at, void* out, size_t size);
int pauseRoomId();
void unlockAll(bool letters = false);
std::string saveText();
bool saveRestore(const std::string& text);
extern int filesVer; // progress and settings as one text; filesVer goes up when the game writes a file
// input for the coming step: keys by GameMaker code, mouse in display coordinates
struct Input {
  bool key[256] = {};
  bool button[4] = {};
  bool interact = false, attackOnly = false, pickOnly = false;
  int wheel = 0;
  float mx = 720, my = 405;
};
constexpr int DISPLAY_W = 1440, DISPLAY_H = 810, CANVAS_W = 480, CANVAS_H = 270;
void gameStart();
extern uint32_t (*rt_clock)();
extern uint32_t tLogic, tDraw; // microseconds of the last step, if a clock is set
bool gameStep(const Input& in);
void gotoRoom(int r);
uint32_t stateHash();
constexpr int SURF = 8000001;
constexpr uint32_t SURF_BITS =
    0x4a800000u | (SURF * 2 & 0x7fffff); // the first surface number, and how it looks as a float in memory
inline bool surfaceWord(uint32_t v) {
  v -= SURF_BITS;
  return v < 1u << 21 && !(v & 1);
}
inline uint32_t surfaceOf(uint32_t v) {
  return (v - SURF_BITS) / 2;
}
void surfaceNames(const void* p, size_t n,
                  std::vector<uint32_t>& out); // every number in this memory that could name a surface
void surfaceSweep(const std::vector<uint32_t>& names, const std::vector<uint32_t>& active);
int surfaceCount();
int gfxGiveBack(); // free the surfaces not named
void drawFrame();
const uint32_t* canvas();
void gfxMouse();
void gfxDropShot();
int spriteFrames(float s);
void soundTick();
extern const Input* input;
extern Input before;
std::vector<Instance*>& rt_all();
std::vector<uint16_t>& rt_objs();
const std::vector<Instance*>& rt_own(int obj);
const std::vector<Instance*>& rt_group(float t);
Instance* rt_new(int, float, float);
bool rt_event(Instance*, Instance*, int, int);
void* rt_drawOf(int obj);
void rt_sweep();
void rt_set_live(const std::vector<Instance*>&, int next);
int rt_next_id();
void rt_seed(uint32_t);
extern uint32_t rs;
extern std::map<std::string, std::string> files; // save data, kept in memory
extern bool rt_trace;
extern uint32_t rt_lastObj, rt_lastEv; // PSP trace mode: the event being run
