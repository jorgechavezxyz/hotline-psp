// Mac check: fast sight == original sight at random positions in every room, and whole simulations match.
#include "ai.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
#include <chrono>
static World w; static PathScratch ps; static Job job[2]; static uint8_t arena[8<<20];
static std::vector<uint8_t> rd(const char* p){ FILE* f=fopen(p,"rb"); std::vector<uint8_t> v; if(!f) return v; fseek(f,0,2); v.resize(ftell(f)); rewind(f); fread(v.data(),1,v.size(),f); fclose(f); return v; }
int main(int c,char** v){
  int per=atoi(v[1]); long n=0,bad=0,skip=0,simn=0,simbad=0; long res[3]={0}; Rng r={12345}; long t0=0;
  for(int a=2;a<c;a++){
    auto f=rd(v[a]); size_t used; if(!worldLoad(w,f.data(),f.size(),arena,sizeof arena,&used)){ printf("skip %s\n",v[a]); skip++; continue; }
    World o=w;
    for(int i=0;i<per;i++){
      if(i%50==0) for(int d=0;d<w.map.ndoor;d++) w.map.door[d]=o.map.door[d]=w.doorv[d][r.next()%4];
      float x=r.f(w.map.w),y=r.f(w.map.h),an=r.f(360),di=r.f(320),tx=x+di*fsin(an+90),ty=y-di*fsin(an); if(tx<0)tx=0; if(ty<0)ty=0; if(tx>w.map.w-1)tx=w.map.w-1; if(ty>w.map.h-1)ty=w.map.h-1; if(x>w.map.w-1)x=w.map.w-1; if(y>w.map.h-1)y=w.map.h-1;
      int A=lookOrig(o,x,y,tx,ty,4,&t0),B=rayFast(w.map,lookRay(x,y,tx,ty,4)); n++; res[A]++; if(A!=B){ if(bad++<8) printf("LOOK %s %.2f,%.2f->%.2f,%.2f orig %d fast %d\n",v[a],x,y,tx,ty,A,B); }
      static const int cl[2][2]={{ISOLID,ISOFTH},{ISOLID,ISHOOT}}; int k=i&1; float st=k?4:3;
      A=lineOrig(o,x,y,tx,ty,st,cl[k][0],cl[k][1],&t0); B=rayFast(w.map,lineRay(x,y,tx,ty,st,cl[k][0]|cl[k][1])); n++; if(A!=B){ if(bad++<8) printf("LINE %s\n",v[a]); }
      n++; if(freeOrig(o,x,y,&t0)!=freeFast(w,x,y)){ if(bad++<8) printf("FREE %s %.2f,%.2f\n",v[a],x,y); }
    }
    if(w.nen){ worldLoad(w,f.data(),f.size(),arena,sizeof arena,&used); int ne=w.nen<MAXE?w.nen:MAXE; static Sim s; uint32_t h[2];
      for(int m=0;m<2;m++){ simInit(s,&w,(Mode)m,ne,&ps); for(int i=0;i<300;i++) simStep(s); h[m]=simHash(s); } simn++; if(h[0]!=h[1]){ simbad++; printf("SIM %s differs\n",v[a]); } }
  }
  printf("comparisons %ld, mismatches %ld (clear %ld, blocked %ld, see-through %ld), rooms skipped %ld\nsimulations %ld, mismatches %ld\n",n,bad,res[0],res[1],res[2],skip,simn,simbad);
  for(int a=2;a<c;a++) if((strstr(v[a],"rmHighballer.")||strstr(v[a],"rmPoliceHQFloor3."))){ auto f=rd(v[a]); size_t used; worldLoad(w,f.data(),f.size(),arena,sizeof arena,&used); printf("ROOM %s map bytes %zu\n",v[a],used); int N[4]={5,10,18,30}; static Sim s;
    for(int fo=0;fo<2;fo++) for(int n:N) for(int m=0;m<3;m++){ simInit(s,&w,(Mode)m,n,&ps); s.force=fo; long al=0; int pk=0; auto t=std::chrono::steady_clock::now(); job[0].nray=job[1].nray=0;
      for(int i=0;i<600;i++){ if(m==ASYNC){ s.done=&job[i&1]; s.post=&job[(i+1)&1]; } simStep(s); if(m==ASYNC){ job[(i+1)&1].map=w.map; jobRun(job[(i+1)&1],ps); } int k=0; for(int j=0;j<n;j++) k+=s.e[j].alert>0; al+=k; if(k>pk) pk=k; if(i==0) memset(&s.looks,0,0); }
      double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count()/600;
      printf("%s n=%2d mode %d: %8.2f us/step on Mac, looks/step %.1f, box tests/step %.0f, paths %ld, fallback %ld, awake avg %.1f peak %d, hash %08x\n",fo?"ALL-ALERT":"normal   ",n,m,us,s.looks/600.0,s.tests/600.0,s.paths,s.fallback,al/600.0,pk,simHash(s)); } }
  return bad||simbad;
}
