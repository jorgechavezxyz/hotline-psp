// Enemy AI speed test for a real PSP. Writes ai_test.log next to the EBOOT.
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <psppower.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <algorithm>
#include "ai.h"
#include "me.h"
#include "expected.h"
PSP_MODULE_INFO("HMAITEST",0,1,0); PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER|THREAD_ATTR_VFPU); PSP_HEAP_SIZE_KB(-1024); PSP_MAIN_THREAD_STACK_SIZE_KB(256);
static World w; static PathScratch ps; static Sim s; static Job job[2] __attribute__((aligned(64)));
static uint8_t arena[900<<10] __attribute__((aligned(64))), file[256<<10] __attribute__((aligned(64)));
enum { STEPS=600 }; static uint32_t tStep[STEPS],tWait[STEPS]; static bool meOk; static int bad,room;
static uint32_t now(){ return sceKernelGetSystemTimeLow(); }
static void out(const char* f,...){
  char b[256]; va_list a; va_start(a,f); vsnprintf(b,sizeof b,f,a); va_end(a); pspDebugScreenPrintf("%s",b);
  SceUID fd=sceIoOpen("ai_test.log",PSP_O_WRONLY|PSP_O_CREAT|PSP_O_APPEND,0777); if(fd>=0){ sceIoWrite(fd,b,strlen(b)); sceIoClose(fd); }
}
struct St{ float avg,p99,mx; int at; }; static St stat(uint32_t* t,float k){ double q=0; int at=0; for(int i=0;i<STEPS;i++){ q+=t[i]; if(t[i]>t[at]) at=i; } std::sort(t,t+STEPS); return {(float)(q/STEPS)*k,t[STEPS*99/100]*k,t[STEPS-1]*k,at}; }
static bool run(int force,int ni,int m){
  static const int N[4]={5,10,18,30}; static const char* MN[3]={"original ","new      ","new + ME "};
  simInit(s,&w,(Mode)m,N[ni],&ps); s.force=force; job[0].nray=job[0].npath=job[1].nray=job[1].npath=0; bool pend=false;
  for(int i=0;i<STEPS;i++){
    uint32_t a=now(),b=a; 
    if(m==ASYNC){ if(pend){ if(meWait()<0){ out("ME TIMED OUT at step %d\n",i); return false; } } b=now(); s.done=&job[i&1]; s.post=&job[(i+1)&1]; }
    simStep(s);
    if(m==ASYNC){ Job& j=job[(i+1)&1]; j.map=w.map; mePost(&j); pend=true; }
    uint32_t c=now(); tStep[i]=c-b; tWait[i]=b-a;
  }
  if(pend) meWait();
  uint32_t h=simHash(s); bool ok=h==EXPECT[room][force][ni][m]; bad+=!ok; St a=stat(tStep,.001f),q=stat(tWait,.001f);
  out("%s %2d %s avg %6.3f 99%% %6.3f max %6.3f @%d %s",force?"all":"nrm",N[ni],MN[m],a.avg,a.p99,a.mx,a.at,ok?"ok":"DIFF"); if(m==ASYNC) out(" wait %.3f/%.3f",q.avg,q.mx); if(!ok) out(" got %08x",(unsigned)h); out("\n"); return true;
}
static void micro(){                                       // same batch on each CPU
  Job& j=job[0]; j.map=w.map; Rng r={777}; j.nray=MAXE*2; j.npath=8;
  for(int i=0;i<j.nray;i++){ int a=r.next()%w.nen,b=r.next()%w.nen; j.ray[i]=lookRay(w.ex[a],w.ey[a],w.ex[b]+r.f(16),w.ey[b]+r.f(16),4); }
  for(int i=0;i<8;i++){ int a=r.next()%w.nen,b=r.next()%w.nen; j.preq[i]={(int16_t)w.ex[a],(int16_t)w.ey[a],(int16_t)w.ex[b],(int16_t)w.ey[b]}; }
  uint32_t t=now(); for(int i=0;i<100;i++) jobRun(j,ps); float a=(now()-t)*.01f; static int8_t keep[MAXE*2]; memcpy(keep,j.rres,sizeof keep); int kn=0; for(int i=0;i<8;i++) kn+=j.pres[i].n;
  sceKernelDcacheWritebackInvalidateAll(); out("batch of 64 sights + 8 paths: main CPU %.0f us",a);
  if(meOk){ t=now(); bool ok=true; for(int i=0;i<100&&ok;i++){ mePost(&j); ok=meWait()>=0; } float b=(now()-t)*.01f; int mn=0; for(int i=0;i<8;i++) mn+=j.pres[i].n; bool same=ok&&!memcmp(keep,j.rres,sizeof keep)&&mn==kn;
    if(!ok) meOk=false; bad+=!same; out(", ME %.0f us incl. hand-off, results %s",b,same?"match":"DIFFER");
    if(ok){ j.nray=j.npath=0; t=now(); for(int i=0;i<200;i++){ mePost(&j); meWait(); } out(", empty hand-off %.1f us",(now()-t)/200.0f); } }
  out("\n");
}
int main(){
  scePowerSetClockFrequency(333,333,166); pspDebugScreenInit(); sceIoRemove("ai_test.log"); out("Hotline AI speed test  CPU %d MHz  fw %08x\n",scePowerGetCpuClockFrequency(),sceKernelDevkitVersion());
  static const char* RN[2]={"room0.hai","room1.hai"}; static const char* RT[2]={"rmHighballer","rmPoliceHQFloor3"};
  for(int pass=0;pass<2;pass++){                             // pass 0: main CPU only. pass 1: Media Engine, last in case it hangs
    if(pass){ out("Starting Media Engine...\n"); sceKernelDcacheWritebackInvalidateAll(); int r=meStart(); meOk=r>=0; if(!meOk){ out("Media Engine not available (%d)\n",r); break; } out("Media Engine started\n"); }
    for(room=0;room<2;room++){
      SceUID fd=sceIoOpen(RN[room],PSP_O_RDONLY,0); int n=fd<0?0:sceIoRead(fd,file,sizeof file); if(fd>=0) sceIoClose(fd); size_t used=0; uint32_t t=now();
      if(!worldLoad(w,file,n,arena,sizeof arena,&used)){ out("%s missing or bad (%d bytes)\n",RN[room],n); bad++; continue; }
      out("%s ready in %.0f ms, map %u KB\n",RT[room],(now()-t)*.001f,(unsigned)(used>>10)); sceKernelDcacheWritebackInvalidateAll();
      if(!pass){ for(int f=0;f<2;f++) for(int i=0;i<4;i++) for(int m=0;m<2;m++) run(f,i,m); micro(); }
      else { micro(); for(int f=0;f<2&&meOk;f++) for(int i=0;i<4&&meOk;i++) meOk=run(f,i,ASYNC); }
      if(pass&&!meOk) break;
    }
  }
  out("FINISHED, %d wrong results. Budget per step is 16.7 ms.\n",bad);
  pspDebugScreenPrintf("Press X to exit\n"); SceCtrlData c; do{ sceCtrlReadBufferPositive(&c,1); sceDisplayWaitVblankStart(); }while(!(c.Buttons&PSP_CTRL_CROSS)); sceKernelExitGame(); return 0;
}
