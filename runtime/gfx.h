// Between the shared drawing code (gfx.cpp) and what fills in the triangles (gfx_soft.cpp on the Mac, gfx_ge.cpp on the
// PSP).
#pragma once
#include "engine.h"
typedef uint32_t Px; // R lowest, A highest
struct V {
  float x, y, u, v;
  float r, g, b, a;
}; // target pixels, texture pixels, colours 0..255, alpha 0..1
struct Target {
  int w, h;
  Px clear = 0; // last clear colour, kept when pixel storage is released
};
struct Tex {
  int w = 0, h = 0;
  const void* p = nullptr;
  int kind = 0;
}; // p and kind belong to the backend; p null means no picture
extern Target* tgt;
extern int cx0, cy0, cx1, cy1; // where we draw, and the clip rectangle
extern int blend;
extern bool fog;
extern Px fogC;
extern bool paintScreen; // fog: keep the shape, replace the colour
void beTri(const V&, const V&, const V&, const Tex&);
void beQuad(const V&, const V&, const V&, const V&, const Tex&);
Tex bePicture(int pix, int w, int h);
Tex beSurface(Target*);
Target* beScreen();
Target* beCreate(int w, int h);
void beFree(Target*);
void beForget(Target*); // let go of the pixels, keep the surface (empty, clear colour)
void beAim(Target*);
void beClear(Px);
int beGrab(Target*, int x, int y, int w, int h);
void beDrop(int pix); // copy part of a target into a new picture
void beBegin();
void beEnd();
void bePresentSkip(); // present the picture already drawn when a step changed room before drawing again
void gfxPresentSkip();
void beWarmPicture(int pix); // unpack the sheets of a picture (a font) now instead of when it is first drawn
void gfxWarmFont(int font);  // unpack the sheets of one of the game's fonts, in the current language
void gfxWarmPauseFonts();    // unpin old language fonts, then unpack the pause menu's fonts
void beClearPinned();
// the runtime's own screens (achievements and their pop-up) draw with the game's fonts and textures
void gfxAchBegin();
void gfxAchEnd();
void gfxDrawIcon(int fontIdx, float x, float y, float w, float h, int tint, float alpha);
float gfxTextWidth(int fontId, const char* s);
// The credits' light. The game keeps two layers, three times the room's size, and every step lays them over each other,
// a little larger; only every ninth point is ever seen. The Mac does exactly that, smooth scaling included. The PSP
// does the same sum at the room's size, see gfx_ge.cpp. text: the surface with the names, drawn exactly (its alpha in a
// picture of its own)
struct Spot {
  int pix, w, h;
  float ox, oy, x, y, scale, angle;
  Px c;
}; // one spot of light: picture, its middle, place, size, turn, colour
void beGlowStart(Target* text);
void beGlowStop();
void beGlowStep();
void beGlowSpot(const Spot&);
void beGlowDraw(const float* m, Px tint, float al); // m as in beMeshDraw
struct Mesh;
Mesh* beMesh(const std::vector<const Tile*>&);
void beMeshFree(Mesh*); // a tile layer kept ready to draw; null: this backend draws tile by tile
void beSame(const Tex& t, const float* xy, const Px* c,
            int n); // n times the same whole picture (at most 64 px), 8 numbers and one colour each
struct Quad {
  V v[4];
  Tex t;
};
Mesh* beQuads(const std::vector<Quad>& q); // pictures kept ready to draw, in this order; null: not here
bool beTiled(const Tex& t, int fx, int fy, int w, int h, int cols, int rows, float al,
             const float* m); // a white picture repeated every w, h, first at fx, fy; m as below; kept ready between
                              // frames. false: not here, draw one by one
void beMeshDraw(
    Mesh*, const float* m, float lx, float ly, float hx,
    float hy); // m: room -> target (x = m0 x + m1 y + m2, y = m3 x + m4 y + m5); l..h: what the view can see
