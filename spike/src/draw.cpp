#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
#include "draw.h"
#include "ai.h"
struct Vert { uint16_t u,v; uint32_t c; float x,y,z; };
enum { MAXQ=6000, MAXB=1500, MAXSTAMP=256, VT=GU_TEXTURE_16BIT|GU_COLOR_8888|GU_VERTEX_32BITF };
static Vert vb[MAXQ*4] __attribute__((aligned(64))); static uint16_t ib[MAXQ*6] __attribute__((aligned(64)));
static uint32_t list[128*1024] __attribute__((aligned(64)));
static struct { int page,first,n; } bt[MAXB]; static int nb,nq;
static struct Stamp { Vert v[4]; int page; float x0,y0,x1,y1; } st[MAXSTAMP],stp[MAXSTAMP]; static int nst;
static uint16_t* layer[64]; static bool layerUsed[64];
static Scene* sc; static bool b32; static uint32_t scratchOfs; static float cx,cy,cAng; static uint32_t cTop; static uint32_t drawOfs,fbSize; DrawStats ds;
bool cullOff; int cellSize=32,parts=7;
enum { MAXCQ=2400 }; static Vert cv[MAXCQ*4] __attribute__((aligned(64))); static int ncq;
static uint8_t fcell[64][256],lcell[64][256];                       // which 16x16 cells of each block hold anything (floor, blood)
static uint32_t now(){ return sceKernelGetSystemTimeLow(); }

bool sceneLoad(Scene& s,uint8_t* d,int size){
  if(size<4096||memcmp(d,"HDS1",4)) return false; const uint16_t* h=(const uint16_t*)(d+4);
  s.W=h[0];s.H=h[1];s.cw=h[2];s.ch=h[3];s.np=h[4];s.nf=h[5];s.nspr=h[6];s.ni=h[7];s.front=h[8];s.nover=h[9];s.glow=h[10]; if(s.np>4||s.cw*s.ch>64) return false;
  uint8_t* p=d+64; s.fpal=(uint32_t*)p; s.spal=(uint32_t*)(p+1024); p+=2048; s.floor=p; p+=s.cw*s.ch*65536; for(int i=0;i<s.np;i++,p+=262144) s.page[i]=p;
  s.fr=(Frame*)p; p+=s.nf*sizeof(Frame); s.spr=(uint16_t*)p; p+=s.nspr*4; s.in=(Inst*)p; p+=s.ni*sizeof(Inst); s.ov=(Over*)p; p+=s.nover*sizeof(Over); return p<=d+size;
}
void layerClear(Scene& s){ for(int i=0;i<s.cw*s.ch;i++){ if(!layer[i]) layer[i]=(uint16_t*)memalign(64,131072); memset(layer[i],0,131072); layerUsed[i]=false; memset(lcell[i],0,256); } nst=0; sceKernelDcacheWritebackInvalidateAll(); }
static void sprState(){
  sceGuTexMode(GU_PSM_T8,0,0,GU_TRUE); sceGuClutMode(GU_PSM_8888,0,255,0); sceGuTexScale(64,64); sceGuClutLoad(32,sc->spal);
}
static void proj(float ox,float oy,float hw,float hh,float ang){   // room pixels -> screen, turned about the centre
  ScePspFMatrix4 m; memset(&m,0,sizeof m); float c=fcos(ang),s=fsin(ang);
  m.x.x=c/hw; m.x.y=s/hh; m.y.x=s/hw; m.y.y=-c/hh; m.z.z=1; m.w.x=-(ox*c+oy*s)/hw; m.w.y=-(ox*s-oy*c)/hh; m.w.w=1; sceGuSetMatrix(GU_PROJECTION,&m);
}
void gfxInit(Scene& s,bool bits32){
  sc=&s; b32=bits32; uint32_t fb=512*272*(b32?4:2),o=fb*2; fbSize=fb; drawOfs=0; scratchOfs=o; o+=131072;
  for(int i=0;i<s.np;i++){ if(o+262144<=0x200000){ s.vpage[i]=(uint8_t*)(0x04000000+o); memcpy((void*)(0x44000000+o),s.page[i],262144); o+=262144; } else s.vpage[i]=(uint8_t*)s.page[i]; }
  for(int c=0;c<s.cw*s.ch;c++) for(int j=0;j<256;j++){ const uint8_t* q=s.floor+c*65536+(j/16)*4096; bool any=false; for(int k=0;k<16&&!any;k++) any=q[(k/8)*2048+(j%16)*128+(k%8)*16]||memcmp(q+(k/8)*2048+(j%16)*128+(k%8)*16,q+(k/8)*2048+(j%16)*128+(k%8)*16+1,15); fcell[c][j]=any; }
  for(int i=0;i<MAXQ;i++){ uint16_t* q=ib+i*6; int v=(i%2000)*4; q[0]=v;q[1]=v+1;q[2]=v+2;q[3]=v+1;q[4]=v+3;q[5]=v+2; }
  sceKernelDcacheWritebackInvalidateAll();
  int psm=b32?GU_PSM_8888:GU_PSM_5650; static ScePspFMatrix4 id={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
  sceGuInit(); sceGuStart(GU_DIRECT,list); sceGuDrawBuffer(psm,(void*)0,512); sceGuDispBuffer(480,272,(void*)fb,512); 
  sceGuOffset(2048-240,2048-136); sceGuViewport(2048,2048,480,272); sceGuDepthRange(65535,0); sceGuScissor(0,0,480,272); sceGuEnable(GU_SCISSOR_TEST);
  sceGuDisable(GU_DEPTH_TEST); sceGuDepthMask(GU_TRUE); sceGuDisable(GU_CULL_FACE); sceGuShadeModel(GU_SMOOTH); sceGuDisable(GU_CLIP_PLANES);
  sceGuSetMatrix(GU_VIEW,&id); sceGuSetMatrix(GU_MODEL,&id); sceGuTexFilter(GU_NEAREST,GU_NEAREST); sceGuTexWrap(GU_CLAMP,GU_CLAMP); sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA); sceGuTexOffset(0,0);
  sceGuBlendFunc(GU_ADD,GU_FIX,GU_ONE_MINUS_SRC_ALPHA,0xffffff,0); sceGuEnable(GU_BLEND); sceGuAlphaFunc(GU_GREATER,0,0xff); sceGuEnable(GU_ALPHA_TEST); sceGuDisable(GU_DITHER); sceGuEnable(GU_TEXTURE_2D);
  sceGuFinish(); sceGuSync(GU_SYNC_FINISH,GU_SYNC_WHAT_DONE); sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
}
void gfxEnd(){ sceGuDisplay(GU_FALSE); sceGuTerm(); }

