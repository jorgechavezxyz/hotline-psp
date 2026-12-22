// runs the PSP ELF instruction by instruction with a model of the two 16 KB caches; only for counting work
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64;
static uint8_t* ram; static u32 R[32], hi, lo; static union { float f; u32 u; s32 i; } F[32]; static bool cc; static u32 fcr = 0xe00;
struct I { uint8_t op, s, t, d; s32 k; }; static std::vector<I> code; static u32 textEnd;
enum { NOP, BAD, SLL, SRL, ROR, SRA, SLLV, SRLV, RORV, SRAV, JR, JALR, MOVZ, MOVN, BREAK, MFHI, MTHI, MFLO, MTLO, CLZ, CLO, MULT, MULTU, DIV, DIVU, MADD, MADDU, ADDU, SUBU, AND, OR, XOR, NOR, SLT, SLTU, MAX, MIN, MSUB,
  BLTZ, BGEZ, BLTZL, BGEZL, BLTZAL, BGEZAL, J, JAL, BEQ, BNE, BLEZ, BGTZ, BEQL, BNEL, BLEZL, BGTZL, ADDIU, SLTI, SLTIU, ANDI, ORI, XORI, LUI, EXT, INS, SEB, SEH, WSBH, WSBW, BITREV, LB, LH, LWL, LW, LBU, LHU, LWR, SB, SH, SWL, SW, SWR, LWC1, SWC1, LL, SC, CACHE,
  MFC1, CFC1, MTC1, CTC1, BC1F, BC1T, BC1FL, BC1TL, FADD, FSUB, FMUL, FDIV, FSQRT, FABS, FMOV, FNEG, ROUNDW, TRUNCW, CEILW, FLOORW, CVTW, CVTS, CMP, HLE, MFIC };
