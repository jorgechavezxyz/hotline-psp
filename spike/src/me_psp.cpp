// Runs AI batches on the PSP's second CPU through MIST (mcidclan, MIT), so firmware audio keeps working.
#include <pspkernel.h>
#include <string.h>
extern "C" {
#include <me-core-mapper/me-core-mapper.h>
#include <me-mist/me-mist-kcall.h>
#include <me-mist/me-mist-utils.h>
#include <me-mist/me-mist.h>
}
#include "me.h"
static PathScratch meScratch __attribute__((aligned(64)));
static MistTrigger trig __attribute__((aligned(64)))={13,NULL};
#define LINES(op,p,n) for(uint32_t a=(uint32_t)(p)&~63u,e=(uint32_t)(p)+(n);a<e;a+=64) asm volatile("cache " #op ", 0(%0)"::"r"(a):"memory")
static inline uint32_t count(){ uint32_t v; asm volatile("mfc0 %0,$9; nop":"=r"(v)); return v; }

// ---- on the Media Engine (no system calls here)
static __attribute__((noinline)) void meBatch(Job* j){
  uint32_t t=count(),sr,fc; asm volatile("mfc0 %0,$12; nop":"=r"(sr)); asm volatile("mtc0 %0,$12; nop; nop; nop; sync"::"r"(sr|0x20000000));
  asm volatile("cfc1 %0,$31":"=r"(fc)); asm volatile("ctc1 %0,$31; nop"::"r"(0x01000000));
  LINES(0x19,j,offsetof(Job,rres));                       // drop stale input
  LINES(0x19,j->rres,sizeof j->rres); LINES(0x19,j->pres,sizeof(Path)*j->npath);
  static int last[16] __attribute__((aligned(64))); if(last[0]!=j->map.serial){ last[0]=j->map.serial; for(uint32_t i=0;i<8192;i+=64) asm volatile("cache 0x14, 0(%0); cache 0x14, 0(%0)"::"r"(i)); asm volatile("sync"); }
  jobRun(*j,meScratch);
  LINES(0x1b,j->rres,sizeof j->rres); LINES(0x1b,j->pres,sizeof(Path)*j->npath);
  j->ticks=count()-t; LINES(0x1b,&j->ticks,4); asm volatile("sync");
  asm volatile("ctc1 %0,$31; nop"::"r"(fc)); asm volatile("mtc0 %0,$12; nop; nop; nop; sync"::"r"(sr));
}
extern "C" __attribute__((used,noinline)) int meTask(int,void* p){ if(p) meBatch((Job*)p); return meMistFinish(); }

// ---- on the main CPU
int meStart(){
  memset(&meScratch,0,sizeof meScratch); sceKernelDcacheWritebackInvalidateAll();
  int r=meMistInit(); if(r<0) return r;
  MistInjector in={trig.index,CACHED_KERNEL_MASK|(u32)meTask}; meMistInjectSyscall(&in); return 0;
}
static_assert(sizeof(Path)%64==0&&sizeof(Job::rres)%64==0&&offsetof(Job,rres)%64==0&&offsetof(Job,pres)%64==0,"the PSP ignores cache invalidates that are not whole 64-byte lines");
void mePost(Job* j){
  sceKernelDcacheWritebackInvalidateRange(j,offsetof(Job,rres));
  sceKernelDcacheInvalidateRange(j->rres,sizeof j->rres); if(j->npath) sceKernelDcacheInvalidateRange(j->pres,sizeof(Path)*j->npath);
  trig.param=j; meMistTrigger(&trig);
}
static int pollDone(void*){                               // kernel mode; meMistWait sleeps 1 ms, far too coarse for a game
  uint32_t t=count(); while(*(volatile int*)0xbfc00700!=-567) if(count()-t>80000000u) return -1; return 0;
}
int meWait(){ return meMistCall(pollDone,NULL); }
