// Full-floor speed test for a real PSP: enemy AI + floor, walls, furniture, enemies, glows, bullets, blood. Writes floor_test.log.
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <psppower.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <algorithm>
#include "ai.h"
#include "draw.h"
PSP_MODULE_INFO("HMFLOOR",0,1,0); PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER|THREAD_ATTR_VFPU); PSP_HEAP_SIZE_KB(-1024); PSP_MAIN_THREAD_STACK_SIZE_KB(256);
static World w; static PathScratch ps; static Sim s; static Scene sc;
static uint8_t arena[900<<10] __attribute__((aligned(64))), *hai,*hds; static uint32_t shot[480*272] __attribute__((aligned(64)));
enum { STEPS=600, MAXG=1200, MAXP=200 }; static uint32_t tA[STEPS],tB[STEPS],tG[STEPS],tT[STEPS]; static int bad;
static char logtx[16384]; static int logn;
static uint32_t now(){ return sceKernelGetSystemTimeLow(); }
static void out(const char* f,...){                                  // saved at once, shown at the end
  char b[256]; va_list a; va_start(a,f); vsnprintf(b,sizeof b,f,a); va_end(a); int n=strlen(b); if(logn+n<(int)sizeof logtx){ memcpy(logtx+logn,b,n+1); logn+=n; }
  SceUID fd=sceIoOpen("floor_test.log",PSP_O_WRONLY|PSP_O_CREAT|PSP_O_APPEND,0777); if(fd>=0){ sceIoWrite(fd,b,n); sceIoClose(fd); }
}
static uint8_t* load(const char* n,int* size){ SceUID fd=sceIoOpen(n,PSP_O_RDONLY,0); if(fd<0) return 0; int z=sceIoLseek32(fd,0,PSP_SEEK_END); sceIoLseek32(fd,0,PSP_SEEK_SET); uint8_t* p=(uint8_t*)memalign(64,(z+63)&~63); if(p&&sceIoRead(fd,p,z)!=z){ free(p); p=0; } sceIoClose(fd); *size=z; return p; }
static void saveShot(const char* n){ grab(shot); SceUID fd=sceIoOpen(n,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777); if(fd>=0){ sceIoWrite(fd,shot,sizeof shot); sceIoClose(fd); } }
static bool room(const char* n){
  char b[32]; int z; size_t used; if(hai) free(hai); if(hds) free(hds); hai=hds=0; uint32_t t=now();
  snprintf(b,32,"%s.hai",n); hai=load(b,&z); if(!hai||!worldLoad(w,hai,z,arena,sizeof arena,&used)){ out("%s bad\n",b); bad++; return false; }
  snprintf(b,32,"%s.hds",n); hds=load(b,&z); if(!hds||!sceneLoad(sc,hds,z)){ out("%s bad\n",b); bad++; return false; }
  sceKernelDcacheWritebackInvalidateAll(); out("%s: %d things, loaded in %.0f ms\n",n,sc.ni,(now()-t)*.001f); return true;
}
// ---- moving extras: blood that settles into the layer, and short-lived bits
struct Bit { int spr; float idx,spd,x,y,vx,vy,ang,sx,sy; uint32_t col; int life; bool settle,shadow; };
static Bit live[MAXP]; static int nlive; static Bit old[MAXG]; static int nold; static Rng rr; static int lastShots[MAXE],settled; static bool keepOld,quick;                    // quick: pictures only, for the slow software renderer in PPSSPP
static uint32_t red(float t){ return 0xff000000|(uint32_t)(255-127*t); }
static void add(int spr,float idx,float spd,float x,float y,float dir,float v,float ang,float sc1,uint32_t c,int life,bool settle,bool sh){ if(nlive<MAXP) live[nlive++]={spr,idx,spd,x,y,v*fcos(dir),-v*fsin(dir),ang,sc1,sc1,c,life,settle,sh}; }
static void kill(float x,float y){
  float d=rr.f(360); add(EBackBlunt+(rr.next()&1),rr.f(4),0,x,y,d,3,d,1,WHITE,30,true,true);
  for(int i=0;i<3;i++) add(BloodPool,1,.1f+rr.f(.3f),x+rr.f(24)-12,y+rr.f(24)-12,0,0,rr.f(360),.8f+rr.f(.4f),red(.5f),0,true,false);
  for(int i=0;i<8;i++) add(BloodSplat,0,.2f+rr.f(.05f),x+rr.f(50)-25,y+rr.f(50)-25,0,0,rr.f(360),1,red(rr.f(.1f)),0,true,false);
  for(int i=0;i<4;i++) add(Debris,rr.f(8),0,x,y,rr.f(360),1+rr.f(3),rr.f(360),1,WHITE,20,true,false);
  for(int i=0;i<4;i++) add(Squirt1+(rr.next()&1),0,.2f+rr.f(.1f),x,y,0,0,rr.f(360),1,red(rr.f(1)),0,false,false);
  for(int i=0;i<4;i++) add(BloodSmoke,0,.25f+rr.f(.1f),x,y,rr.f(360),rr.f(2),rr.f(360),.5f+rr.f(.3f),red(.3f),0,false,true);
  for(int i=0;i<6;i++) add(BloodDrop,rr.f(4),0,x,y,rr.f(360),2+rr.f(4),rr.f(360),1,red(rr.f(.5f)),18,false,true);
}
static int fr(const Bit& b){ return sc.spr[b.spr*2]+(int)b.idx%sc.spr[b.spr*2+1]; }
static void bitsStep(){
  for(int i=0;i<nlive;){ Bit& b=live[i]; b.idx+=b.spd; b.x+=b.vx; b.y+=b.vy; if(b.spr!=BulletS){ b.vx*=.93f; b.vy*=.93f; }
    bool end=b.life>0?--b.life==0:b.idx>=sc.spr[b.spr*2+1]; if(!end){ i++; continue; }
    if(b.settle){ b.idx=b.life==0&&b.spd>0?sc.spr[b.spr*2+1]-1:b.idx; settled++; if(keepOld){ if(nold<MAXG) old[nold++]=b; } else stamp(fr(b),b.x,b.y,b.ang,b.sx,b.sy,b.col); }
    live[i]=live[--nlive]; }
}
static void bitsDraw(bool ground){ for(int i=0;i<nlive;i++){ Bit& b=live[i]; if(b.settle==ground) putSprite(b.spr,b.idx,b.x,b.y,b.ang,b.sx,b.sy,b.col,b.shadow); } }
static void scene(int i,bool people,float sway,uint32_t top){
  frameBegin(sc,floorf(s.px),floorf(s.py),sway,top);
  if(keepOld) for(int k=0;k<nold;k++){ Bit& b=old[k]; put(fr(b),b.x,b.y,b.ang,b.sx,b.sy,b.col); }
  bitsDraw(true); putStatics(sc,0,sc.front,i); bitsDraw(false);
  if(people){
    for(int k=0;k<s.n;k++){ Enemy& e=s.e[k]; float v=e.pathOn?2:fabsf(e.hs)+fabsf(e.vs),gs=(48+rr.f(6)+(e.reload>24?16:0))/54,a=e.angle; if(e.alert==0||e.alert==3) a=e.pathOn&&e.pathI<e.path.n?fatan(-(e.path.y[e.pathI]-e.y),e.path.x[e.pathI]-e.x):v>0?fatan(-e.vs,e.hs):a;
      float ix=i*v*.1f; put(sc.glow,e.x,e.y,0,gs,gs,WHITE); putSprite(ELegs,ix*2,e.x,e.y,a,1,1,WHITE,1); putSprite(EWalkM16+k%4,ix,e.x,e.y,a,1,1,WHITE,1); }
    float gs=(48+rr.f(6))/54,d=(i*2)%360; put(sc.glow,s.px,s.py,0,gs,gs,WHITE); putSprite(PLegs,i*.2f,s.px,s.py,d,1,1,WHITE,1); putSprite(PWalkM16,i*.2f,s.px,s.py,d,1,1,WHITE,1);
  }
  putStatics(sc,sc.front,sc.ni,i); putOverlay(sc); if(people) putSprite(Cursor,i*.4f,s.px+64*fcos(i*2.f),s.py-64*fsin(i*2.f),0,1,1,WHITE,1);
}
static uint32_t bgColor(int i){ float a=.5f+.5f*fcos(i*.78f),k=.75f+.25f*fsin(i*.43f); return 0xff000000|(uint32_t)(255*k)<<16|(uint32_t)(255*(1-a)*k)<<8|(uint32_t)(255*a*k); }
struct St{ float avg,p99,mx; }; static St stat(uint32_t* t){ double q=0; for(int i=0;i<STEPS;i++) q+=t[i]; std::sort(t,t+STEPS); return {(float)(q/STEPS)*.001f,t[STEPS*99/100]*.001f,t[STEPS-1]*.001f}; }
static void start(int n,int force){ simInit(s,&w,FAST,n,&ps); s.force=force; nlive=nold=settled=0; rr.s=4242; memset(lastShots,0,sizeof lastShots); layerClear(sc); }
static void logic(int i,int every){
  simStep(s); for(int k=0;k<s.n;k++) if(s.e[k].shots!=lastShots[k]){ lastShots[k]=s.e[k].shots; Enemy& e=s.e[k]; add(BulletS,rr.f(4),.5f,e.x,e.y,e.angle,12,e.angle,1,0xffc0ffff,30,false,false); }
  if(every&&s.n&&i%every==every/2){ Enemy& e=s.e[(i/every)%s.n]; kill(e.x,e.y); } bitsStep();
}
static void run(const char* name,int n,int force,int every,int preold,bool b32,bool oldway,const char* pic,int cell=32,int part=7){
  if(quick&&!pic) return; start(n,force); cellSize=cell; parts=part; keepOld=oldway; cullOff=oldway; gfxInit(sc,b32); int q=0,b=0,over=0,mq=0;
  for(int i=0;i<preold;i++){ Bit t={(i%6)?(int)BloodSplat:(int)EBackBlunt,(i%6)?7.f:rr.f(4),0,rr.f(sc.W),rr.f(sc.H),0,0,rr.f(360),1,1,(i%6)?red(rr.f(.1f)):WHITE,0,true,false}; if(oldway){ if(nold<MAXG) old[nold++]=t; } else { stamp(fr(t),t.x,t.y,t.ang,1,1,t.col); if(i%200==199){ frameBegin(sc,0,0,0,0xff000000); frameEnd(sc,false); } } }
  for(int i=0;i<STEPS;i++){
    uint32_t a=now(); logic(i,every); uint32_t c=now(); scene(i,true,1.2f*fsin(i*2.f),bgColor(i)); uint32_t d=now();
    if(oldway) frameEndOld(sc,false); else frameEnd(sc,false); uint32_t e=now(); tA[i]=c-a; tB[i]=d-c; tG[i]=e-d; tT[i]=e-a; q+=ds.quads; b+=ds.batches; if(ds.quads>mq) mq=ds.quads; over+=e-a>16683;
    if(pic&&i==400){ saveShot(pic); if(quick) break; }
  }
  gfxEnd(); cullOff=keepOld=false; cellSize=32; parts=7; St A=stat(tA),B=stat(tB),V=stat(tG),T=stat(tT);
  out("%-22s %2d: total avg %5.2f 99%% %5.2f max %5.2f | game %.2f/%.2f prep %.2f/%.2f draw %.2f/%.2f | quads %d/%d calls %d settled %d late %d\n",name,n,T.avg,T.p99,T.mx,A.avg,A.p99,B.avg,B.p99,V.avg,V.p99,q/STEPS,mq,b/STEPS,settled+preold,over);
}
static void still(int r){                                             // for comparing with the Mac reference picture
  start(0,0); gfxInit(sc,true); static const float P[2][2]={{250,140},{560,420}}; char nm[24];
  for(int k=0;k<2;k++){ s.px=P[k][0]; s.py=P[k][1]; for(int i=0;i<2;i++){ frameBegin(sc,s.px,s.py,0,0xff000000); putStatics(sc,0,sc.front,-1); putStatics(sc,sc.front,sc.ni,-1); putOverlay(sc); frameEnd(sc,true); } snprintf(nm,24,"still%d%d.raw",r,k); saveShot(nm); }
  for(int m=0;m<2;m++){                                               // 40 marks stamped into the layer must look the same as 40 drawn directly
    rr.s=99; layerClear(sc); s.px=s.py=256; Bit q[40]; for(int i=0;i<40;i++) q[i]={i%4?(int)BloodSplat:(int)EBackBlunt,(float)(i%4),0,60+rr.f(400),130+rr.f(250),0,0,rr.f(360),1,1,i%4?red(.05f):WHITE,0,true,false};
    if(m) for(int i=0;i<40;i++) stamp(fr(q[i]),q[i].x,q[i].y,q[i].ang,1,1,q[i].col);
    frameBegin(sc,256,256,0,0xff000000); if(!m){ for(int i=0;i<40;i++) put(fr(q[i]),q[i].x,q[i].y,q[i].ang,1,1,q[i].col); put(sc.glow,256,256,0,1,1,WHITE); } else put(sc.glow,256,256,0,1,1,WHITE); frameEnd(sc,true); snprintf(nm,24,"stamp%d%d.raw",r,m); saveShot(nm); }
  gfxEnd();
}
int main(){
  scePowerSetClockFrequency(333,333,166); sceIoRemove("floor_test.log"); { SceUID f=sceIoOpen("quick",PSP_O_RDONLY,0); if(f>=0){ quick=true; sceIoClose(f); } } out("Hotline full-floor test  CPU %d MHz  bus %d  fw %08x  (ms per step, budget 16.68)\n",scePowerGetCpuClockFrequency(),scePowerGetBusClockFrequency(),sceKernelDevkitVersion());
  static const char* RN[2]={"rmHouse3Basement","rmHighballer"};
  for(int r=0;r<2;r++) if(room(RN[r])){ still(r);
    const char* a=r?"action1.raw":"action0.raw"; const char* f=r?"fight1.raw":"fight0.raw";
    run("normal, blocks 256",18,0,60,300,true,false,0,256); run("normal, cells 64",18,0,60,300,true,false,0,64); run("normal, cells 32",18,0,60,300,true,false,a,32); run("normal, cells 16",18,0,60,300,true,false,0,16);
    run("massacre, cells 64",30,1,10,1000,true,false,0,64); run("massacre, cells 32",30,1,10,1000,true,false,f,32); run("massacre, cells 16",30,1,10,1000,true,false,0,16); run("massacre 16-bit, 32",30,1,10,1000,false,false,r?"fight1_16.raw":0,32);
    if(r){ run("only background",30,1,10,1000,true,false,0,32,0); run("only floor",30,1,10,1000,true,false,0,32,1); run("only blood layer",30,1,10,1000,true,false,0,32,2); run("only sprites",30,1,10,1000,true,false,0,32,4); } }
  SceCtrlData c; int late=0,n=0; if(hds&&!quick){                              // real-time demo, locked to the screen
    start(30,1); gfxInit(sc,true); sceDisplayWaitVblankStart(); int v0=sceDisplayGetVcount(); for(;n<1200;n++){ logic(n,10); scene(n,true,1.2f*fsin(n*2.f),bgColor(n)); frameEnd(sc,true); sceCtrlPeekBufferPositive(&c,1); if((c.Buttons&PSP_CTRL_START)&&n>60){ n++; break; } }
    late=sceDisplayGetVcount()-v0-n; gfxEnd(); out("live massacre demo: %d frames, %d missed\n",n,late); }
  out("FINISHED, %d problems\n",bad);
  pspDebugScreenInit(); pspDebugScreenPrintf("%s\nPress X to exit\n",logtx); do{ sceCtrlReadBufferPositive(&c,1); sceDisplayWaitVblankStart(); }while(!(c.Buttons&PSP_CTRL_CROSS)); sceKernelExitGame(); return 0;
}
