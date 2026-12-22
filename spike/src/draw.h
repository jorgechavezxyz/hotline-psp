// Floor renderer. One blend state for sprites, half-black shadows and additive glows (premultiplied alpha), so everything
// sorts freely and goes out in a few big batches. Blood and bodies are stamped into a layer once, like the original's surfaces.
#pragma once
#include <stdint.h>
enum Spr { ELegs,EWalkM16,EWalkShotgun,EWalkDouble,EWalkClub,PLegs,PWalkM16,Cursor,BloodPool,BloodSplat,Squirt1,Squirt2,BloodSmoke,BloodDrop,EBackBlunt,EBackSlashed,BulletS,Debris };
struct Frame { uint16_t page,u,v,pad; int16_t ox,oy; uint16_t w,h; };
struct Inst { uint16_t first,n; int8_t shx,shy; int16_t depth; float x,y,sx,sy,ang,speed; };
struct Over { uint16_t f; int16_t x,y; };
struct Scene {
  int W,H,cw,ch,np,nf,nspr,ni,front,nover,glow; const uint32_t *fpal,*spal; const uint8_t *floor,*page[4]; uint8_t* vpage[4];
  const Frame* fr; const uint16_t* spr; const Inst* in; const Over* ov;
};
struct DrawStats { int quads,batches,stamps; uint32_t tBuild,tGe; };
extern DrawStats ds; extern bool cullOff;
extern int cellSize;      // floor and blood are drawn in cells this big; 256 = whole blocks
extern int parts;         // for timing: 1 floor, 2 blood layer, 4 sprites
bool sceneLoad(Scene& s,uint8_t* data,int size);
void gfxInit(Scene& s,bool bits32);
void gfxEnd();
void layerClear(Scene& s);
void frameBegin(Scene& s,float camx,float camy,float viewAngle,uint32_t top);
void put(int frame,float x,float y,float ang,float sx,float sy,uint32_t color);       // color is premultiplied ABGR
void putSprite(int spr,float index,float x,float y,float ang,float sx,float sy,uint32_t color,int shadow);
void putStatics(Scene& s,int a,int b,float t);
void putOverlay(Scene& s);
void stamp(int frame,float x,float y,float ang,float sx,float sy,uint32_t color);      // into the blood layer, drawn from the next frame on
void frameEnd(Scene& s,bool vsync);
void frameEndOld(Scene& s,bool vsync);                                                 // one draw per tile and per sprite, nothing skipped
void grab(uint32_t* rgba);                                                             // last finished picture, 480x272
enum { WHITE=0xffffffffu, SHADOW=0x80000000u };
