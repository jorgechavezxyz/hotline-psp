// Only in a test build (-DGECOUNT): how many points the chip paints per picture, by what it reads: tools/gefit.py turns that into milliseconds. The log then has lines "count ..." per room and, with a file "countall", per step.
#pragma once
const char* rt_drawer();
enum { GC_PLAIN, GC_SHEET, GC_RAM16, GC_RAM32, GC_VRAM, GC_CLEAR, GC_COPY, GC_QUADS, GC_CALLS, GC_N };
double gcNow[GC_N], gcSum[GC_N]; int gcPictures;
static bool gcTex; static int gcKind; static float gcX, gcY; static int gcBox[4];
static inline void gcImage(int, int, int, int, const void* p) { uint32_t a = (uint32_t)p & 0x0fffffff; static int psm; (void)psm; extern int gcPsm; gcKind = a < 0x05000000 && a >= 0x04000000 ? GC_VRAM : gcPsm == GU_PSM_T4 || gcPsm == GU_PSM_T8 ? GC_SHEET : gcPsm == GU_PSM_5551 ? GC_RAM16 : GC_RAM32; }
int gcPsm = 0; bool gcPlain, gcDump, gcTileLog;
static double gcArea(const float* x, const float* y) {               // of the part inside the scissor
  float X[12], Y[12]; int n = 4; for (int i = 0; i < 4; i++) X[i] = x[i], Y[i] = y[i];
  for (int e = 0; e < 4; e++) { float A[12], B[12]; int m = 0; auto d = [&](int i) { return e == 0 ? X[i] - gcBox[0] : e == 1 ? gcBox[2] - X[i] : e == 2 ? Y[i] - gcBox[1] : gcBox[3] - Y[i]; };
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; float p = d(i), q = d(j); if (p >= 0) A[m] = X[i], B[m++] = Y[i]; if ((p >= 0) != (q >= 0)) { float t = p / (p - q); A[m] = X[i] + (X[j] - X[i]) * t; B[m++] = Y[i] + (Y[j] - Y[i]) * t; } } n = m; for (int i = 0; i < n; i++) X[i] = A[i], Y[i] = B[i]; if (!n) return 0; }
  double s = 0; for (int i = 0; i < n; i++) { int j = (i + 1) % n; s += X[i] * Y[j] - X[j] * Y[i]; } return std::fabs(s) / 2;
}
template <class T> static void gcQuads(const T* v, int n, const float* k = nullptr) {
  const double was = gcNow[gcTex ? gcKind : GC_PLAIN]; const int all = n; const float fx = v->x, fy = v->y;
  gcNow[GC_CALLS]++; gcNow[GC_QUADS] += n; for (; n--; v += 4) { float x[4], y[4]; for (int i = 0; i < 4; i++) { float a = v[i].x, b = v[i].y; if (k) { float q = k[0] * a + k[1] * b + k[2]; b = k[3] * a + k[4] * b + k[5]; a = q; } x[i] = a - gcX; y[i] = b - gcY; } gcNow[gcTex ? gcKind : GC_PLAIN] += gcArea(x, y); }
  extern bool gcDump; if (gcDump) pspLog("draw %d %d %d %.0f %d %.0f %.0f %s\n", gcBox[2] > 128 ? 0 : 1, gcTex ? gcKind : GC_PLAIN, all, gcNow[gcTex ? gcKind : GC_PLAIN] - was, gcBox[2] - gcBox[0], fx, fy, rt_drawer());
}
#define gcAt(x, y) (gcX = x, gcY = y)
static void gcPicture() { gcPictures++; for (int i = 0; i < GC_N; i++) gcSum[i] += gcNow[i], gcNow[i] = 0; }
void gcReport(const char* room, float ge) { if (gcPictures) { pspLog("count %s %.3f", room, ge); for (double& d : gcSum) pspLog(" %.0f", d / gcPictures), d = 0; pspLog("\n"); } gcPictures = 0; }
#define sceGuTexMode(p, a, b, s) (gcPsm = p, sceGuTexMode(p, a, b, s))
#define sceGuTexImage(l, w, h, b, p) (gcImage(l, w, h, b, (const void*)(p)), sceGuTexImage(l, w, h, b, p))
#define sceGuScissor(x, y, w, h) (gcBox[0] = x, gcBox[1] = y, gcBox[2] = (x) + (w), gcBox[3] = (y) + (h), sceGuScissor(x, y, w, h))
#define sceGuEnable(s) (gcTex |= (s) == GU_TEXTURE_2D, sceGuEnable(s))
#define sceGuDisable(s) (gcTex = gcTex && (s) != GU_TEXTURE_2D, sceGuDisable(s))
#define sceGuClear(f) (gcNow[GC_CLEAR] += (gcBox[2] - gcBox[0]) * (gcBox[3] - gcBox[1]), sceGuClear(f))
#define sceGuCopyImage(p, a, b, w, h, ...) (gcNow[GC_COPY] += (w) * (h) * ((p) == GU_PSM_8888 ? 1 : .5), sceGuCopyImage(p, a, b, w, h, __VA_ARGS__))
