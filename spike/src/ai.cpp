#include "ai.h"
#include <string.h>
#include <math.h>
static inline int iround(float v){ v+=0.5f; int i=(int)v; return i-(v<(float)i); }
static inline float absf(float v){ return v<0?-v:v; }
// Own trig, so Mac and PSP give bit-identical results.
float fsin(float d){
  d=d*(1.0f/360.0f); int k=(int)d; k-=(d<(float)k); d-=(float)k;
  float s=1; if(d>=0.5f){ d-=0.5f; s=-1; } if(d>0.25f) d=0.5f-d;
  float x=d*6.28318531f,x2=x*x; return s*x*(1+x2*(-1.0f/6+x2*(1.0f/120-x2*(1.0f/5040))));
}
float fcos(float d){ return fsin(d+90); }
float fatan(float y,float x){                 // degrees, 0..360
  float ax=absf(x),ay=absf(y); if(ax+ay==0) return 0; bool sw=ay>ax; float t=sw?ax/ay:ay/ax,t2=t*t;
  float r=t*(57.29578f+t2*(-19.0726f+t2*(11.2436f+t2*(-7.0f+t2*(3.25f-t2*0.7168f)))));
  if(sw) r=90-r; if(x<0) r=180-r; if(y<0) r=360-r; return r>=360?r-360:r;
}
static inline float pdir(float x1,float y1,float x2,float y2){ return fatan(y1-y2,x2-x1); }
static inline float pdist(float x1,float y1,float x2,float y2){ float a=x2-x1,b=y2-y1; return sqrtf(a*a+b*b); }

// ---- collision primitives: enemy box covers [p-8,p+7] around the rounded position
static inline bool hit(const Shape& s,const uint8_t* pix,int px,int py){
  int l=px-8-s.x,t=py-8-s.y; if(l>=s.w||t>=s.h||l+16<=0||t+16<=0) return false;
  if(s.full) return true;
  int x0=l<0?0:l,y0=t<0?0:t,x1=l+16>s.w?s.w:l+16,y1=t+16>s.h?s.h:t+16;
  for(int y=y0;y<y1;y++){ const uint8_t* p=pix+s.ofs+y*s.w; for(int x=x0;x<x1;x++) if(p[x]) return true; }
  return false;
}
static inline uint8_t at(const Map& m,int x,int y){
  x+=PAD; y+=PAD; if((unsigned)x>=(unsigned)m.fw||(unsigned)y>=(unsigned)m.fh) return 0;
  uint8_t c=m.coarse[(y>>3)*m.cw+(x>>3)]; return c?m.fine[y*m.fw+x]:0;
}

