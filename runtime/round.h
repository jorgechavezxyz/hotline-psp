#pragma once
#include <cmath>
#ifdef __PSP__
// to the nearest whole number, halves to the even one: one instruction instead of a library call. nearest() is for values below 8 million or so and keeps the sign of zero
inline int iround(float v) { float r; int i; asm("cvt.w.s %0, %2\n\tmfc1 %1, %0" : "=&f"(r), "=r"(i) : "f"(v)); return i; }
inline float nearest(float v) { return __builtin_fabsf(v) < 8388608.0f ? __builtin_copysignf((float)iround(v), v) : v; }
#else
inline int iround(float v) { return (int)std::lrint(v); }
inline float nearest(float v) { return std::nearbyint(v); }
#endif
