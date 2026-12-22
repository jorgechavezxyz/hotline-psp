// Our own sine, cosine and arctangent: only + - * / on floats, so the Mac and the PSP get identical bits and replays match.
#include "round.h"
#include <cmath>
static float ksin(float x) { float z = x * x; return x + x * z * (-1.6666654611e-1f + z * (8.3321608736e-3f + z * -1.9515295891e-4f)); }
static float kcos(float x) { float z = x * x; return 1.0f - 0.5f * z + z * z * (4.166664568298827e-2f + z * (-1.388731625493765e-3f + z * 2.443315711809948e-5f)); }
static float quad(float r, int q) { switch (q & 3) { case 0: return ksin(r); case 1: return kcos(r); case 2: return -ksin(r); default: return -kcos(r); } }
extern "C" {
float rt_sind(float d, int quarter) {                       // degrees; quarter = 1 gives cosine
  if (!(std::fabs(d) < 360.0f)) d = std::fmod(d, 360.0f); int q = iround(d / 90.0f); return quad((d - q * 90.0f) * 0.017453292519943f, q + quarter);
}
float rt_sinr(float r) {                                    // radians
  float q = nearest(r * 0.63661977236758f); if (!(std::fabs(q) < 1e6f)) return 0;
  return quad(((r - q * 1.5703125f) - q * 4.8375129699707e-4f) - q * 7.549789948768648e-8f, (int)std::fmod(q, 4.0f));
}
float rt_atan2d(float y, float x) {                         // degrees, -180..180
  float a = std::fabs(x), b = std::fabs(y), hi = a > b ? a : b, lo = a > b ? b : a; if (hi == 0) return 0;
  float t = lo / hi, base = 0; if (t > 0.4142135623730950f) { t = (t - 1.0f) / (t + 1.0f); base = 45.0f; }
  float z = t * t, r = ((((8.05374449538e-2f * z - 1.38776856032e-1f) * z + 1.99777106478e-1f) * z - 3.33329491539e-1f) * z * t + t) * 57.29577951308232f + base;
  if (b > a) r = 90.0f - r; if (x < 0) r = 180.0f - r; return y < 0 ? -r : r;
}
}