bool worldLoad(World& w,const uint8_t* f,size_t size,uint8_t* arena,size_t asz,size_t* used){
  if(size<24||memcmp(f,"HAI1",4)) return false; uint16_t h[8]; memcpy(h,f+4,16); uint32_t blob; memcpy(&blob,f+20,4);
  Map& m=w.map; m.serial++; m.w=h[0];m.h=h[1];m.gw=h[2];m.gh=h[3];w.ncol=h[4];m.ndoor=h[5];w.nen=h[6];m.fw=m.w+2*PAD;m.fh=m.h+2*PAD;m.cw=(m.fw+7)/8;m.ch=(m.fh+7)/8;
  const uint8_t* p=f+24; if(w.ncol>MAXCOL||m.ndoor>MAXDOOR||w.nen>64||m.gw>128||m.gh>128) return false;
  w.col=(const Shape*)p; p+=w.ncol*sizeof(Shape); memcpy(w.doorv,p,m.ndoor*4*sizeof(Shape)); p+=m.ndoor*4*sizeof(Shape);
  for(int i=0;i<w.nen;i++){ memcpy(&w.ex[i],p,4); memcpy(&w.ey[i],p+4,4); p+=8; }
  m.pix=p; p+=blob; size_t need=m.fw*m.fh+m.cw*m.ch+m.gw*m.gh*3+194; if(used)*used=need; if(need>asz) return false;
  m.fine=(uint8_t*)(((uintptr_t)arena+63)&~(uintptr_t)63); m.coarse=m.fine+m.fw*m.fh; m.grid=m.coarse+m.cw*m.ch;
  m.area=(uint16_t*)(((uintptr_t)(m.grid+m.gw*m.gh)+1)&~(uintptr_t)1); memcpy(m.grid,p,m.gw*m.gh); mapAreas(m); memset(m.fine,0,m.fw*m.fh+m.cw*m.ch);
  for(int d=0;d<m.ndoor;d++) m.door[d]=w.doorv[d][0];
  w.nSoft=w.nGlass=w.nFurn=0;
  for(int i=0;i<w.ncol;i++){
    const Shape& s=w.col[i]; w.solid[i]=(s.bits&(FIXED|SOFT|GLASS|FURN))!=0;
    if(s.bits&SOFT) w.lSoft[w.nSoft++]=i; if(s.bits&GLASS) w.lGlass[w.nGlass++]=i; if(s.bits&FURN) w.lFurn[w.nFurn++]=i;
    // every enemy position whose box touches this shape
    for(int y=s.y-7;y<=s.y+s.h+7;y++) for(int x=s.x-7;x<=s.x+s.w+7;x++)
      if(x>=-PAD&&y>=-PAD&&x<m.w+PAD&&y<m.h+PAD&&hit(s,m.pix,x,y)){ m.fine[(y+PAD)*m.fw+x+PAD]|=s.bits; m.coarse[((y+PAD)>>3)*m.cw+((x+PAD)>>3)]|=s.bits; }
  }
  for(int d=0;d<m.ndoor;d++) w.solid[MAXCOL+d]=0;
  return true;
}

// ---- ORIG: the scripts as written
static bool placeFree(World& w,int x,int y,long* t){
  for(int i=0;i<w.ncol;i++) if(w.solid[i]){ ++*t; if(hit(w.col[i],w.map.pix,x,y)) return false; }
  for(int i=0;i<w.map.ndoor;i++) if(w.solid[MAXCOL+i]){ ++*t; if(hit(w.map.door[i],w.map.pix,x,y)) return false; }
  return true;
}
static bool placeMeeting(World& w,int x,int y,int cls,long* t){
  for(int i=0;i<w.ncol;i++) if(w.col[i].bits&cls){ ++*t; if(hit(w.col[i],w.map.pix,x,y)) return true; }
  return false;
}
static bool meetDoor(World& w,int x,int y,long* t){
  for(int i=0;i<w.map.ndoor;i++){ ++*t; if(hit(w.map.door[i],w.map.pix,x,y)) return true; } return false;
}
static void solidSet(World& w,int soft,int glass){
  for(int i=0;i<w.nSoft;i++) w.solid[w.lSoft[i]]=soft; for(int i=0;i<w.nGlass;i++) w.solid[w.lGlass[i]]=glass;
}
static void steps(float x,float y,float tx,float ty,float step,float* dx,float* dy){
  float d=pdir(x,y,tx,ty); *dx=step*fcos(d); *dy=-step*fsin(d);
}
int lookOrig(World& w,float x,float y,float tx,float ty,float step,long* t){   // scrLook
  float dx,dy; steps(x,y,tx,ty,step,&dx,&dy); int check=0,stop=0,n=iround((pdist(x,y,tx,ty)-8)*(1/step));
  for(int i=0;i<w.nFurn;i++) w.solid[w.lFurn[i]]=0;
  for(int i=0;i<w.map.ndoor;i++) w.solid[MAXCOL+i]=1;
  solidSet(w,0,0); solidSet(w,1,0);
  for(int i=0;i<n;i++){
    if(!stop){
      int ix=iround(x),iy=iround(y);
      if(placeMeeting(w,ix,iy,GLASS,t)||placeMeeting(w,ix,iy,FURN,t)){ if(!check) check=2; }
      if(!placeFree(w,ix,iy,t)){ check=1; stop=1; }
    }
    x+=dx; y+=dy;
  }
  solidSet(w,0,0); solidSet(w,1,1);
  for(int i=0;i<w.nFurn;i++) w.solid[w.lFurn[i]]=1;
  for(int i=0;i<w.map.ndoor;i++) w.solid[MAXCOL+i]=0;
  return check;
}
int lineOrig(World& w,float x,float y,float tx,float ty,float step,int c1,int c2,long* t){ // scrCollisionLineExt(..,c1,objDoorV,c2)
  float dx,dy; steps(x,y,tx,ty,step,&dx,&dy); float d=pdist(x,y,tx,ty); int n=d>0?iround(d/step):0,test=0;
  for(int i=0;i<n;i++){ x+=dx; y+=dy; int ix=iround(x),iy=iround(y);
    // GML `or` in this version evaluates every operand
    bool a=placeMeeting(w,ix,iy,c1,t),b=meetDoor(w,ix,iy,t),c=placeMeeting(w,ix,iy,c2,t); if(a|b|c) test=1; }
  return test;
}
bool freeOrig(World& w,float x,float y,long* t){ return placeFree(w,iround(x),iround(y),t); }