static inline void corners(const Frame& f,float x,float y,float c,float s,float sx,float sy,Vert* v){
  float l=f.ox*sx,t=f.oy*sy,r=(f.ox+f.w)*sx,b=(f.oy+f.h)*sy; uint16_t u0=f.u,v0=f.v,u1=f.u+f.w,v1=f.v+f.h;
  float lc=l*c,ls=l*s,rc=r*c,rs=r*s,tc=t*c,ts=t*s,bc=b*c,bs=b*s;
  v[0].u=u0;v[0].v=v0;v[0].x=x+lc+ts;v[0].y=y-ls+tc; v[1].u=u1;v[1].v=v0;v[1].x=x+rc+ts;v[1].y=y-rs+tc;
  v[2].u=u0;v[2].v=v1;v[2].x=x+lc+bs;v[2].y=y-ls+bc; v[3].u=u1;v[3].v=v1;v[3].x=x+rc+bs;v[3].y=y-rs+bc;
}
static inline Vert* quad(int page){
  if(nq>=MAXQ) return 0; if(!nb||bt[nb-1].page!=page||(nq%2000)==0){ if(nb>=MAXB) return 0; bt[nb++]={page,nq,0}; }
  bt[nb-1].n++; return vb+4*nq++;
}
static void putCS(int fi,float x,float y,float c,float s,float sx,float sy,uint32_t col){
  const Frame& f=sc->fr[fi]; float ax=fabsf(sx),ay=fabsf(sy),ex=(f.ox<0?-f.ox:0)+f.w+abs(f.ox),ey=(f.oy<0?-f.oy:0)+f.h+abs(f.oy),R=ex*ax+ey*ay;   // generous radius
  if(!cullOff&&(x+R<cx-250||x-R>cx+250||y+R<cy-148||y-R>cy+148)) return;
  Vert* v=quad(f.page); if(!v) return; corners(f,x,y,c,s,sx,sy,v); for(int i=0;i<4;i++){ v[i].c=col; v[i].z=0; }
}
void put(int f,float x,float y,float a,float sx,float sy,uint32_t col){ if(a==0) putCS(f,x,y,1,0,sx,sy,col); else putCS(f,x,y,fcos(a),fsin(a),sx,sy,col); }
static int frameOf(int spr,float idx){ int n=sc->spr[spr*2+1],i=(int)idx%n; return sc->spr[spr*2]+(i<0?i+n:i); }
void putSprite(int spr,float idx,float x,float y,float a,float sx,float sy,uint32_t col,int sh){
  int f=frameOf(spr,idx); float c=fcos(a),s=fsin(a); if(sh) putCS(f,x+sh,y+sh,c,s,sx,sy,SHADOW); putCS(f,x,y,c,s,sx,sy,col);
}
void putStatics(Scene& s,int a,int b,float t){
  for(int i=a;i<b;i++){ const Inst& n=s.in[i]; if(!cullOff&&(n.x<cx-600||n.x>cx+600||n.y<cy-450||n.y>cy+450)) continue;
    int f=n.first+(n.speed>0&&t>=0?(int)(n.speed*t+i*7)%n.n:0); float c=1,q=0; if(n.ang!=0){ c=fcos(n.ang); q=fsin(n.ang); }
    if(n.shx|n.shy) putCS(f,n.x+n.shx,n.y+n.shy,c,q,n.sx,n.sy,SHADOW); putCS(f,n.x,n.y,c,q,n.sx,n.sy,WHITE); }
}
void putOverlay(Scene& s){ for(int i=0;i<s.nover;i++) put(s.ov[i].f,s.ov[i].x,s.ov[i].y,0,1,1,WHITE); }
void stamp(int fi,float x,float y,float a,float sx,float sy,uint32_t col){
  if(nst>=MAXSTAMP) return; Stamp& q=st[nst++]; const Frame& f=sc->fr[fi]; corners(f,x,y,fcos(a),fsin(a),sx,sy,q.v); q.page=f.page; q.x0=q.x1=q.v[0].x; q.y0=q.y1=q.v[0].y;
  for(int i=0;i<4;i++){ Vert& v=q.v[i]; v.c=col; v.z=0; if(v.x<q.x0)q.x0=v.x; if(v.x>q.x1)q.x1=v.x; if(v.y<q.y0)q.y0=v.y; if(v.y>q.y1)q.y1=v.y; }
}
void frameBegin(Scene& s,float x,float y,float ang,uint32_t top){ sc=&s; cx=x; cy=y; cAng=ang; cTop=top; nb=nq=0; ds.quads=ds.batches=ds.stamps=0; }

