// Enemy AI spike: the original Hotline Miami sight/chase rules with three collision back ends.
//   ORIG  scan instance lists and toggle `solid`, as the GameMaker scripts do (but compiled)
//   FAST  one lookup per sample in a precomputed "where does the 16x16 enemy box touch what" map
//   ASYNC same as FAST, but sight and path jobs are answered one step later (Media Engine)
#pragma once
#include <stdint.h>
#include <stddef.h>
enum { FIXED=1, SOFT=2, GLASS=4, FURN=8, ISOLID=16, ISHOOT=32, ISOFTH=64 };
enum Mode { ORIG, FAST, ASYNC };
enum { MAXE=32, MAXCOL=700, MAXDOOR=40, MAXCELL=128*128, MAXPATH=192, PAD=16 };   // PAD: border around the room, sight samples can overshoot by 2 px

struct Shape { int16_t x,y; uint16_t w,h; uint8_t bits,full; uint16_t pad; uint32_t ofs; };
struct Rng { uint32_t s; uint32_t next(){ s^=s<<13; s^=s>>17; s^=s<<5; return s; } float f(float m){ return (next()>>8)*(1.0f/16777216.0f)*m; } };

struct Map {                       // read-only during a step, shared by both CPUs
  int w,h,gw,gh,cw,ch,fw,fh,ndoor,serial; // serial changes with each load; fw,fh: fine map size with border
  uint8_t *fine, *coarse, *grid;   // per pixel, per 8x8 block, per 16x16 path cell
  uint16_t* area;                  // per path cell: connected area number, 0 = blocked. Rebuild (mapAreas) when grid changes
  Shape door[MAXDOOR]; const uint8_t* pix;
};
struct World {
  Map map; int ncol; const Shape* col; uint8_t solid[MAXCOL+MAXDOOR]; Shape doorv[MAXDOOR][4];
  int nen; float ex[64],ey[64];
  int lSoft[MAXCOL],nSoft,lGlass[MAXCOL],nGlass,lFurn[MAXCOL],nFurn;
};
// Sight ray: samples start+step*i. first=1 tests the start point (scrLook), else starts one step in.
struct Ray { float x,y,dx,dy; int n; uint8_t stop,see,first,brk; };
struct PathReq { int16_t sx,sy,gx,gy; };
struct alignas(64) Path { int n; int16_t x[MAXPATH], y[MAXPATH]; };
struct PathNode { uint16_t g,stamp; };   // cell index is y*128+x, so no divisions
struct PathScratch { PathNode c[MAXCELL]; uint8_t from[MAXCELL]; uint32_t heap[4096]; uint16_t cur; };

struct Job {                       // one batch for the Media Engine
  int nray,npath; uint32_t ticks; Map map; Ray ray[MAXE*2]; PathReq preq[MAXE];
  alignas(64) int8_t rres[MAXE*2]; alignas(64) Path pres[MAXE];
};
struct Enemy {
  float x,y,hs,vs,angle,startx,starty; int checkreload,reload,alert,alertwait,alarm,shots;
  int pathOn,pathI,pathPend,rayPend,rayRes,seenStep,seenRes; Rng rng; Path path;
};
struct Sim {
  World* w; Mode mode; int n,step,force; Enemy e[MAXE]; float px,py; int pt; Path pp; int ppi; Rng rng;
  long looks,tests,fallback,paths; Job* post; const Job* done; int8_t rayOwner[MAXE*2],pathOwner[MAXE];
  int8_t doneRay[MAXE],donePath[MAXE]; PathScratch* ps;
};
bool worldLoad(World& w,const uint8_t* file,size_t size,uint8_t* arena,size_t arenaSize,size_t* used);
void mapAreas(Map& m);
int  rayFast(const Map& m,const Ray& r);
bool findPath(const Map& m,PathScratch& s,const PathReq& r,Path& out);
void jobRun(Job& j,PathScratch& s);         // runs on either CPU; touches nothing but its arguments
void simInit(Sim& s,World* w,Mode m,int n,PathScratch* ps);
void simStep(Sim& s);                       // ASYNC: reads s.done, fills s.post
uint32_t simHash(const Sim& s);
int  lookOrig(World& w,float x,float y,float tx,float ty,float step,long* tests);
int  lineOrig(World& w,float x,float y,float tx,float ty,float step,int c1,int c2,long* tests);
Ray  lookRay(float x,float y,float tx,float ty,float step);
Ray  lineRay(float x,float y,float tx,float ty,float step,int cls);
bool freeOrig(World& w,float x,float y,long* tests);
bool freeFast(const World& w,float x,float y);
float fsin(float d); float fcos(float d); float fatan(float y,float x);