// ---- FAST
Ray lookRay(float x,float y,float tx,float ty,float step){
  Ray r; r.x=x;r.y=y; steps(x,y,tx,ty,step,&r.dx,&r.dy); r.n=iround((pdist(x,y,tx,ty)-8)*(1/step));
  r.stop=FIXED|SOFT; r.see=GLASS|FURN; r.first=1; r.brk=0; return r;
}
Ray lineRay(float x,float y,float tx,float ty,float step,int cls){
  Ray r; r.x=x;r.y=y; steps(x,y,tx,ty,step,&r.dx,&r.dy); float d=pdist(x,y,tx,ty); r.n=d>0?iround(d/step):0;
  r.stop=(uint8_t)cls; r.see=0; r.first=0; r.brk=0; return r;
}
int rayFast(const Map& m,const Ray& r){
  if(r.n<=0) return 0;
  float x=r.x,y=r.y,ex=x+r.dx*r.n,ey=y+r.dy*r.n; int near[MAXDOOR],nd=0;
  int l=(int)(x<ex?x:ex)-10,t=(int)(y<ey?y:ey)-10,R=(int)(x>ex?x:ex)+10,B=(int)(y>ey?y:ey)+10;
  for(int i=0;i<m.ndoor;i++){ const Shape& s=m.door[i]; if(s.x<=R&&s.y<=B&&s.x+s.w>=l&&s.y+s.h>=t) near[nd++]=i; }
  int check=0; if(!r.first){ x+=r.dx; y+=r.dy; }
  for(int i=0;i<r.n;i++,x+=r.dx,y+=r.dy){
    int ix=iround(x),iy=iround(y); uint8_t c=at(m,ix,iy);
    if(c&r.stop) return 1; if((c&r.see)&&!check) check=2;
    for(int k=0;k<nd;k++) if(hit(m.door[near[k]],m.pix,ix,iy)) return 1;
  }
  return check;
}
bool freeFast(const World& w,float x,float y){ return !(at(w.map,iround(x),iround(y))&(FIXED|SOFT|GLASS|FURN)); }