static I dec(u32 w, u32 pc) {
  I r{BAD, (uint8_t)(w >> 21 & 31), (uint8_t)(w >> 16 & 31), (uint8_t)(w >> 11 & 31), (s32)(int16_t)w}; int op = w >> 26, fn = w & 63, sa = w >> 6 & 31; if (!w) { r.op = NOP; return r; }
  s32 br = pc + 4 + ((s32)(int16_t)w << 2);
  switch (op) {
    case 0: r.k = sa; switch (fn) { case 0: r.op = SLL; break; case 2: r.op = r.s & 1 ? ROR : SRL; break; case 3: r.op = SRA; break; case 4: r.op = SLLV; break; case 6: r.op = sa & 1 ? RORV : SRLV; break; case 7: r.op = SRAV; break; case 8: r.op = JR; break; case 9: r.op = JALR; break; case 10: r.op = MOVZ; break; case 11: r.op = MOVN; break; case 13: r.op = BREAK; break; case 15: r.op = NOP; break; case 16: r.op = MFHI; break; case 17: r.op = MTHI; break; case 18: r.op = MFLO; break; case 19: r.op = MTLO; break; case 22: r.op = CLZ; break; case 23: r.op = CLO; break; case 24: r.op = MULT; break; case 25: r.op = MULTU; break; case 26: r.op = DIV; break; case 27: r.op = DIVU; break; case 28: r.op = MADD; break; case 29: r.op = MADDU; break; case 32: case 33: r.op = ADDU; break; case 34: case 35: r.op = SUBU; break; case 36: r.op = AND; break; case 37: r.op = OR; break; case 38: r.op = XOR; break; case 39: r.op = NOR; break; case 42: r.op = SLT; break; case 43: r.op = SLTU; break; case 44: r.op = MAX; break; case 45: r.op = MIN; break; case 46: r.op = MSUB; break; } break;
    case 1: r.k = br; switch (r.t) { case 0: r.op = BLTZ; break; case 1: r.op = BGEZ; break; case 2: r.op = BLTZL; break; case 3: r.op = BGEZL; break; case 16: r.op = BLTZAL; break; case 17: r.op = BGEZAL; break; } break;
    case 2: r.op = J; r.k = (w & 0x3ffffff) << 2; break; case 3: r.op = JAL; r.k = (w & 0x3ffffff) << 2; break;
    case 4: r.op = BEQ; r.k = br; break; case 5: r.op = BNE; r.k = br; break; case 6: r.op = BLEZ; r.k = br; break; case 7: r.op = BGTZ; r.k = br; break; case 20: r.op = BEQL; r.k = br; break; case 21: r.op = BNEL; r.k = br; break; case 22: r.op = BLEZL; r.k = br; break; case 23: r.op = BGTZL; r.k = br; break;
    case 8: case 9: r.op = ADDIU; break; case 10: r.op = SLTI; break; case 11: r.op = SLTIU; break; case 12: r.op = ANDI; r.k = w & 0xffff; break; case 13: r.op = ORI; r.k = w & 0xffff; break; case 14: r.op = XORI; r.k = w & 0xffff; break; case 15: r.op = LUI; r.k = w << 16; break;
    case 28: if (fn == 36) r.op = MFIC; else if (fn == 38) r.op = NOP; break;
    case 31: if (fn == 0) r.op = EXT, r.k = sa | r.d << 8; else if (fn == 4) r.op = INS, r.k = sa | r.d << 8; else if (fn == 32) r.op = sa == 16 ? SEB : sa == 24 ? SEH : sa == 2 ? WSBH : sa == 3 ? WSBW : sa == 20 ? BITREV : BAD; break;
    case 32: r.op = LB; break; case 33: r.op = LH; break; case 34: r.op = LWL; break; case 35: r.op = LW; break; case 36: r.op = LBU; break; case 37: r.op = LHU; break; case 38: r.op = LWR; break; case 40: r.op = SB; break; case 41: r.op = SH; break; case 42: r.op = SWL; break; case 43: r.op = SW; break; case 46: r.op = SWR; break; case 47: r.op = CACHE; break; case 48: r.op = LL; break; case 49: r.op = LWC1; break; case 56: r.op = SC; break; case 57: r.op = SWC1; break;
    case 17: { int fmt = r.s; if (fmt == 0) r.op = MFC1; else if (fmt == 2) r.op = CFC1; else if (fmt == 4) r.op = MTC1; else if (fmt == 6) r.op = CTC1; else if (fmt == 8) { r.op = r.t == 0 ? BC1F : r.t == 1 ? BC1T : r.t == 2 ? BC1FL : BC1TL; r.k = br; }
      else { r.s = r.d; r.d = sa; /* s=fs t=ft d=fd */ if (fmt == 20) r.op = fn == 32 ? CVTS : BAD; else if (fmt == 16) switch (fn) { case 0: r.op = FADD; break; case 1: r.op = FSUB; break; case 2: r.op = FMUL; break; case 3: r.op = FDIV; break; case 4: r.op = FSQRT; break; case 5: r.op = FABS; break; case 6: r.op = FMOV; break; case 7: r.op = FNEG; break; case 12: r.op = ROUNDW; break; case 13: r.op = TRUNCW; break; case 14: r.op = CEILW; break; case 15: r.op = FLOORW; break; case 36: r.op = CVTW; break; default: if (fn >= 48) r.op = CMP, r.k = fn & 15; } } break; }
  }
  return r;
}
// ---- caches: 16 KB, 2 ways, 64-byte lines
struct Cache { u32 tag[128][2]; bool dirty[128][2]; uint8_t last[128]; Cache() { flush(); } int flush() { int n = 0; for (int i = 0; i < 128; i++) for (int w = 0; w < 2; w++) { n += tag[i][w] != ~0u && dirty[i][w]; tag[i][w] = ~0u; dirty[i][w] = false; } return n; } int clean() { int n = 0; for (int i = 0; i < 128; i++) for (int w = 0; w < 2; w++) { n += tag[i][w] != ~0u && dirty[i][w]; dirty[i][w] = false; } return n; } };
static Cache ic, dc; static int MISS = 90, WB = 20; static u64 cyc, icount;
static u64 nIM, nDM; static int STALL = 30;
struct Sym { u32 a; std::string n; }; static std::vector<Sym> syms; static std::vector<int> symOf; static std::map<std::string, u32> addr; static std::vector<std::string> hle;
// ---- profile
struct Prof { std::vector<u64> self, im, dm, calls; std::map<u32, u64> inc, incCalls; u64 steps = 0; }; static Prof pf[16]; static Prof* P; static bool on; static int phase, set_;
struct Fr { u32 f, ra, sp; u64 c0; }; static std::vector<Fr> st; static std::vector<int> depth;
static u32 aStep, aDraw, aSteps; static int stepNo; static u64 stepC0, drawC0, stepI0, drawI0, stepD0, drawD0, lastDraw, lastDrawI, lastDrawD; static FILE* stepLog; static std::vector<uint8_t> setOf; static u64 vcount;
static inline void dmiss(u32 a, bool w, u32 pc) {
  if (a & 0x40000000) { cyc += w ? 2 : MISS / 2; return; } a &= 0x0fffffff; u32 l = a >> 6, i = l & 127; auto* t = dc.tag[i];
  if (t[0] == l) { dc.last[i] = 0; dc.dirty[i][0] |= w; return; } if (t[1] == l) { dc.last[i] = 1; dc.dirty[i][1] |= w; return; }
  int v = !dc.last[i]; int c = MISS; if (t[v] != ~0u && dc.dirty[i][v]) c += WB; t[v] = l; dc.dirty[i][v] = w; dc.last[i] = v; cyc += c; nDM++; if (on) P->dm[pc >> 2] += 1, P->self[pc >> 2] += c;
}
static inline uint8_t* M(u32 a) { return ram + (a & 0x07ffffff); }
// ---- system calls
static std::string card; static std::string map(const char* p) { std::string s = p; size_t k = s.find(":/"); if (k != std::string::npos) s = s.substr(k + 1); else if (s[0] != '/') s = "/PSP/GAME/HMBENCH/" + s; return card + s; }
static u32 heapAt = 0x00480000; static const u32 RAMTOP = 52u << 20; static u32 blockHead[64]; static int nBlock = 1, nObj = 10; struct Th { u32 pc, sp; std::string n; }; static std::vector<Th> th; static bool done; static u32 startAt, startA0, startA1, startSP; static bool verbose; static std::map<std::string, u64> hc;
static void call(int k) {
  const std::string& n = hle[k]; u32 a0 = R[4], a1 = R[5], a2 = R[6], a3 = R[7]; s32 v = 0; hc[n]++;
  if (n == "sceKernelGetSystemTimeLow") v = (s32)(cyc / 333); else if (n == "sceDisplayGetVcount") v = (s32)vcount;
  else if (n == "sceKernelDcacheWritebackInvalidateAll") { cyc += 128 + WB * dc.flush(); } else if (n == "sceKernelDcacheWritebackAll") { cyc += 128 + WB * dc.clean(); }
  else if (n == "sceIoOpen") { int f = (a1 & 3) == 3 ? O_RDWR : (a1 & 2) ? O_WRONLY : O_RDONLY; if (a1 & 0x100) f |= O_APPEND; if (a1 & 0x200) f |= O_CREAT; if (a1 & 0x400) f |= O_TRUNC; v = open(map((char*)M(a0)).c_str(), f, 0644); if (v < 0) v = 0x80010002; }
  else if (n == "sceIoClose") v = a0 > 2 ? close(a0) : 0; else if (n == "sceIoRead") v = (s32)read(a0, M(a1), a2); else if (n == "sceIoWrite") v = (s32)write(a0 <= 2 ? 2 : a0, M(a1), a2);
  else if (n == "sceIoLseek") { int64_t o = lseek(a0, (int64_t)((u64)a3 << 32 | a2), R[8]); R[3] = (u32)(o >> 32); v = (s32)o; } else if (n == "sceIoLseek32") v = (s32)lseek(a0, (s32)a1, a2);
  else if (n == "sceIoRemove") v = unlink(map((char*)M(a0)).c_str()); else if (n == "sceIoRename") v = -1; else if (n == "sceIoChdir") v = 0; else if (n == "sceIoDopen") v = 0x80010002;
  else if (n == "sceIoGetstat") { struct stat s; if (stat(map((char*)M(a0)).c_str(), &s)) v = 0x80010002; else { memset(M(a1), 0, 88); *(u32*)M(a1) = 0x21ff; *(u32*)M(a1 + 4) = 0x20; *(u64*)M(a1 + 8) = s.st_size; } }
  else if (n == "sceKernelTotalFreeMemSize" || n == "sceKernelMaxFreeMemSize") v = RAMTOP - heapAt; else if (n == "sceKernelAllocPartitionMemory") { u32 sz = (a3 + 255) & ~255; heapAt = (heapAt + 255) & ~255; if (heapAt + sz > RAMTOP) v = 0x800200d9; else { blockHead[nBlock] = heapAt; heapAt += sz; v = nBlock++; } } else if (n == "sceKernelGetBlockHeadAddr") v = blockHead[a0];
  else if (n == "sceKernelCreateThread") { u32 sz = (R[7] + 0xfff) & ~0xfff; static u32 top = 0x03ffff00; th.push_back({a1, top, (char*)M(a0)}); top -= std::max(sz, 0x10000u); v = 100 + (int)th.size() - 1; if (verbose) fprintf(stderr, "thread %s\n", th.back().n.c_str()); }
  else if (n == "sceKernelStartThread") { if (a0 == 100) { startAt = th[0].pc; startSP = th[0].sp - 64 - ((a1 + 15) & ~15u); memcpy(M(startSP + 32), M(a2), a1); startA0 = a1; startA1 = startSP + 32; } }
  else if (n == "sceKernelGetThreadId") v = 100; else if (n == "sceKernelStdin") v = 0; else if (n == "sceKernelStdout") v = 1; else if (n == "sceKernelStderr") v = 2; else if (n == "sceGeEdramGetAddr") v = 0x04000000; else if (n == "sceGeListEnQueue") v = 1; else if (n == "scePowerGetCpuClockFrequencyInt") v = 333;
  else if (n == "sceKernelExitGame" || n == "sceKernelSelfStopUnloadModule") done = true; else if (n == "sceKernelExitThread" || n == "sceKernelExitDeleteThread") { if (startAt) { R[29] = startSP; R[4] = startA0; R[5] = startA1; R[31] = 0; } else done = true; return; }
  else if (n == "sceKernelLibcGettimeofday") { if (a0) { *(u32*)M(a0) = (u32)(cyc / 333000000); *(u32*)M(a0 + 4) = (u32)(cyc / 333 % 1000000); } } else if (n.compare(0, 9, "sceKernel") == 0 && n.find("Create") != std::string::npos) v = nObj++;
  R[2] = v; cyc += 60;
}
static void load(const char* f) {
  FILE* h = fopen(f, "rb"); std::vector<uint8_t> e; fseek(h, 0, SEEK_END); e.resize(ftell(h)); rewind(h); fread(e.data(), 1, e.size(), h); fclose(h); auto W = [&](u32 o) { return *(u32*)&e[o]; }; auto H = [&](u32 o) { return *(uint16_t*)&e[o]; };
  u32 ph = W(28), sh = W(32); int np = H(44), ns = H(48), si = H(50); for (int i = 0; i < np; i++) { u32 p = ph + i * 32; if (W(p) == 1) memcpy(ram + W(p + 8), &e[W(p + 4)], W(p + 16)); }
  u32 ss = W(sh + si * 40 + 16), stubA = 0, stubN = 0; auto name = [&](int i) { return std::string((char*)&e[ss + W(sh + i * 40)]); }; for (int i = 0; i < ns; i++) { u32 s = sh + i * 40; if (name(i) == ".text") textEnd = W(s + 12) + W(s + 20); if (name(i) == ".sceStub.text") stubA = W(s + 12), stubN = W(s + 20), textEnd = std::max(textEnd, stubA + stubN); if (name(i) == ".fini") textEnd = std::max(textEnd, W(s + 12) + W(s + 20)); }
  code.resize(textEnd / 4 + 4); for (u32 a = 0; a < textEnd; a += 4) code[a / 4] = dec(*(u32*)(ram + a), a);
  for (int i = 0; i < ns; i++) if (name(i) == ".symtab") { u32 s = sh + i * 40, o = W(s + 16), n = W(s + 20) / 16, so = W(sh + W(s + 24) * 40 + 16); for (u32 k = 0; k < n; k++) { u32 q = o + k * 16; std::string nm = (char*)&e[so + W(q)]; u32 a = W(q + 4); int ty = e[q + 12] & 15; if (nm.empty() || a >= textEnd) { if (!nm.empty()) addr[nm] = a; continue; } addr[nm] = a; if (a >= stubA && a < stubA + stubN) { if (code[a / 4].op != HLE) { code[a / 4] = I{HLE, 0, 0, 0, (s32)hle.size()}; hle.push_back(nm); } } else if (ty == 2 || ty == 0 && nm[0] != '.' && nm[0] != '$') syms.push_back({a, nm}); } }
  std::sort(syms.begin(), syms.end(), [](const Sym& a, const Sym& b) { return a.a < b.a; }); symOf.assign(textEnd / 4 + 4, 0); size_t k = 0; for (u32 a = 0; a < textEnd; a += 4) { while (k + 1 < syms.size() && syms[k + 1].a <= a) k++; symOf[a / 4] = (int)k; }
  for (auto& s : syms) { if (s.n.find("_Z8gameStep") == 0) aStep = s.a; if (s.n == "_Z9drawFramev") aDraw = s.a; } if (!aStep || !aDraw) { fprintf(stderr, "no gameStep\n"); exit(1); }
}
static void enter(u32 f, u32 ra) {
  if (f == aStep) { stepNo++; vcount++; set_ = stepNo < (int)setOf.size() ? setOf[stepNo] : 0; phase = 0; on = set_ < 7; P = &pf[set_ * 2]; if (on) P->steps++; stepC0 = cyc; stepI0 = icount; stepD0 = nDM + nIM; lastDraw = lastDrawI = lastDrawD = 0; }
  if (f == aDraw) { phase = 1; P = &pf[set_ * 2 + 1]; if (on) P->steps++; drawC0 = cyc; drawI0 = icount; drawD0 = nDM + nIM; }
  st.push_back({f, ra, R[29], cyc}); if (on) P->calls[f >> 2]++; int s = symOf[f >> 2]; depth[s]++;
}
static void leave(u32 to) {
  int k = (int)st.size() - 1; while (k >= 0 && k > (int)st.size() - 6 && !(st[k].ra == to && st[k].sp == R[29])) k--; if (k < 0 || !(st[k].ra == to && st[k].sp == R[29])) return;
  while ((int)st.size() > k) { Fr f = st.back(); st.pop_back(); int s = symOf[f.f >> 2]; depth[s]--; if (on && !depth[s]) P->inc[f.f] += cyc - f.c0, P->incCalls[f.f]++;
    if (f.f == aDraw) { lastDraw = cyc - drawC0; lastDrawI = icount - drawI0; lastDrawD = nDM + nIM - drawD0; phase = 0; P = &pf[set_ * 2]; }
    if (f.f == aStep) { on = false; if (stepLog) fprintf(stepLog, "%d %llu %llu %llu %llu %llu %llu %llu\n", stepNo, cyc - stepC0 - lastDraw, lastDraw, icount - stepI0 - lastDrawI, lastDrawI, nDM + nIM - stepD0 - lastDrawD, lastDrawD, stepC0); } }
}
static inline s32 toInt(float f, float r) { return f != f || r >= 2147483648.0f ? 0x7fffffff : r <= -2147483648.0f ? (s32)0x80000000 : (s32)r; }
int main(int argc, char** argv) {
  const char* elf = argv[1]; card = argv[2]; const char* out = argc > 3 ? argv[3] : nullptr; verbose = getenv("MXV"); if (getenv("MISS")) MISS = atoi(getenv("MISS")); if (getenv("WB")) WB = atoi(getenv("WB")); int maxStep = getenv("STEPS") ? atoi(getenv("STEPS")) : 1 << 30;
  ram = (uint8_t*)calloc(1, 0x08000000 + 16); load(elf); depth.assign(syms.size() + 1, 0); for (auto& p : pf) { p.self.assign(textEnd / 4 + 4, 0); p.im = p.dm = p.calls = p.self; }
  if (out) stepLog = fopen((std::string(out) + ".steps").c_str(), "w"); if (getenv("SETS")) { FILE* f = fopen(getenv("SETS"), "r"); int a, b; while (fscanf(f, "%d %d", &a, &b) == 2) { if (a >= (int)setOf.size()) setOf.resize(a + 1, 7); setOf[a] = b; } fclose(f); }
  const char* boot = "ms0:/PSP/GAME/HMBENCH/EBOOT.PBP"; strcpy((char*)M(0x03e00000), boot); R[4] = strlen(boot) + 1; R[5] = 0x03e00000; R[29] = 0x03d00000; u32 pc = 0x160, np; { u32 e; FILE* h = fopen(elf, "rb"); fseek(h, 24, 0); fread(&e, 4, 1, h); fclose(h); pc = e; } np = pc + 4; R[31] = 0; u32 lastLine = ~0u; u32 cur;
  #define BR(c) if (c) np = i.k; break
  #define BL(c) if (c) np = i.k; else { pc = np; np += 4; } break
  while (!done) {
    if (pc == 0) { if (startAt) { u32 a = startAt; startAt = 0; R[29] = startSP; R[4] = startA0; R[5] = startA1; R[31] = 0; pc = a; np = pc + 4; continue; } break; }
    if (pc >= textEnd) { fprintf(stderr, "pc %08x from %08x (%s)\n", pc, cur, syms[symOf[cur >> 2]].n.c_str()); break; }
    cur = pc; const I& i = code[pc >> 2]; u64 c0 = cyc; cyc++; icount++; { static int q; q += STALL; if (q >= 100) q -= 100, cyc++; }
    if (pc >> 6 != lastLine) { lastLine = pc >> 6; u32 x = lastLine & 127; auto* t = ic.tag[x]; if (t[0] == lastLine) ic.last[x] = 0; else if (t[1] == lastLine) ic.last[x] = 1; else { int v = !ic.last[x]; t[v] = lastLine; ic.last[x] = v; cyc += MISS; nIM++; if (on) P->im[pc >> 2]++; } }
    if (on) P->self[pc >> 2] += cyc - c0;
    pc = np; np += 4; u32 *s = &R[i.s], *t = &R[i.t], *d = &R[i.d];
    switch (i.op) {
      case NOP: break; case SLL: *d = *t << i.k; break; case SRL: *d = *t >> i.k; break; case ROR: *d = i.k ? *t >> i.k | *t << (32 - i.k) : *t; break; case SRA: *d = (s32)*t >> i.k; break; case SLLV: *d = *t << (*s & 31); break; case SRLV: *d = *t >> (*s & 31); break; case RORV: { int k = *s & 31; *d = k ? *t >> k | *t << (32 - k) : *t; break; } case SRAV: *d = (s32)*t >> (*s & 31); break;
      case JR: np = *s; if (i.s == 31) { /* delay slot restores sp first */ } break; case JALR: np = *s; R[i.d] = cur + 8; break; case MOVZ: if (!*t) *d = *s; break; case MOVN: if (*t) *d = *s; break; case BREAK: fprintf(stderr, "break at %08x %s\n", cur, syms[symOf[cur >> 2]].n.c_str()); done = true; break;
      case MFHI: *d = hi; break; case MTHI: hi = *s; break; case MFLO: *d = lo; break; case MTLO: lo = *s; break; case CLZ: *d = *s ? __builtin_clz(*s) : 32; break; case CLO: *d = ~*s ? __builtin_clz(~*s) : 32; break;
      case MULT: { int64_t v = (int64_t)(s32)*s * (s32)*t; hi = v >> 32; lo = (u32)v; cyc += 3; if (on) P->self[cur >> 2] += 3; break; } case MULTU: { u64 v = (u64)*s * *t; hi = v >> 32; lo = (u32)v; cyc += 3; if (on) P->self[cur >> 2] += 3; break; }
      case DIV: if (*t && !(*s == 0x80000000 && *t == ~0u)) lo = (s32)*s / (s32)*t, hi = (s32)*s % (s32)*t; cyc += 33; if (on) P->self[cur >> 2] += 33; break; case DIVU: if (*t) lo = *s / *t, hi = *s % *t; cyc += 33; if (on) P->self[cur >> 2] += 33; break;
      case MADD: { int64_t v = (int64_t)((u64)hi << 32 | lo) + (int64_t)(s32)*s * (s32)*t; hi = v >> 32; lo = (u32)v; break; } case MADDU: { u64 v = ((u64)hi << 32 | lo) + (u64)*s * *t; hi = v >> 32; lo = (u32)v; break; } case MSUB: { int64_t v = (int64_t)((u64)hi << 32 | lo) - (int64_t)(s32)*s * (s32)*t; hi = v >> 32; lo = (u32)v; break; }
      case ADDU: *d = *s + *t; break; case SUBU: *d = *s - *t; break; case AND: *d = *s & *t; break; case OR: *d = *s | *t; break; case XOR: *d = *s ^ *t; break; case NOR: *d = ~(*s | *t); break; case SLT: *d = (s32)*s < (s32)*t; break; case SLTU: *d = *s < *t; break; case MAX: *d = std::max((s32)*s, (s32)*t); break; case MIN: *d = std::min((s32)*s, (s32)*t); break;
      case BLTZ: BR((s32)*s < 0); case BGEZ: BR((s32)*s >= 0); case BLTZL: BL((s32)*s < 0); case BGEZL: BL((s32)*s >= 0); case BGEZAL: R[31] = cur + 8; BR((s32)*s >= 0); case BLTZAL: R[31] = cur + 8; BR((s32)*s < 0);
      case J: np = i.k; break; case JAL: R[31] = cur + 8; np = i.k; break; case BEQ: BR(*s == *t); case BNE: BR(*s != *t); case BLEZ: BR((s32)*s <= 0); case BGTZ: BR((s32)*s > 0); case BEQL: BL(*s == *t); case BNEL: BL(*s != *t); case BLEZL: BL((s32)*s <= 0); case BGTZL: BL((s32)*s > 0);
      case ADDIU: *t = *s + i.k; break; case SLTI: *t = (s32)*s < i.k; break; case SLTIU: *t = *s < (u32)i.k; break; case ANDI: *t = *s & i.k; break; case ORI: *t = *s | i.k; break; case XORI: *t = *s ^ i.k; break; case LUI: *t = i.k; break;
      case EXT: { int p = i.k & 31, z = (i.k >> 8) + 1; *t = *s >> p & (z == 32 ? ~0u : (1u << z) - 1); break; } case INS: { int p = i.k & 31, m = i.k >> 8, z = m - p + 1; u32 k = (z >= 32 ? ~0u : (1u << z) - 1) << p; *t = (*t & ~k) | (*s << p & k); break; }
      case SEB: *d = (s32)(int8_t)*t; break; case SEH: *d = (s32)(int16_t)*t; break; case WSBH: *d = (*t & 0xff00ff) << 8 | (*t >> 8 & 0xff00ff); break; case WSBW: *d = __builtin_bswap32(*t); break; case BITREV: { u32 v = *t, r = 0; for (int k = 0; k < 32; k++) r |= (v >> k & 1) << (31 - k); *d = r; break; }
      #define A u32 a = *s + i.k
      case LB: { A; dmiss(a, 0, cur); *t = (s32)*(int8_t*)M(a); break; } case LBU: { A; dmiss(a, 0, cur); *t = *M(a); break; } case LH: { A; dmiss(a, 0, cur); *t = (s32)*(int16_t*)M(a); break; } case LHU: { A; dmiss(a, 0, cur); *t = *(uint16_t*)M(a); break; } case LL: case LW: { A; if (a & 3) { fprintf(stderr, "unaligned %08x at %08x %s\n", a, cur, syms[symOf[cur >> 2]].n.c_str()); done = true; break; } dmiss(a, 0, cur); *t = *(u32*)M(a); break; }
      case LWL: { A; dmiss(a, 0, cur); u32 v = *(u32*)M(a & ~3u); int k = (a & 3) * 8; *t = (*t & (0x00ffffffu >> k)) | v << (24 - k); break; } case LWR: { A; dmiss(a, 0, cur); u32 v = *(u32*)M(a & ~3u); int k = (a & 3) * 8; *t = k ? (*t & (0xffffff00u << (24 - k))) | v >> k : v; break; }
      case SWL: { A; dmiss(a, 1, cur); u32* p = (u32*)M(a & ~3u); int k = (a & 3) * 8; *p = (k == 24 ? 0 : *p & (0xffffff00u << k)) | *t >> (24 - k); break; } case SWR: { A; dmiss(a, 1, cur); u32* p = (u32*)M(a & ~3u); int k = (a & 3) * 8; *p = (k ? *p & (0x00ffffffu >> (24 - k)) : 0) | *t << k; break; }
      case SB: { A; dmiss(a, 1, cur); *M(a) = *t; break; } case SH: { A; dmiss(a, 1, cur); *(uint16_t*)M(a) = *t; break; } case SW: { A; dmiss(a, 1, cur); *(u32*)M(a) = *t; break; } case SC: { A; dmiss(a, 1, cur); *(u32*)M(a) = *t; *t = 1; break; } case CACHE: break;
      case LWC1: { A; dmiss(a, 0, cur); F[i.t].u = *(u32*)M(a); break; } case SWC1: { A; dmiss(a, 1, cur); *(u32*)M(a) = F[i.t].u; break; }
      case MFC1: *t = F[i.d].u; break; case MTC1: F[i.d].u = *t; break; case CFC1: *t = i.d == 31 ? fcr | cc << 23 : 0x3351; break; case CTC1: if (i.d == 31) fcr = *t & ~(1 << 23), cc = *t >> 23 & 1; break;
      case BC1F: BR(!cc); case BC1T: BR(cc); case BC1FL: BL(!cc); case BC1TL: BL(cc);
      case FADD: F[i.d].f = F[i.s].f + F[i.t].f; break; case FSUB: F[i.d].f = F[i.s].f - F[i.t].f; break; case FMUL: F[i.d].f = F[i.s].f * F[i.t].f; break; case FDIV: F[i.d].f = F[i.s].f / F[i.t].f; cyc += 27; if (on) P->self[cur >> 2] += 27; break; case FSQRT: F[i.d].f = sqrtf(F[i.s].f); cyc += 27; if (on) P->self[cur >> 2] += 27; break; case FABS: F[i.d].u = F[i.s].u & 0x7fffffff; break; case FMOV: F[i.d].u = F[i.s].u; break; case FNEG: F[i.d].u = F[i.s].u ^ 0x80000000; break;
      case ROUNDW: case CVTW: { float f = F[i.s].f; F[i.d].i = toInt(f, nearbyintf(f)); break; } case TRUNCW: { float f = F[i.s].f; F[i.d].i = toInt(f, truncf(f)); break; } case CEILW: { float f = F[i.s].f; F[i.d].i = toInt(f, ceilf(f)); break; } case FLOORW: { float f = F[i.s].f; F[i.d].i = toInt(f, floorf(f)); break; } case CVTS: F[i.d].f = (float)F[i.s].i; break;
      case CMP: { float a = F[i.s].f, b = F[i.t].f; bool un = a != a || b != b; cc = un ? i.k & 1 : (i.k & 2 && a == b) || (i.k & 4 && a < b); break; }
      case MFIC: *t = 0; break; case HLE: call(i.k); pc = R[31]; np = pc + 4; if (startAt && (hle[i.k] == "sceKernelExitThread" || hle[i.k] == "sceKernelExitDeleteThread")) pc = 0; if (!st.empty()) leave(pc); lastLine = ~0u; break;
      default: fprintf(stderr, "bad op %08x at %08x %s\n", *(u32*)(ram + cur), cur, syms[symOf[cur >> 2]].n.c_str()); done = true;
    }
    R[0] = 0;
    // calls and returns take effect after the delay slot: watch the instruction before
    static uint8_t prevOp; static u32 prevS; if (prevOp) { if (prevOp == 1) enter(pc, cur + 4); else if (prevOp == 2) leave(pc); else { int a = symOf[cur >> 2]; (void)a; } prevOp = 0; if (stepNo >= maxStep && !on) break; } prevOp = i.op == JAL || i.op == JALR ? 1 : i.op == JR && i.s == 31 ? 2 : 0;
  }
  fprintf(stderr, "steps %d, %.1f G instructions, %.1f G cycles, pc misses %.1f M, data misses %.1f M\n", stepNo, icount / 1e9, cyc / 1e9, nIM / 1e6, nDM / 1e6);
  if (out) { fclose(stepLog); for (int k = 0; k < 14; k++) if (pf[k].steps) { FILE* f = fopen((std::string(out) + ".p" + std::to_string(k)).c_str(), "w"); fprintf(f, "steps %llu\n", pf[k].steps); for (size_t a = 0; a < pf[k].self.size(); a++) if (pf[k].self[a] || pf[k].calls[a]) fprintf(f, "%x %llu %llu %llu %llu %llu %s\n", (u32)a * 4, pf[k].self[a], pf[k].im[a], pf[k].dm[a], pf[k].calls[a], pf[k].inc.count(a * 4) ? pf[k].inc[a * 4] : 0, syms[symOf[a]].n.c_str()); fclose(f); } }
  if (verbose) for (auto& p : hc) fprintf(stderr, "%s %llu\n", p.first.c_str(), p.second);
}
