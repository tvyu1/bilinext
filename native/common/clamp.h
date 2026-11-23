#ifndef COMMON_CLAMP_H
#define COMMON_CLAMP_H
static inline float lm_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int   lm_clampi(int v, int lo, int hi)       { return v < lo ? lo : (v > hi ? hi : v); }
#endif