// ---- A* on the 16 px grid (stands in for GameMaker's mp_grid_path; same code in every mode)
void mapAreas(Map& m){                       // label 4-connected open areas; diagonal steps need both sides open, so this is exact
  static uint16_t q[MAXCELL]; int W=m.gw,H=m.gh,id=0; memset(m.area,0,W*H*2);
  for(int i=0;i<W*H;i++) if(!m.grid[i]&&!m.area[i]){
    int n=0; q[n++]=i; m.area[i]=++id;
    while(n){ int c=q[--n],x=c%W; const int k[4]={x+1<W?c+1:-1,x?c-1:-1,c+W<W*H?c+W:-1,c-W}; for(int j:k) if(j>=0&&!m.grid[j]&&!m.area[j]){ m.area[j]=id; q[n++]=j; } }
  }
}
static bool reachable(const Map& m,int sx,int sy,int gx,int gy){
  int W=m.gw,a=m.area[gy*W+gx],c=sy*W+sx; if(!m.grid[c]) return m.area[c]==a;
  return (sx+1<W&&m.area[c+1]==a)||(sx&&m.area[c-1]==a)||(sy+1<m.gh&&m.area[c+W]==a)||(sy&&m.area[c-W]==a);   // start inside a blocked cell
}
static bool canReach(const Map& m,const PathReq& r){   // same answer as findPath, without searching
  int sx=r.sx>>4,sy=r.sy>>4,gx=r.gx>>4,gy=r.gy>>4;
  if((unsigned)sx>=(unsigned)m.gw||(unsigned)sy>=(unsigned)m.gh||(unsigned)gx>=(unsigned)m.gw||(unsigned)gy>=(unsigned)m.gh||m.grid[gy*m.gw+gx]) return false;
  return reachable(m,sx,sy,gx,gy);
}
bool findPath(const Map& m,PathScratch& s,const PathReq& r,Path& out){
  out.n=0; const int W=m.gw,H=m.gh; int sx=r.sx>>4,sy=r.sy>>4,gx=r.gx>>4,gy=r.gy>>4;
  if((unsigned)sx>=(unsigned)W||(unsigned)sy>=(unsigned)H||(unsigned)gx>=(unsigned)W||(unsigned)gy>=(unsigned)H||m.grid[gy*W+gx]) return false;
  if(!reachable(m,sx,sy,gx,gy)) return false;
  if(++s.cur==0){ memset(s.c,0,sizeof s.c); s.cur=1; }
  static const int8_t DX[8]={1,-1,0,0,1,1,-1,-1},DY[8]={0,0,1,-1,1,-1,1,-1}; static const int16_t DI[8]={1,-1,128,-128,129,-127,127,-129};
  int n=0,goal=gy*128+gx,start=sy*128+sx; const uint16_t cur=s.cur;
  #define HEUR(x,y) ({int a=(x)-gx,b=(y)-gy; if(a<0)a=-a; if(b<0)b=-b; a>b?10*a+4*b:10*b+4*a;})
  #define PUSH(v) { if(n<4096){ int i=n++; uint32_t q=v; while(i){ int p=(i-1)>>1; if(s.heap[p]<=q) break; s.heap[i]=s.heap[p]; i=p; } s.heap[i]=q; } }
  s.c[start].stamp=cur; s.c[start].g=0; s.from[start]=8; PUSH(((uint32_t)HEUR(sx,sy)<<14)|start);
  while(n){
    uint32_t top=s.heap[0],q=s.heap[--n]; int i=0;
    for(;;){ int c=2*i+1; if(c>=n) break; if(c+1<n&&s.heap[c+1]<s.heap[c]) c++; if(s.heap[c]>=q) break; s.heap[i]=s.heap[c]; i=c; } s.heap[i]=q;
    int c=top&16383,x=c&127,y=c>>7,cg=s.c[c].g; if((int)(top>>14)>cg+HEUR(x,y)) continue;
    if(c==goal){
      int len=1; for(int k=c;s.from[k]<8;len++) k-=DI[s.from[k]];
      int k=c; for(int j=len-1;j>=0;j--){ if(j<MAXPATH){ out.x[j]=(k&127)*16+8; out.y[j]=(k>>7)*16+8; } if(s.from[k]<8) k-=DI[s.from[k]]; }
      out.n=len<MAXPATH?len:MAXPATH; return true;
    }
    const uint8_t* gc=m.grid+y*W+x;
    for(int d=0;d<8;d++){
      int nx=x+DX[d],ny=y+DY[d]; if((unsigned)nx>=(unsigned)W||(unsigned)ny>=(unsigned)H) continue; int dy=DY[d]*W; if(gc[dy+DX[d]]) continue;
      if(d>3&&(gc[DX[d]]||gc[dy])) continue;
      int k=c+DI[d],g=cg+(d>3?14:10); PathNode& t=s.c[k]; if(t.stamp==cur&&t.g<=g) continue;
      t.stamp=cur; t.g=g; s.from[k]=d; PUSH(((uint32_t)(g+HEUR(nx,ny))<<14)|k);
    }
  }
  return false;
}
void jobRun(Job& j,PathScratch& s){
  for(int i=0;i<j.nray;i++) j.rres[i]=(int8_t)rayFast(j.map,j.ray[i]);
  for(int i=0;i<j.npath;i++) findPath(j.map,s,j.preq[i],j.pres[i]);
}