static void flushStamps(){                                          // GE only: room layer -> VRAM scratch -> draw -> back
  if(!nst) return; memcpy(stp,st,sizeof(Stamp)*nst); sceKernelDcacheWritebackRange(stp,(sizeof(Stamp)*nst+63)&~63);
  sceGuDrawBufferList(GU_PSM_5551,(void*)scratchOfs,256); sceGuOffset(2048-128,2048-128); sceGuViewport(2048,2048,256,256);
  sceGuEnable(GU_STENCIL_TEST); sceGuStencilFunc(GU_ALWAYS,0xff,0xff); sceGuStencilOp(GU_KEEP,GU_KEEP,GU_REPLACE); sprState();
  for(int c=0;c<sc->cw*sc->ch;c++){
    int ox=(c%sc->cw)*256,oy=(c/sc->cw)*256; float x0=256,y0=256,x1=0,y1=0; int hits=0;
    for(int i=0;i<nst;i++){ Stamp& q=stp[i]; float a=q.x0-ox,b=q.y0-oy,d=q.x1-ox,e=q.y1-oy; if(d<=0||e<=0||a>=256||b>=256) continue; hits++; if(a<x0)x0=a; if(b<y0)y0=b; if(d>x1)x1=d; if(e>y1)y1=e; }
    if(!hits) continue; int X=x0<0?0:(int)x0&~7,Y=y0<0?0:(int)y0,X2=x1>248?256:((int)x1+8)&~7,Y2=y1>255?256:(int)y1+1,w=X2-X,h=Y2-Y; void* vs=(void*)(0x04000000+scratchOfs);
    sceGuCopyImage(GU_PSM_5551,X,Y,w,h,256,layer[c],X,Y,256,vs); sceGuTexSync(); sceGuScissor(X,Y,w,h); proj(ox+128,oy+128,128,128,0); int pg=-1;
    for(int i=0;i<nst;i++){ Stamp& q=stp[i]; if(q.x1<=ox||q.y1<=oy||q.x0>=ox+256||q.y0>=oy+256) continue; if(q.page!=pg){ pg=q.page; sceGuTexImage(0,512,512,512,sc->vpage[pg]); } sceGuDrawArray(GU_TRIANGLE_STRIP,VT|GU_TRANSFORM_3D,4,0,q.v); ds.stamps++;
      int a=(int)floorf(q.x0-ox)-1,b=(int)floorf(q.y0-oy)-1,d=(int)q.x1-ox+1,e=(int)q.y1-oy+1; if(a<0)a=0; if(b<0)b=0; if(d>255)d=255; if(e>255)e=255; for(int j=b>>4;j<=e>>4;j++) for(int k=a>>4;k<=d>>4;k++) lcell[c][j*16+k]=1; }
    sceGuTexSync(); sceGuCopyImage(GU_PSM_5551,X,Y,w,h,256,vs,X,Y,256,layer[c]); sceGuTexSync(); layerUsed[c]=true;
  }
  sceGuTexFlush(); sceGuDisable(GU_STENCIL_TEST); nst=0;
}
static void ground(bool old){
  Vert* v=(Vert*)sceGuGetMemory(4*sizeof(Vert)); const float S=90; for(int i=0;i<4;i++){ v[i].u=v[i].v=0; v[i].c=i<2?cTop:0xff000000; v[i].x=cx+(i&1?240+S:-240-S); v[i].y=cy+(i>1?136+S:-136-S); v[i].z=0; }
  sceGuDisable(GU_TEXTURE_2D); sceGuDisable(GU_BLEND); if(!b32) sceGuEnable(GU_DITHER); sceGuDrawArray(GU_TRIANGLE_STRIP,VT|GU_TRANSFORM_3D,4,0,v); sceGuDisable(GU_DITHER); sceGuEnable(GU_TEXTURE_2D);
  const int hx=250,hy=148;
  for(int pass=0;pass<2;pass++){
    if(!(parts&(1<<pass))) continue;
    if(!pass){ sceGuTexMode(GU_PSM_T8,0,0,GU_TRUE); sceGuClutMode(GU_PSM_8888,0,255,0); sceGuClutLoad(32,sc->fpal); } else sceGuTexMode(GU_PSM_5551,0,0,GU_FALSE); sceGuTexScale(128,128);
    for(int c=0;c<sc->cw*sc->ch;c++){ int ox=(c%sc->cw)*256,oy=(c/sc->cw)*256; if(pass&&!layerUsed[c]) continue;
      if(!old&&(ox>cx+hx||ox+256<cx-hx||oy>cy+hy||oy+256<cy-hy)) continue;
      const uint8_t* cell=pass?lcell[c]:fcell[c]; int z=old?16:cellSize,m=z/16,first=ncq; sceGuTexImage(0,256,256,256,pass?(void*)layer[c]:(void*)(sc->floor+c*65536));
      for(int j=0;j<256;j+=z){ if(!old&&(oy+j>cy+hy||oy+j+z<cy-hy)) continue;
        for(int i=0;i<256;i+=z){ if(!old&&(ox+i>cx+hx||ox+i+z<cx-hx)) continue; if(ox+i>=sc->W||oy+j>=sc->H) continue;
          if(!old&&z<256){ bool any=false; for(int b=0;b<m&&!any;b++) for(int a=0;a<m;a++) if(cell[(j/16+b)*16+i/16+a]){ any=true; break; } if(!any) continue; }
          Vert* q; if(old) q=(Vert*)sceGuGetMemory(4*sizeof(Vert)); else { if(ncq>=MAXCQ) return; q=cv+4*ncq++; }
          for(int k=0;k<4;k++){ int px=i+(k&1)*z,py=j+(k>>1)*z; q[k].u=px; q[k].v=py; q[k].c=WHITE; q[k].x=ox+px; q[k].y=oy+py; q[k].z=0; }
          if(old){ sceGuTexImage(0,256,256,256,pass?(void*)layer[c]:(void*)(sc->floor+c*65536)); sceGuDrawArray(GU_TRIANGLE_STRIP,VT|GU_TRANSFORM_3D,4,0,q); ds.batches++; } } }
      if(!old&&ncq>first){ sceKernelDcacheWritebackRange((void*)((uint32_t)(cv+first*4)&~63u),((ncq-first)*4*sizeof(Vert)+127)&~63); sceGuDrawArray(GU_TRIANGLES,VT|GU_INDEX_16BIT|GU_TRANSFORM_3D,(ncq-first)*6,ib,cv+first*4); ds.batches++; ds.quads+=ncq-first; }
    } }
  sceGuEnable(GU_BLEND);
}
static void finish(bool vsync,uint32_t t){
  sceGuFinish(); sceGuSync(GU_SYNC_FINISH,GU_SYNC_WHAT_DONE); ds.tGe=now()-t; if(vsync) sceDisplayWaitVblankStart(); sceGuSwapBuffers(); drawOfs=drawOfs?0:fbSize;
}
static uint32_t begin(){
  ncq=0;  uint32_t t=now(); sceGuStart(GU_DIRECT,list); flushStamps();
  sceGuDrawBufferList(b32?GU_PSM_8888:GU_PSM_5650,(void*)drawOfs,512); sceGuOffset(2048-240,2048-136); sceGuViewport(2048,2048,480,272); sceGuScissor(0,0,480,272); proj(cx,cy,240,136,cAng); return t;
}
void frameEnd(Scene& s,bool vsync){
  if(nq) sceKernelDcacheWritebackRange(vb,(nq*4*sizeof(Vert)+63)&~63); uint32_t t=begin(); ground(false); sprState(); int pg=-1;
  if(parts&4) for(int i=0;i<nb;i++){ if(bt[i].page!=pg){ pg=bt[i].page; sceGuTexImage(0,512,512,512,s.vpage[pg]); }
    int f=bt[i].first; sceGuDrawArray(GU_TRIANGLES,VT|GU_INDEX_16BIT|GU_TRANSFORM_3D,bt[i].n*6,ib+f*6,vb+(f/2000)*8000); }
  ds.quads+=nq; ds.batches+=nb; finish(vsync,t);
}
void frameEndOld(Scene& s,bool vsync){
  if(nq) sceKernelDcacheWritebackRange(vb,(nq*4*sizeof(Vert)+63)&~63); uint32_t t=begin(); ground(true); sprState();
  for(int i=0;i<nb;i++) for(int k=0;k<bt[i].n;k++){ sceGuTexImage(0,512,512,512,s.vpage[bt[i].page]); sceGuDrawArray(GU_TRIANGLE_STRIP,VT|GU_TRANSFORM_3D,4,0,vb+(bt[i].first+k)*4); }
  ds.quads+=nq; ds.batches+=nq; finish(vsync,t);
}
void grab(uint32_t* o){                                              // copied by the GE, so PPSSPP's hardware renderer sees it too
  static uint32_t tmp[512*272] __attribute__((aligned(64))); int psm=b32?GU_PSM_8888:GU_PSM_5650; void* a=(void*)(0x04000000+(drawOfs?0:fbSize)); sceKernelDcacheWritebackInvalidateAll();
  sceGuStart(GU_DIRECT,list); sceGuCopyImage(psm,0,0,480,272,512,a,0,0,512,tmp); sceGuTexSync(); sceGuFinish(); sceGuSync(GU_SYNC_FINISH,GU_SYNC_WHAT_DONE); sceKernelDcacheInvalidateRange(tmp,sizeof tmp);
  for(int y=0;y<272;y++) for(int x=0;x<480;x++) if(b32) o[y*480+x]=tmp[y*512+x]|0xff000000; else { uint32_t p=((uint16_t*)tmp)[y*512+x],r=p&31,g=(p>>5)&63,b=p>>11; o[y*480+x]=0xff000000|(b<<3|b>>2)<<16|(g<<2|g>>4)<<8|(r<<3|r>>2); }
}
