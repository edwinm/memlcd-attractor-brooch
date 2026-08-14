// Fast sine for the attractor inner loop.
//
// HANDOFF.md §7 calls for fixed point, on the grounds that libm's sinf() is
// ~10x too slow — 40k Clifford iterations is 160k trig calls. The speed problem
// is real and this table solves it, but the *fixed point* half of that
// prescription turned out to be wrong for this map, so the state stays float.
//
// Why: a Clifford orbit is chaotic, and on a uniformly quantised state space a
// chaotic orbit collapses onto short spurious cycles. Measured over a 120-frame
// parameter sweep, worst-case panel coverage was:
//
//     double (reference)   0.141      float + this LUT   0.165
//     Q16 state + LUT      0.0015     Q24 state + LUT    0.0011
//
// Both fixed-point widths regularly dropped to ~0.1% coverage — a handful of
// lit pixels instead of a cloud. More fractional bits did not help, because the
// problem is the uniform grid, not its spacing. Float has a 24-bit mantissa on
// a non-uniform grid and tracks the double reference closely.
//
// The M4F does single-precision multiply-add in one cycle, so the only thing
// that ever needed removing was the libm call.

#pragma once

#include <stdint.h>

constexpr int TRIG_LUT_N = 1024;
extern float TRIG_SIN[TRIG_LUT_N + 1];  // one period; last entry wraps

void fasttrig_init();

// sin(2*pi*turns). Taking turns rather than radians lets callers fold the
// 1/(2*pi) into their own constants, saving a multiply per call.
static inline float sin_turns(float turns) {
  // Bias into positive territory so the cast floors instead of truncating
  // toward zero. A Clifford orbit is bounded by |x| <= 1+|c| and |y| <= 1+|d|,
  // so with |a|,|b|,|c|,|d| <= 2.1 the argument here stays within +/-1.4;
  // 4.0 is ample. Keeping the bias small preserves ~11 bits in the
  // interpolation fraction, well beyond what the 1024-entry table needs.
  const float fi = (turns + 4.0f) * (float)TRIG_LUT_N;
  const uint32_t u = (uint32_t)fi;
  const float g = fi - (float)u;
  const uint32_t i = u & (TRIG_LUT_N - 1);
  return TRIG_SIN[i] + g * (TRIG_SIN[i + 1] - TRIG_SIN[i]);
}

static inline float cos_turns(float turns) { return sin_turns(turns + 0.25f); }