// ---- the enemy step (objEnemy + scrERandomStep and the scripts it calls; no sprites, sound or bullets)
static int look(Sim& s,Enemy& e){
  s.looks++;
  if(s.mode==ORIG) return lookOrig(*s.w,e.x,e.y,s.px,s.py,4,&s.tests);
  if(e.seenStep==s.step+1) return e.seenRes;                                 // asked twice in one step; nobody has moved in between
  e.seenStep=s.step+1;
  if(s.mode==ASYNC&&e.rayPend==2){ e.rayPend=0; return e.seenRes=e.rayRes; }
  if(s.mode==ASYNC) s.fallback++;
  return e.seenRes=rayFast(s.w->map,lookRay(e.x,e.y,s.px,s.py,4));
}
static bool isFree(Sim& s,float x,float y){ return s.mode==ORIG?freeOrig(*s.w,x,y,&s.tests):freeFast(*s.w,x,y); }
static void setDir(Enemy& e,float d,float v){ e.hs=v*fcos(d); e.vs=-v*fsin(d); }
static float speedOf(const Enemy& e){ return sqrtf(e.hs*e.hs+e.vs*e.vs); }
static void chase(Sim& s,Enemy& e){                                          // scrChase
  s.paths++; e.pathOn=0; PathReq r; r.sx=(int16_t)e.x; r.sy=(int16_t)e.y; r.gx=(int16_t)(s.px-12+e.rng.f(24)); r.gy=(int16_t)(s.py-12+e.rng.f(24));
  if(s.mode==ASYNC){ if(!canReach(s.w->map,r)){ e.alert=0; return; } if(!e.pathPend){ int k=s.post->npath++; s.post->preq[k]=r; s.pathOwner[k]=(int8_t)(&e-s.e); e.pathPend=1; } return; }
  if(findPath(s.w->map,*s.ps,r,e.path)){ e.pathOn=1; e.pathI=0; e.hs=e.vs=0; } else e.alert=0;
}
static float rotateTo(float a,float b,float v){ float d=b-a; if(d>180)d-=360; if(d<-180)d+=360; if(absf(d)<=v) return b; a+=d>0?v:-v; return a<0?a+360:a>=360?a-360:a; }
static void chargeSearch(Sim& s,Enemy& e){                                   // scrChargeSearch: runs EVERY step
  int c=look(s,e); if(c==0){ e.alert=1; e.alertwait=10; } if(c==2) e.alert=2;
  if(c==1){ e.hs=e.vs=0; if(e.alert>0){ e.alert=3; chase(s,e); } else e.alert=0; }
}
static void shoot(Enemy& e){ if(e.reload>0) e.reload--; else { e.shots++; e.reload=30; } }
static void enemyStep(Sim& s,Enemy& e){
  World& w=*s.w; if(e.x<0) e.hs=absf(e.hs); if(e.x>w.map.w) e.hs=-absf(e.hs); if(e.y<0) e.vs=absf(e.vs); if(e.y>w.map.h) e.vs=-absf(e.vs);
  if(--e.alarm<=0){ e.alarm=60+(int)e.rng.f(60); if(!e.pathOn&&e.alert==0) setDir(e,e.rng.f(360),e.rng.f(1)>=0.5f?1:0); }
  if(s.mode==ORIG) solidSet(w,1,1);
  if(!isFree(s,e.x+e.hs*3,e.y+e.vs*3)){ if(!isFree(s,e.x+e.hs*3,e.y)) e.hs=-e.hs; if(!isFree(s,e.x,e.y+e.vs*3)) e.vs=-e.vs; }
  bool atEnd=e.pathOn&&e.pathI>=e.path.n; if(atEnd) e.pathOn=0;
  if(s.mode==ORIG) solidSet(w,0,0);
  float d=pdist(e.x,e.y,s.px,s.py);
  if(e.alert==0){                                                            // scrSearch
    if(e.checkreload>0) e.checkreload--; else {
      int c=1; if(d<220||e.pathOn||speedOf(e)>0) c=look(s,e);
      if(c==0){ if(e.alertwait==-1) e.alertwait=15; } if(c==2){ e.pathOn=0; e.alert=2; } e.checkreload=30;
    }
    if(e.alertwait>-1){ if(e.alertwait==0){ e.pathOn=0; e.alert=1; } e.alertwait--; }
  }
  if(e.alert==1){                                                            // scrCharge
    float dir=pdir(e.x,e.y,s.px,s.py);
    if(d>80){ e.hs+=0.25f*fcos(dir); e.vs-=0.25f*fsin(dir); float v=speedOf(e); if(v>3){ e.hs*=3/v; e.vs*=3/v; } e.angle=dir; }
    else { float v=speedOf(e)-0.25f; e.angle=rotateTo(e.angle,dir,10); setDir(e,e.angle,v>0?v:0); }
    shoot(e); e.checkreload=0; chargeSearch(s,e);
  }
  if(e.alert==2){                                                            // scrAim
    if(d>280) chase(s,e); else { e.hs=e.vs=0; e.angle=d>80?pdir(e.x,e.y,s.px,s.py):rotateTo(e.angle,pdir(e.x,e.y,s.px,s.py),10); shoot(e); chargeSearch(s,e); }
  }
  if(e.alert==3){                                                            // scrMeleeChaseSearch
    if(e.checkreload>0) e.checkreload--; else {
      int c=look(s,e);
      if(c==0){ e.pathOn=0; e.alert=1; setDir(e,pdir(e.x,e.y,s.px,s.py),2); }
      if(c==1&&!e.pathOn&&!e.pathPend) e.alert=0;
      if(c==2) chase(s,e); if(e.alert==0) setDir(e,e.rng.f(360),1); e.checkreload=20;
    }
    if(atEnd){ e.alert=0; }
  }
  if(s.mode==ORIG) solidSet(w,0,0);
  if(e.pathOn){                                                              // path_start(path,2,..)
    float left=2; while(left>0&&e.pathI<e.path.n){ float tx=e.path.x[e.pathI],ty=e.path.y[e.pathI],q=pdist(e.x,e.y,tx,ty);
      if(q<=left){ e.x=tx; e.y=ty; left-=q; e.pathI++; } else { e.x+=(tx-e.x)*(left/q); e.y+=(ty-e.y)*(left/q); left=0; } }
  } else { if(!(at(w.map,iround(e.x+e.hs),iround(e.y+e.vs))&FIXED)){ e.x+=e.hs; e.y+=e.vs; } }
}
void simInit(Sim& s,World* w,Mode m,int n,PathScratch* ps){
  memset(&s,0,sizeof s); s.w=w; s.mode=m; s.n=n; s.ps=ps; s.rng.s=0x1234567; ps->cur=0; memset(ps->c,0,sizeof ps->c);
  solidSet(*w,1,1);
  for(int i=0;i<n;i++){ Enemy& e=s.e[i]; int k=i%w->nen; e.x=w->ex[k]+(i/w->nen)*3; e.y=w->ey[k]; e.startx=e.x; e.starty=e.y; e.rng.s=99991u*(i+1)+7;
    e.checkreload=(int)e.rng.f(30); e.reload=15; e.alertwait=-1; e.alarm=(int)e.rng.f(100); setDir(e,e.rng.f(360),e.rng.f(1)>=0.5f?1:0); }
  s.px=w->ex[0]; s.py=w->ey[0];
}
void simStep(Sim& s){
  World& w=*s.w;
  // scripted player: walk from one enemy post to the next, never dying, so the whole floor wakes up and stays awake
  if(s.ppi>=s.pp.n){ s.pt=(s.pt+1)%w.nen; PathReq r={(int16_t)s.px,(int16_t)s.py,(int16_t)w.ex[s.pt],(int16_t)w.ey[s.pt]}; s.ppi=0; if(!findPath(w.map,*s.ps,r,s.pp)) s.pp.n=0; }
  if(s.ppi<s.pp.n){ float tx=s.pp.x[s.ppi],ty=s.pp.y[s.ppi],q=pdist(s.px,s.py,tx,ty); if(q<=2.5f){ s.px=tx; s.py=ty; s.ppi++; } else { s.px+=(tx-s.px)*(2.5f/q); s.py+=(ty-s.py)*(2.5f/q); } }
  if(s.mode==ASYNC){
    for(int i=0;i<s.n;i++){ Enemy& e=s.e[i];
      if(e.rayPend==1){ int k=s.doneRay[i]; e.rayRes=s.done->rres[k]; e.rayPend=2; }
      if(e.pathPend){ const Path& p=s.done->pres[s.donePath[i]]; e.pathPend=0;
        if(e.alert==3||e.alert==2){ if(p.n){ e.path.n=p.n; memcpy(e.path.x,p.x,p.n*2); memcpy(e.path.y,p.y,p.n*2); e.pathOn=1; e.pathI=0; e.hs=e.vs=0; } else e.alert=0; } } }
    s.post->nray=s.post->npath=0;
  }
  if(s.step%60==30&&s.n){                                                    // a bullet hit: every enemy checks line of sight at once
    Enemy& v=s.e[(s.step/60)%s.n]; float vx=v.x,vy=v.y;
    for(int i=0;i<s.n;i++){ Enemy& e=s.e[i]; s.looks++;
      int c=s.mode==ORIG?lineOrig(w,e.x,e.y,vx,vy,4,ISOLID,ISOFTH,&s.tests):rayFast(w.map,lineRay(e.x,e.y,vx,vy,4,ISOLID|ISOFTH));
      if(!c){ e.alert=2; e.checkreload=5; e.reload=10; } }
  }
  if(s.force) for(int i=0;i<s.n;i++){ Enemy& e=s.e[i]; if(e.alert==0) e.alert=1; e.checkreload=0; }   // worst case: everyone checks sight every step
  for(int i=0;i<s.n;i++) enemyStep(s,s.e[i]);
  if(s.mode==ASYNC) for(int i=0;i<s.n;i++){ Enemy& e=s.e[i];                 // ask now for what next step will need
    if(s.force||e.alert==1||e.alert==2||e.checkreload<=0){ int k=s.post->nray++; s.post->ray[k]=lookRay(e.x,e.y,s.px,s.py,4); s.rayOwner[k]=(int8_t)i; s.doneRay[i]=(int8_t)k; e.rayPend=1; } else e.rayPend=0;
    if(e.pathPend) for(int k=0;k<s.post->npath;k++) if(s.pathOwner[k]==i) s.donePath[i]=(int8_t)k; }
  s.step++;
}
uint32_t simHash(const Sim& s){
  uint32_t h=2166136261u; auto mix=[&](float f){ uint32_t u; memcpy(&u,&f,4); h=(h^u)*16777619u; };
  for(int i=0;i<s.n;i++){ mix(s.e[i].x); mix(s.e[i].y); mix((float)s.e[i].alert); mix((float)s.e[i].shots); } mix(s.px); return h;
}
